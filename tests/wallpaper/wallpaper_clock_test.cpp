#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "../check.hpp"
#include "wallpaper/wallpaper_clock.hpp"

namespace {

using namespace std::chrono;
using Clock = system_clock;

constexpr auto kFrame = duration_cast<Clock::duration>(duration<double>(1.0 / 59.94));

std::optional<std::filesystem::path> dump(const std::filesystem::path& folder, const std::string& model) {
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        if (entry.path().filename().string().find(model) != std::string::npos && entry.path().extension() == ".bin") return entry.path();
    return std::nullopt;
}

bool sameAsZone(const wallpaper::WallpaperClock& clock, Clock::time_point now, const time_zone& zone, const char* where) {
    const auto local = zone.to_local(floor<seconds>(now));
    const auto day = floor<days>(local);
    const hh_mm_ss<seconds> want(local - day);
    const scene::ClockTime& got = clock.state().time;
    if (got.hours == want.hours().count() && got.minutes == want.minutes().count() && got.seconds == static_cast<int32_t>(want.seconds().count())) return true;
    std::fprintf(stderr, "%s %s: clock %02d:%02d:%02d, zone %02lld:%02lld:%02lld\n", zone.name().data(), where, got.hours, got.minutes, got.seconds,
                 static_cast<long long>(want.hours().count()), static_cast<long long>(want.minutes().count()), static_cast<long long>(want.seconds().count()));
    return false;
}

std::vector<sys_seconds> transitions2026(const time_zone& zone) {
    std::vector<sys_seconds> out;
    sys_seconds at = sys_days{year{2026} / 1 / 1};
    const sys_seconds stop = sys_days{year{2027} / 1 / 1};
    while (true) {
        const sys_info info = zone.get_info(at);
        if (info.end >= stop) break;
        out.push_back(info.end);
        at = info.end;
    }
    return out;
}

}

int main(int argc, char** argv) {
    if (argc < 3 || argv[1][0] == 0) {
        std::printf("SKIPPED: WallpaperClockTest <bios folder> <scratch> (set PS2CLOCK_BIOS_DIR)\n");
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
    const wallpaper::BiosData bios = wallpaper::loadBios(*rom, std::filesystem::path(argv[2]) / "cache");

    {
        const time_zone* utc = locate_zone("UTC");
        const Clock::time_point start = sys_days{year{2026} / 6 / 15} + hours{12};
        wallpaper::WallpaperClock clock(bios, start, [&]() -> const time_zone& { return *utc; });
        Clock::time_point now = start;
        size_t rods = 0, bars = 0, vertices = 0, columns = 0;
        for (int n = 0; n < 600; ++n, now += kFrame) {
            const scene::Frame& frame = clock.step(now);
            columns += static_cast<size_t>(std::ranges::count_if(frame.passes, [](const scene::Pass& pass) { return pass.name == "column"; }));
            if (n != 599) continue;
            for (const scene::Pass& pass : frame.passes) {
                if (pass.name.find(" rod ") != std::string::npos || pass.name.starts_with("rod")) ++rods;
                if (pass.name == "bars") ++bars;
                vertices += pass.vertices.size();
            }
        }
        CHECK(rods > 0);
        CHECK(bars == 0);
        CHECK(columns == 0);
        CHECK(vertices > 4450);
        now += hours{1};
        clock.resume(now);
        clock.step(now);
        CHECK(sameAsZone(clock, now, *utc, "after resume"));
    }

    int transitions = 0;
    for (const char* name : {"Europe/Warsaw", "Australia/Sydney", "Australia/Lord_Howe", "America/St_Johns", "Asia/Kolkata", "Asia/Kathmandu", "Pacific/Kiritimati",
                             "Pacific/Pago_Pago", "UTC"}) {
        const time_zone* zone = locate_zone(name);
        const Clock::time_point midYear = sys_days{year{2026} / 7 / 1} + hours{3} + minutes{17};
        {
            wallpaper::WallpaperClock clock(bios, midYear, [&]() -> const time_zone& { return *zone; });
            clock.step(midYear);
            CHECK(sameAsZone(clock, midYear, *zone, "mid-year"));
        }
        for (const sys_seconds change : transitions2026(*zone)) {
            ++transitions;
            const Clock::time_point start = change - seconds{3};
            wallpaper::WallpaperClock clock(bios, start, [&]() -> const time_zone& { return *zone; });
            for (Clock::time_point now = start; now < change + seconds{3}; now += kFrame) {
                clock.step(now);
                if (!sameAsZone(clock, now, *zone, "around a change")) return 1;
            }
        }
    }
    CHECK(transitions >= 8);

    {
        const time_zone* warsaw = locate_zone("Europe/Warsaw");
        const time_zone* tokyo = locate_zone("Asia/Tokyo");
        const time_zone* current = warsaw;
        const Clock::time_point start = sys_days{year{2026} / 12 / 14} + hours{10};
        wallpaper::WallpaperClock clock(bios, start, [&]() -> const time_zone& { return *current; });
        Clock::time_point now = start;
        clock.step(now);
        CHECK(sameAsZone(clock, now, *warsaw, "before the zone change"));
        current = tokyo;
        for (int n = 0; n < 61 * 60; ++n, now += kFrame) clock.step(now);
        CHECK(sameAsZone(clock, now - kFrame, *tokyo, "a minute after the zone change"));
    }
    std::printf("WallpaperClockTest passed: %d transitions in 9 zones\n", transitions);
    return 0;
}
