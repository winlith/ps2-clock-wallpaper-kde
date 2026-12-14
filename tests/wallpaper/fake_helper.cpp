#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <poll.h>
#include <string>
#include <sys/mman.h>
#include <unistd.h>

#include "wallpaper/protocol.hpp"

int main(int argc, char** argv) {
    int socket = -1;
    for (int i = 1; i + 1 < argc; ++i)
        if (std::string(argv[i]) == "--socket") socket = std::atoi(argv[i + 1]);
    const char* modeText = std::getenv("FAKE_HELPER_MODE");
    const std::string mode = modeText ? modeText : "normal";
    std::ofstream log(std::getenv("FAKE_HELPER_LOG") ? std::getenv("FAKE_HELPER_LOG") : "/dev/null", std::ios::app);
    namespace protocol = wallpaper::protocol;
    protocol::Reader reader(socket);
    bool hello = false, buffers = false, paused = false;
    uint32_t index = 0;
    auto lastFrame = std::chrono::steady_clock::now();
    while (true) {
        pollfd p{socket, POLLIN, 0};
        poll(&p, 1, 16);
        while (auto m = reader.next()) {
            log << m->line << '\n' << std::flush;
            for (int fd : m->fds) close(fd);
            if (!hello && protocol::parseHello(m->line)) {
                hello = true;
                if (mode == "bios") {
                    protocol::send(socket, {protocol::error("bios", "x"), {}});
                    return 1;
                }
                protocol::send(socket, {protocol::hello({}), {}});
                if (mode == "crash") return 1;
            } else if (const auto need = protocol::parseNeed(m->line)) {
                std::vector<int> fds;
                for (int i = 0; i < 3; ++i) fds.push_back(memfd_create("fake", 0));
                protocol::send(socket, {protocol::buffers(0, {-1, 0x34324241, 0, need->width * 4, 0, need->width, need->height}), fds});
                for (int fd : fds) close(fd);
                buffers = true;
            } else if (m->line == "pause") paused = true;
            else if (m->line == "resume") paused = false;
        }
        if (reader.closed()) return 0;
        const auto now = std::chrono::steady_clock::now();
        if (buffers && !paused && mode != "hang" && now - lastFrame > std::chrono::milliseconds(16)) {
            protocol::send(socket, {protocol::frame(0, index), {}});
            index = (index + 1) % 3;
            lastFrame = now;
        }
    }
}
