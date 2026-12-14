#include <chrono>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "../check.hpp"
#include "app/clock_assets.hpp"
#include "render/device.hpp"
#include "render/native_renderer.hpp"
#include "wallpaper/framing.hpp"
#include "wallpaper/wallpaper_clock.hpp"

namespace {

std::optional<std::filesystem::path> dump(const std::filesystem::path& folder, const std::string& model) {
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        if (entry.path().filename().string().find(model) != std::string::npos && entry.path().extension() == ".bin") return entry.path();
    return std::nullopt;
}

const std::chrono::time_zone& utc() { return *std::chrono::locate_zone("UTC"); }

size_t innerDifferences(const std::vector<uint8_t>& x, const std::vector<uint8_t>& y, uint32_t width, uint32_t height) {
    size_t wrong = 0;
    for (uint32_t row = wallpaper::kCrop; row < height - wallpaper::kCrop; ++row)
        for (uint32_t column = wallpaper::kCrop; column < width - wallpaper::kCrop; ++column) {
            const size_t i = (size_t(row) * width + column) * 4;
            if (x[i] != y[i] || x[i + 1] != y[i + 1] || x[i + 2] != y[i + 2]) ++wrong;
        }
    return wrong;
}

}

int main(int argc, char** argv) {
    if (argc < 4 || argv[1][0] == 0) {
        std::printf("SKIPPED: DrawSkipTest <bios folder> <shaders> <scratch> (set PS2CLOCK_BIOS_DIR)\n");
        return 77;
    }
    if (!std::filesystem::is_directory(argv[1])) {
        std::printf("error: the BIOS folder %s does not exist\n", argv[1]);
        return 1;
    }
    const auto rom = dump(argv[1], "SCPH50003");
    if (!rom) {
        std::printf("error: no SCPH50003 dump in %s (a .bin whose name contains SCPH50003)\n", argv[1]);
        return 1;
    }
    const wallpaper::BiosData bios = wallpaper::loadBios(*rom, std::filesystem::path(argv[3]) / "cache");
    render::Device device(nullptr, render::DeviceOptions{false, false, false});
    const uint32_t samples = (device.sampleCounts() & 4u) ? 4u : 1u;
    const auto start = std::chrono::sys_days{std::chrono::year{2026} / 3 / 1} + std::chrono::hours{21};
    const auto period = std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::duration<double>(1001.0 / 60000.0));

    int compared = 0;
    for (const wallpaper::Size size : {wallpaper::Size{960, 720}, wallpaper::Size{1366, 1024}})
        for (const uint32_t rate : {29970u, 19980u, 14985u, 50000u}) {
            const uint32_t width = size.width + 2 * wallpaper::kCrop, height = size.height + 2 * wallpaper::kCrop;
            render::NativeRenderer all(device, argv[2]);
            render::NativeRenderer some(device, argv[2]);
            for (render::NativeRenderer* r : {&all, &some}) {
                app::uploadClockTextures(*r, bios.textures);
                r->configure({width, height, samples});
            }
            wallpaper::WallpaperClock a(bios, start, utc);
            wallpaper::WallpaperClock b(bios, start, utc);
            wallpaper::Pacer pacer;
            pacer.setRate(rate);
            pacer.restart();
            for (int n = 1; n <= 600; ++n) {
                const auto now = start + n * period;
                all.draw(a.step(now));
                const scene::Frame& frame = b.step(now);
                if (!pacer.tick()) continue;
                some.draw(frame);
                if (n < 300 || n % 60 != 0) continue;
                const size_t wrong = innerDifferences(all.readTarget(scene::TargetName::Display), some.readTarget(scene::TargetName::Display), width, height);
                if (wrong) std::fprintf(stderr, "%ux%u at %u mHz: frame %d differs inside the crop in %zu pixels\n", width, height, rate, n, wrong);
                CHECK(wrong == 0);
                ++compared;
            }
        }
    CHECK(compared > 0);
    std::printf("DrawSkipTest passed: %d pictures inside the crop equal to drawing every frame, %ux MSAA\n", compared, samples);
    return 0;
}
