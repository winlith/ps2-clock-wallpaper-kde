#include <chrono>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <poll.h>
#include <signal.h>
#include <string>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../check.hpp"
#include "render/device.hpp"
#include "wallpaper/export_ring.hpp"
#include "wallpaper/protocol.hpp"

namespace {

namespace protocol = wallpaper::protocol;
using steady = std::chrono::steady_clock;

std::optional<std::filesystem::path> dump(const std::filesystem::path& folder, const std::string& model) {
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        if (entry.path().filename().string().find(model) != std::string::npos && entry.path().extension() == ".bin") return entry.path();
    return std::nullopt;
}

struct Child {
    pid_t pid = -1;
    int socket = -1;
    protocol::Reader* reader = nullptr;

    std::optional<protocol::Message> line(std::chrono::milliseconds timeout) {
        const auto until = steady::now() + timeout;
        while (true) {
            if (auto m = reader->next()) return m;
            if (reader->closed()) return std::nullopt;
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - steady::now()).count();
            if (left <= 0) return std::nullopt;
            pollfd p{socket, POLLIN, 0};
            poll(&p, 1, static_cast<int>(left));
        }
    }
    std::optional<protocol::Message> expect(const std::string& prefix, std::chrono::milliseconds timeout) {
        const auto until = steady::now() + timeout;
        while (steady::now() < until) {
            auto m = line(std::chrono::duration_cast<std::chrono::milliseconds>(until - steady::now()));
            if (!m) return std::nullopt;
            if (m->line.starts_with(prefix)) return m;
            for (int fd : m->fds) close(fd);
        }
        return std::nullopt;
    }
    int frames(std::chrono::milliseconds window, bool releasing) {
        int count = 0;
        const auto until = steady::now() + window;
        while (steady::now() < until) {
            auto m = line(std::chrono::duration_cast<std::chrono::milliseconds>(until - steady::now()));
            if (!m) break;
            if (const auto f = protocol::parseFrame(m->line)) {
                ++count;
                if (releasing) protocol::send(socket, {protocol::release(f->output, f->index), {}});
            }
        }
        return count;
    }
    int wait(std::chrono::milliseconds timeout) {
        const auto until = steady::now() + timeout;
        while (steady::now() < until) {
            int status = 0;
            if (waitpid(pid, &status, WNOHANG) == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : 128;
            usleep(10000);
        }
        kill(pid, SIGKILL);
        waitpid(pid, nullptr, 0);
        return -1;
    }
};

Child start(const char* helper, const std::filesystem::path& bios, const std::filesystem::path& cache) {
    int pair[2];
    socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair);
    const pid_t pid = fork();
    if (pid == 0) {
        dup2(pair[1], 3);
        execl(helper, helper, "--socket", "3", "--bios", bios.c_str(), "--cache", cache.c_str(), "--validate", "sync", static_cast<char*>(nullptr));
        _exit(127);
    }
    close(pair[1]);
    return {pid, pair[0], nullptr};
}

}

int main(int argc, char** argv) {
    if (argc < 4 || argv[2][0] == 0) {
        std::printf("SKIPPED: HelperProcessTest <helper> <bios folder> <scratch> (set PS2CLOCK_BIOS_DIR)\n");
        return 77;
    }
    if (!std::filesystem::is_directory(argv[2])) {
        std::printf("error: the BIOS folder %s does not exist\n", argv[2]);
        return 1;
    }
    const auto good = dump(argv[2], "SCPH50003"), old = dump(argv[2], "SCPH10000");
    if (!good || !old) {
        std::printf("error: %s needs SCPH50003 and SCPH10000 dumps (.bin files whose names contain them)\n", argv[2]);
        return 1;
    }
    std::vector<uint64_t> modifiers;
    {
        render::Device device(nullptr, {false, false, true});
        modifiers = wallpaper::ExportRing::supportedModifiers(device);
    }
    const std::filesystem::path cache = std::filesystem::path(argv[3]) / "cache";

    {
        Child child = start(argv[1], *good, cache);
        protocol::Reader reader(child.socket);
        child.reader = &reader;
        protocol::send(child.socket, {protocol::hello(modifiers), {}});
        const auto hello = child.expect("hello", std::chrono::seconds(30));
        CHECK(hello && protocol::parseHello(hello->line) && protocol::parseHello(hello->line)->version == protocol::kVersion);

        protocol::send(child.socket, {protocol::need({"A", 640, 480, wallpaper::Fit::Fill}), {}});
        auto buffers = child.expect("buffers", std::chrono::seconds(10));
        CHECK(buffers && buffers->fds.size() == 3);
        const auto parsed = protocol::parseBuffers(buffers->line);
        CHECK(parsed && parsed->output == 0 && parsed->image.width == 640 && parsed->image.height == 480);
        for (int fd : buffers->fds) close(fd);

        CHECK(child.frames(std::chrono::milliseconds(500), false) == 3);
        for (uint32_t i = 0; i < 3; ++i) protocol::send(child.socket, {protocol::release(0, i), {}});
        child.frames(std::chrono::milliseconds(200), true);
        const int rate = child.frames(std::chrono::seconds(2), true);
        std::printf("frames in 2 s: %d\n", rate);
        CHECK(rate >= 110 && rate <= 122);

        protocol::send(child.socket, {"pause", {}});
        child.frames(std::chrono::milliseconds(200), true);
        CHECK(child.frames(std::chrono::milliseconds(500), true) == 0);
        protocol::send(child.socket, {"resume", {}});
        CHECK(child.frames(std::chrono::milliseconds(500), true) > 20);

        protocol::send(child.socket, {protocol::need({"A", 2560, 1440, wallpaper::Fit::Fill}), {}});
        buffers = child.expect("buffers", std::chrono::seconds(10));
        CHECK(buffers && buffers->fds.size() == 3);
        CHECK(protocol::parseBuffers(buffers->line)->image.width == 2560 && protocol::parseBuffers(buffers->line)->image.height == 1920);
        for (int fd : buffers->fds) close(fd);

        protocol::send(child.socket, {protocol::gone("A"), {}});
        CHECK(child.wait(std::chrono::seconds(5)) == 0);
        close(child.socket);
    }
    {
        Child child = start(argv[1], *old, cache);
        protocol::Reader reader(child.socket);
        child.reader = &reader;
        protocol::send(child.socket, {protocol::hello(modifiers), {}});
        const auto error = child.expect("error", std::chrono::seconds(30));
        CHECK(error && protocol::parseError(error->line) && protocol::parseError(error->line)->kind == "bios");
        CHECK(child.wait(std::chrono::seconds(5)) == 1);
        close(child.socket);
    }
    std::printf("HelperProcessTest passed\n");
    return 0;
}
