#include <chrono>
#include <cstdio>

#include "../check.hpp"
#include "app/host_time.hpp"
#include "scene/console_clock.hpp"

int main() {
    using namespace std::chrono;
    const system_clock::time_point now = sys_days{year{2026} / 3 / 14} + hours{3} + minutes{30} + milliseconds{250};
    const uint32_t zoneWord = (60u & 0x7FFu) << 9;
    const scene::DateWords local = scene::localOf(scene::rtcAt(app::utcSeconds(now)), scene::zoneOf(zoneWord));

    const scene::ClockTime time = app::clockTime(now, zoneWord);
    CHECK(time.hours == local[3] && time.minutes == local[4] && time.seconds == local[5]);
    CHECK(time.milliseconds == 250.0f);
    const scene::ClockItems items = app::clockItems(now, zoneWord);
    CHECK(items.year == local[0] && items.month == local[1] && items.day == local[2]);
    CHECK(items.hour == local[3] && items.minute == local[4] && items.second == local[5]);
    CHECK(app::consoleNow(now, zoneWord).rtc == scene::rtcAt(app::utcSeconds(now)));
    CHECK(app::utcSeconds(now) == 1773459000);
    std::printf("HostTimeTest passed\n");
    return 0;
}
