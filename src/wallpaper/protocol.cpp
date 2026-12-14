#include "wallpaper/protocol.hpp"

#include <cerrno>
#include <charconv>
#include <cstring>
#include <format>
#include <poll.h>
#include <stdexcept>
#include <sys/socket.h>

namespace wallpaper::protocol {

namespace {

constexpr size_t kMaxFds = 8;
constexpr size_t kRecord = 65536;

std::vector<std::string_view> words(std::string_view line) {
    std::vector<std::string_view> out;
    size_t at = 0;
    while (at < line.size()) {
        const size_t end = std::min(line.find(' ', at), line.size());
        if (end > at) out.push_back(line.substr(at, end - at));
        at = end + 1;
    }
    return out;
}

template <class T>
std::optional<T> number(std::string_view text, int base = 10) {
    T value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, base);
    if (error != std::errc() || end != text.data() + text.size()) return std::nullopt;
    return value;
}

std::optional<Slot> slot(std::string_view line, std::string_view keyword) {
    const auto w = words(line);
    if (w.size() != 3 || w[0] != keyword) return std::nullopt;
    const auto output = number<uint32_t>(w[1]), index = number<uint32_t>(w[2]);
    if (!output || !index) return std::nullopt;
    return Slot{*output, *index};
}

}

void send(int socket, const Message& message) {
    const std::string line = message.line + '\n';
    size_t sent = 0;
    bool withFds = !message.fds.empty();
    while (sent < line.size()) {
        iovec io{const_cast<char*>(line.data() + sent), line.size() - sent};
        msghdr header{};
        header.msg_iov = &io;
        header.msg_iovlen = 1;
        alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int) * kMaxFds)]{};
        if (withFds) {
            if (message.fds.size() > kMaxFds) throw std::runtime_error("protocol: too many fds in one message");
            header.msg_control = control;
            header.msg_controllen = CMSG_SPACE(sizeof(int) * message.fds.size());
            cmsghdr* c = CMSG_FIRSTHDR(&header);
            c->cmsg_level = SOL_SOCKET;
            c->cmsg_type = SCM_RIGHTS;
            c->cmsg_len = CMSG_LEN(sizeof(int) * message.fds.size());
            std::memcpy(CMSG_DATA(c), message.fds.data(), sizeof(int) * message.fds.size());
        }
        const ssize_t n = sendmsg(socket, &header, MSG_NOSIGNAL);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
            pollfd wait{socket, POLLOUT, 0};
            poll(&wait, 1, 1000);
            continue;
        }
        if (n <= 0) throw std::runtime_error(std::string("protocol: send failed: ") + std::strerror(errno));
        sent += static_cast<size_t>(n);
        withFds = false;
    }
}

void Reader::receive() {
    static thread_local std::vector<char> data(kRecord);
    while (!m_closed) {
        iovec io{data.data(), data.size()};
        alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int) * kMaxFds)]{};
        msghdr header{};
        header.msg_iov = &io;
        header.msg_iovlen = 1;
        header.msg_control = control;
        header.msg_controllen = sizeof control;
        const ssize_t n = recvmsg(m_socket, &header, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno != EAGAIN && errno != EWOULDBLOCK) m_closed = true;
            return;
        }
        if (n == 0 || (header.msg_flags & (MSG_TRUNC | MSG_CTRUNC))) {
            m_closed = true;
            return;
        }
        std::vector<int> fds;
        for (cmsghdr* c = CMSG_FIRSTHDR(&header); c; c = CMSG_NXTHDR(&header, c))
            if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) {
                const size_t count = (c->cmsg_len - CMSG_LEN(0)) / sizeof(int);
                for (size_t i = 0; i < count; ++i) {
                    int fd;
                    std::memcpy(&fd, CMSG_DATA(c) + i * sizeof(int), sizeof(int));
                    fds.push_back(fd);
                }
            }
        if (!fds.empty()) m_fds.emplace_back(m_consumed + m_buffer.size(), std::move(fds));
        m_buffer.append(data.data(), static_cast<size_t>(n));
    }
}

