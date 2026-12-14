#pragma once
#include <chrono>
#include <functional>
#include <memory>

#include "app/clock_screen.hpp"
#include "wallpaper/bios_program.hpp"

namespace wallpaper {

using ZoneSource = std::function<const std::chrono::time_zone&()>;

class WallpaperClock {
public:
    WallpaperClock(const BiosData& bios, std::chrono::system_clock::time_point now, ZoneSource zone);

    const scene::Frame& step(std::chrono::system_clock::time_point now);
    void resume(std::chrono::system_clock::time_point now);
    uint32_t zoneWord() const { return m_zoneWord; }
    const scene::ClockState& state() const { return m_screen->state(); }

private:
    void followZone(std::chrono::system_clock::time_point now);
    void setTime(std::chrono::system_clock::time_point now);

    ZoneSource m_zone;
    uint32_t m_baseWord = 0;
    uint32_t m_zoneWord = 0;
    std::chrono::sys_seconds m_zoneEnd{};
    std::chrono::system_clock::time_point m_zoneChecked{};
    std::unique_ptr<app::ClockScreen> m_screen;
};

}
