#include "wallpaper/helper.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <memory>
#include <optional>
#include <poll.h>
#include <unistd.h>
#include <string>
#include <vector>

#include "app/clock_assets.hpp"
#include "render/device.hpp"
#include "render/native_renderer.hpp"
#include "wallpaper/export_ring.hpp"
#include "wallpaper/framing.hpp"
#include "wallpaper/protocol.hpp"
#include "wallpaper/wallpaper_clock.hpp"

namespace wallpaper {

namespace {

using steady = std::chrono::steady_clock;
constexpr auto kPeriod = std::chrono::duration_cast<steady::duration>(std::chrono::duration<double>(1001.0 / 60000.0));

enum class Exit : int { Done = 0, Bios = 1, Protocol = 2, Validation = 3, Render = 4 };

std::string withoutPrefix(const std::string& what) { return what.starts_with("bios: ") ? what.substr(6) : what; }

std::optional<protocol::Message> waitLine(protocol::Reader& reader, int socket, int timeoutMs) {
    const auto until = steady::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        if (auto m = reader.next()) return m;
        if (reader.closed()) return std::nullopt;
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - steady::now()).count();
        if (left <= 0) return std::nullopt;
        pollfd p{socket, POLLIN, 0};
        poll(&p, 1, static_cast<int>(left));
    }
}

class Session {
public:
    Session(int socket, protocol::Reader& reader, render::Device& device, render::NativeRenderer& renderer, WallpaperClock& clock, std::vector<uint64_t> accepted)
        : m_socket(socket), m_reader(reader), m_device(device), m_renderer(renderer), m_clock(clock), m_accepted(std::move(accepted)) {}

    Exit run() {
        auto next = steady::now();
        while (true) {
            const auto wait = std::max<int64_t>(0, std::chrono::ceil<std::chrono::milliseconds>(next - steady::now()).count());
            pollfd p{m_socket, POLLIN, 0};
            poll(&p, 1, m_paused || m_rings.empty() ? -1 : static_cast<int>(wait));
            while (auto message = m_reader.next())
                if (const std::optional<Exit> exit = handle(*message)) return *exit;
            if (m_reader.closed()) return Exit::Done;
            if (m_paused || m_rings.empty()) {
                next = steady::now();
                continue;
            }
            const auto now = steady::now();
            if (now < next) continue;
            const scene::Frame& frame = m_clock.step(std::chrono::system_clock::now());
            if (m_pacer.tick()) draw(frame);
            next += kPeriod;
            if (now - next > 10 * kPeriod) next = now + kPeriod;
        }
    }

private:
    std::optional<Exit> handle(protocol::Message& message) {
        for (int fd : message.fds) close(fd);
        const std::string& line = message.line;
        if (line == "pause") m_paused = true;
        else if (line == "resume") {
            if (m_paused) m_clock.resume(std::chrono::system_clock::now());
            m_paused = false;
            m_pacer.restart();
        } else if (const auto pace = protocol::parsePace(line)) {
            m_pacer.setRate(pace->rate);
            m_pacer.restart();
            if (pace->samples != m_samples) {
                m_samples = pace->samples;
                configure();
            }
        } else if (const auto release = protocol::parseRelease(line)) {
            if (release->output < m_rings.size()) m_rings[release->output]->release(release->index);
        } else if (const auto need = protocol::parseNeed(line)) {
            std::erase_if(m_needs, [&](const Need& n) { return n.screen == need->screen; });
            m_needs.push_back(*need);
            reallocate();
        } else if (const auto gone = protocol::parseGone(line)) {
            std::erase_if(m_needs, [&](const Need& n) { return n.screen == *gone; });
            if (m_needs.empty()) return Exit::Done;
            reallocate();
        }
        return std::nullopt;
    }