std::optional<Message> Reader::next() {
    if (m_buffer.find('\n') == std::string::npos) receive();
    const size_t end = m_buffer.find('\n');
    if (end == std::string::npos) return std::nullopt;
    Message message{m_buffer.substr(0, end), {}};
    const uint64_t last = m_consumed + end;
    while (!m_fds.empty() && m_fds.front().first <= last) {
        message.fds.insert(message.fds.end(), m_fds.front().second.begin(), m_fds.front().second.end());
        m_fds.pop_front();
    }
    m_buffer.erase(0, end + 1);
    m_consumed += end + 1;
    return message;
}

std::string hello(const std::vector<uint64_t>& modifiers) {
    std::string out = std::format("hello {}", kVersion);
    for (uint64_t m : modifiers) out += std::format(" {:x}", m);
    return out;
}
std::string need(const Need& n) { return std::format("need {} {} {} {}", n.screen, n.width, n.height, n.fit == Fit::Fill ? "fill" : "fit"); }
std::string gone(const std::string& screen) { return "gone " + screen; }
std::string release(uint32_t output, uint32_t index) { return std::format("release {} {}", output, index); }
std::string buffers(uint32_t output, const ExportedImage& i) {
    return std::format("buffers {} {} {} {:x} {:x} {} {}", output, i.width, i.height, i.fourcc, i.modifier, i.stride, i.offset);
}
std::string frame(uint32_t output, uint32_t index) { return std::format("frame {} {}", output, index); }
std::string pace(const Pace& p) { return std::format("pace {} {}", p.rate, p.samples); }
std::string error(std::string_view kind, std::string_view text) { return std::format("error {} {}", kind, text); }

std::optional<Hello> parseHello(std::string_view line) {
    const auto w = words(line);
    if (w.size() < 2 || w[0] != "hello") return std::nullopt;
    const auto version = number<int>(w[1]);
    if (!version) return std::nullopt;
    Hello out{*version, {}};
    for (size_t i = 2; i < w.size(); ++i) {
        const auto m = number<uint64_t>(w[i], 16);
        if (!m) return std::nullopt;
        out.modifiers.push_back(*m);
    }
    return out;
}

std::optional<Need> parseNeed(std::string_view line) {
    const auto w = words(line);
    if (w.size() != 5 || w[0] != "need") return std::nullopt;
    const auto width = number<uint32_t>(w[2]), height = number<uint32_t>(w[3]);
    if (!width || !height || *width == 0 || *height == 0 || (w[4] != "fill" && w[4] != "fit")) return std::nullopt;
    return Need{std::string(w[1]), *width, *height, w[4] == "fill" ? Fit::Fill : Fit::Fit};
}

std::optional<std::string> parseGone(std::string_view line) {
    const auto w = words(line);
    if (w.size() != 2 || w[0] != "gone") return std::nullopt;
    return std::string(w[1]);
}

std::optional<Slot> parseRelease(std::string_view line) { return slot(line, "release"); }
std::optional<Slot> parseFrame(std::string_view line) { return slot(line, "frame"); }

std::optional<Pace> parsePace(std::string_view line) {
    const auto w = words(line);
    if (w.size() != 3 || w[0] != "pace") return std::nullopt;
    const auto rate = number<uint32_t>(w[1]), samples = number<uint32_t>(w[2]);
    if (!rate || !samples || *rate == 0 || *rate > kConsoleMilliHz || (*samples != 1 && *samples != 4)) return std::nullopt;
    return Pace{*rate, *samples};
}

std::optional<Buffers> parseBuffers(std::string_view line) {
    const auto w = words(line);
    if (w.size() != 8 || w[0] != "buffers") return std::nullopt;
    const auto output = number<uint32_t>(w[1]), width = number<uint32_t>(w[2]), height = number<uint32_t>(w[3]), fourcc = number<uint32_t>(w[4], 16);
    const auto modifier = number<uint64_t>(w[5], 16);
    const auto stride = number<uint32_t>(w[6]), offset = number<uint32_t>(w[7]);
    if (!output || !width || !height || !fourcc || !modifier || !stride || !offset) return std::nullopt;
    return Buffers{*output, {-1, *fourcc, *modifier, *stride, *offset, *width, *height}};
}

std::optional<Error> parseError(std::string_view line) {
    if (!line.starts_with("error ")) return std::nullopt;
    const std::string_view rest = line.substr(6);
    const size_t space = rest.find(' ');
    if (space == std::string_view::npos || space == 0) return std::nullopt;
    return Error{std::string(rest.substr(0, space)), std::string(rest.substr(space + 1))};
}

}
