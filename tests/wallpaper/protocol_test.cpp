#include <cstdio>
#include <cstring>
#include <string>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../check.hpp"
#include "wallpaper/protocol.hpp"

namespace {

namespace protocol = wallpaper::protocol;

int memfdWith(const char* text) {
    const int fd = memfd_create("protocol-test", 0);
    if (fd >= 0) (void)!write(fd, text, std::strlen(text));
    return fd;
}

std::string contents(int fd) {
    char buffer[16]{};
    const ssize_t n = pread(fd, buffer, sizeof buffer - 1, 0);
    return n > 0 ? std::string(buffer, static_cast<size_t>(n)) : std::string();
}

}

int main() {
    int pair[2];
    CHECK(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, pair) == 0);
    protocol::Reader reader(pair[1]);
    CHECK(!reader.next());

    wallpaper::ExportedImage image{-1, 0x34324241, 0x200000028a01f04ull, 3072, 0, 640, 480};
    protocol::send(pair[0], {protocol::buffers(2, image), {memfdWith("a"), memfdWith("b"), memfdWith("c")}});
    protocol::send(pair[0], {protocol::frame(2, 1), {}});
    const auto first = reader.next();
    CHECK(first && first->fds.size() == 3);
    CHECK(contents(first->fds[0]) == "a" && contents(first->fds[1]) == "b" && contents(first->fds[2]) == "c");
    const auto parsed = protocol::parseBuffers(first->line);
    CHECK(parsed && parsed->output == 2 && parsed->image.modifier == 0x200000028a01f04ull && parsed->image.stride == 3072 && parsed->image.width == 640 &&
          parsed->image.height == 480 && parsed->image.fourcc == 0x34324241);
    const auto second = reader.next();
    CHECK(second && second->fds.empty());
    const auto frame = protocol::parseFrame(second->line);
    CHECK(frame && frame->output == 2 && frame->index == 1);

    protocol::send(pair[0], {protocol::frame(0, 2), {}});
    protocol::send(pair[0], {protocol::buffers(0, image), {memfdWith("d"), memfdWith("e"), memfdWith("f")}});
    const auto before = reader.next();
    CHECK(before && before->fds.empty() && protocol::parseFrame(before->line));
    const auto after = reader.next();
    CHECK(after && protocol::parseBuffers(after->line) && after->fds.size() == 3);
    CHECK(contents(after->fds[0]) == "d");
    for (int fd : after->fds) close(fd);

    CHECK(write(pair[0], "pause\nresume\n", 13) == 13);
    CHECK(reader.next()->line == "pause");
    CHECK(reader.next()->line == "resume");
    CHECK(!reader.next());

    CHECK(write(pair[0], "need DP-1 38", 12) == 12);
    CHECK(!reader.next());
    CHECK(write(pair[0], "40 2160 fill\n", 13) == 13);
    const auto need = protocol::parseNeed(reader.next()->line);
    CHECK(need && need->screen == "DP-1" && need->width == 3840 && need->height == 2160 && need->fit == wallpaper::Fit::Fill);

    CHECK(!protocol::parseNeed("need DP-1 -5 2160 fill"));
    CHECK(!protocol::parseNeed("need DP-1 3840 2160 stretch"));
    CHECK(!protocol::parseNeed("need DP-1 3840"));
    CHECK(protocol::parseNeed(protocol::need({"HDMI-A-1", 1920, 1080, wallpaper::Fit::Fit}))->fit == wallpaper::Fit::Fit);
    const auto hello = protocol::parseHello(protocol::hello({0x200000028a01f04ull, 0}));
    CHECK(hello && hello->version == protocol::kVersion && hello->modifiers.size() == 2 && hello->modifiers[1] == 0);
    CHECK(!protocol::parseHello("hello x"));
    CHECK(protocol::parseGone("gone DP-1") == "DP-1");
    CHECK(protocol::parseRelease("release 0 2")->index == 2);
    CHECK(!protocol::parseRelease("release 0"));
    const auto pace = protocol::parsePace(protocol::pace({29970, 4}));
    CHECK(pace && pace->rate == 29970u && pace->samples == 4u);
    CHECK(protocol::pace({59940, 1}) == "pace 59940 1");
    CHECK(!protocol::parsePace("pace 0 4") && !protocol::parsePace("pace 59940 3") && !protocol::parsePace("pace 59941 1") && !protocol::parsePace("pace 59940"));
    CHECK(protocol::kVersion == 2);

    const std::string text(4096, 'x');
    protocol::send(pair[0], {protocol::error("bios", text), {}});
    const auto error = protocol::parseError(reader.next()->line);
    CHECK(error && error->kind == "bios" && error->text == text);

    close(pair[0]);
    CHECK(!reader.next());
    CHECK(reader.closed());
    for (int fd : first->fds) close(fd);
    close(pair[1]);
    std::printf("ProtocolTest passed\n");
    return 0;
}
