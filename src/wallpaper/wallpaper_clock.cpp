#include "wallpaper/wallpaper_clock.hpp"

#include "app/clock_assets.hpp"
#include "app/host_inputs.hpp"
#include "app/host_time.hpp"
#include "scene/clock_alone.hpp"
#include "scene/cold_config.hpp"

namespace wallpaper {

namespace {

using namespace std::chrono;

constexpr int kFullScreen = 1;
constexpr uint32_t kZoneField = 0x7FFu << 9, kSummerBit = 1u << 29;
constexpr auto kZoneRecheck = minutes{1};

int32_t offsetMinutes(const sys_info& info) { return static_cast<int32_t>(duration_cast<minutes>(info.offset).count()); }

}

WallpaperClock::WallpaperClock(const BiosData& bios, system_clock::time_point now, ZoneSource zone) : m_zone(std::move(zone)) {
    const time_zone& current = m_zone();
    const sys_info info = current.get_info(now);
    scene::ColdInputs cold = app::hostInputs({false, std::nullopt, kFullScreen}, now, app::StoredSettings{}, current);
    cold.timeZone = offsetMinutes(info);
    cold.summerTime = false;
    const scene::ColdAssets assets{bios.program, nullptr, app::rodMeshOf(bios.mesh), {}};
    scene::ColdStartOut start = scene::coldStartClock<scene::NativeArithmetic>(assets, cold);
    scene::startClockAlone(start);
    m_baseWord = scene::coldSettingsWords(*bios.program, cold).param & ~(kZoneField | kSummerBit);
    m_zoneWord = m_baseWord | (static_cast<uint32_t>(cold.timeZone) << 9 & kZoneField);
    m_zoneEnd = info.end;
    m_zoneChecked = now;
    m_screen = std::make_unique<app::ClockScreen>(start.clock, start.frame);
}

void WallpaperClock::followZone(system_clock::time_point now) {
    if (floor<seconds>(now) < m_zoneEnd && now - m_zoneChecked < kZoneRecheck) return;
    const sys_info info = m_zone().get_info(now);
    m_zoneWord = m_baseWord | (static_cast<uint32_t>(offsetMinutes(info)) << 9 & kZoneField);
    m_zoneEnd = info.end;
    m_zoneChecked = now;
}

void WallpaperClock::setTime(system_clock::time_point now) { m_screen->setTime(app::clockTime(now, m_zoneWord), app::clockItems(now, m_zoneWord)); }

const scene::Frame& WallpaperClock::step(system_clock::time_point now) {
    followZone(now);
    setTime(now);
    m_screen->step();
    scene::Frame& frame = m_screen->frame();
    std::erase_if(frame.passes, [](const scene::Pass& pass) { return pass.name == "column"; });
    return frame;
}

void WallpaperClock::resume(system_clock::time_point now) {
    followZone(now);
    setTime(now);
}

}
