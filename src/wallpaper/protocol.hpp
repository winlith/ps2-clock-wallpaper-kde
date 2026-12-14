#pragma once
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "wallpaper/framing.hpp"

namespace wallpaper {

struct ExportedImage {
    int fd = -1;
    uint32_t fourcc = 0;
    uint64_t modifier = 0;
    uint32_t stride = 0;
    uint32_t offset = 0;
    uint32_t width = 0;
    uint32_t height = 0;
};

namespace protocol {

inline constexpr int kVersion = 2;

struct Message {
    std::string line;
    std::vector<int> fds;
};

void send(int socket, const Message& message);

class Reader {
public:
    explicit Reader(int socket) : m_socket(socket) {}
    std::optional<Message> next();
    bool closed() const { return m_closed; }

private:
    void receive();

    int m_socket;
    std::string m_buffer;
    uint64_t m_consumed = 0;
    std::deque<std::pair<uint64_t, std::vector<int>>> m_fds;
    bool m_closed = false;
};

struct Hello {
    int version = 0;
    std::vector<uint64_t> modifiers;
};
struct Slot {
    uint32_t output = 0, index = 0;
};
struct Buffers {
    uint32_t output = 0;
    ExportedImage image;
};
struct Pace {
    uint32_t rate = kConsoleMilliHz;
    uint32_t samples = 4;
};
struct Error {
    std::string kind, text;
};

std::string hello(const std::vector<uint64_t>& modifiers);
std::string need(const Need& need);
std::string gone(const std::string& screen);
std::string release(uint32_t output, uint32_t index);
std::string buffers(uint32_t output, const ExportedImage& image);
std::string frame(uint32_t output, uint32_t index);
std::string pace(const Pace& pace);
std::string error(std::string_view kind, std::string_view text);

std::optional<Hello> parseHello(std::string_view line);
std::optional<Need> parseNeed(std::string_view line);
std::optional<std::string> parseGone(std::string_view line);
std::optional<Slot> parseRelease(std::string_view line);
std::optional<Slot> parseFrame(std::string_view line);
std::optional<Buffers> parseBuffers(std::string_view line);
std::optional<Pace> parsePace(std::string_view line);
std::optional<Error> parseError(std::string_view line);

}

}