    void reallocate() {
        const std::vector<Size> outputs = outputsFor(m_needs);
        if (outputs == m_outputs) return;
        m_rings.clear();
        m_outputs = outputs;
        configure();
        for (uint32_t i = 0; i < m_outputs.size(); ++i) {
            m_rings.push_back(std::make_unique<ExportRing>(m_device, m_outputs[i].width, m_outputs[i].height, m_accepted));
            std::vector<int> fds;
            for (const ExportedImage& image : m_rings.back()->images()) fds.push_back(image.fd);
            protocol::send(m_socket, {protocol::buffers(i, m_rings.back()->images()[0]), fds});
        }
    }

    void configure() {
        if (m_outputs.empty()) return;
        const uint32_t samples = (m_device.sampleCounts() & m_samples) ? m_samples : 1;
        m_renderer.configure({m_outputs[0].width + 2 * kCrop, m_outputs[0].height + 2 * kCrop, samples});
        m_pacer.restart();
    }

    void draw(const scene::Frame& frame) {
        bool drawn = false;
        for (uint32_t i = 0; i < m_rings.size(); ++i) {
            const std::optional<uint32_t> index = m_rings[i]->acquire();
            if (!index) continue;
            if (!drawn) m_renderer.draw(frame);
            drawn = true;
            m_rings[i]->copy(m_renderer, *index);
            protocol::send(m_socket, {protocol::frame(i, *index), {}});
        }
    }

    int m_socket;
    protocol::Reader& m_reader;
    render::Device& m_device;
    render::NativeRenderer& m_renderer;
    WallpaperClock& m_clock;
    std::vector<uint64_t> m_accepted;
    std::vector<Need> m_needs;
    std::vector<Size> m_outputs;
    std::vector<std::unique_ptr<ExportRing>> m_rings;
    bool m_paused = false;
    uint32_t m_samples = 4;
    Pacer m_pacer;
};

}

int runHelper(int socket, const HelperOptions& options) {
    protocol::Reader reader(socket);
    const std::optional<protocol::Message> first = waitLine(reader, socket, 30000);
    const std::optional<protocol::Hello> hello = first ? protocol::parseHello(first->line) : std::nullopt;
    if (!hello || hello->version != protocol::kVersion) {
        protocol::send(socket, {protocol::error("protocol", "expected hello " + std::to_string(protocol::kVersion)), {}});
        return static_cast<int>(Exit::Protocol);
    }
    std::optional<BiosData> bios;
    try {
        bios = loadBios(options.bios, options.cache);
    } catch (const BiosError& error) {
        protocol::send(socket, {protocol::error("bios", withoutPrefix(error.what())), {}});
        return static_cast<int>(Exit::Bios);
    } catch (const std::exception& error) {
        protocol::send(socket, {protocol::error("bios", error.what()), {}});
        return static_cast<int>(Exit::Bios);
    }
    std::unique_ptr<render::Device> device;
    try {
        device = std::make_unique<render::Device>(nullptr, render::DeviceOptions{options.validation, options.syncValidation, true});
    } catch (const std::exception& error) {
        protocol::send(socket, {protocol::error("capability", error.what()), {}});
        return static_cast<int>(Exit::Render);
    }
    Exit exit = Exit::Done;
    try {
        render::NativeRenderer renderer(*device, options.shaders);
        app::uploadClockTextures(renderer, bios->textures);
        WallpaperClock clock(*bios, std::chrono::system_clock::now(), []() -> const std::chrono::time_zone& { return *std::chrono::current_zone(); });
        protocol::send(socket, {protocol::hello({}), {}});
        Session session(socket, reader, *device, renderer, clock, hello->modifiers);
        exit = session.run();
    } catch (const std::exception& error) {
        try {
            protocol::send(socket, {protocol::error("render", error.what()), {}});
        } catch (const std::exception&) {
        }
        exit = Exit::Render;
    }
    if (options.validation) {
        std::fprintf(stderr, "helper: %u validation errors\n", device->validationErrors());
        if (exit == Exit::Done && device->validationErrors() != 0) exit = Exit::Validation;
    }
    return static_cast<int>(exit);
}

}
