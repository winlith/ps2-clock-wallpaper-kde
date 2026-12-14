#pragma once
#include <chrono>
#include <cstdint>

#include "scene/clock_state.hpp"
#include "scene/console_clock.hpp"
#include "scene/text.hpp"

namespace app {

struct ConsoleNow {
    scene::DateWords rtc, local;
    float milliseconds;
};

int64_t utcSeconds(std::chrono::system_clock::time_point now);
ConsoleNow consoleNow(std::chrono::system_clock::time_point now, uint32_t zoneWord);
scene::ClockTime clockTime(std::chrono::system_clock::time_point now, uint32_t zoneWord);
scene::ClockItems clockItems(std::chrono::system_clock::time_point now, uint32_t zoneWord);

}
