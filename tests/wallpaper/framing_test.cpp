#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../check.hpp"
#include "wallpaper/framing.hpp"

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

}

int main() {
    using wallpaper::Fit;
    using wallpaper::Size;
    const auto frame = [](uint32_t w, uint32_t h, Fit fit) { return wallpaper::frameSize({"s", w, h, fit}); };
    const auto same = [](Size a, uint32_t w, uint32_t h) { return a.width == w && a.height == h; };

    CHECK(same(frame(1920, 1080, Fit::Fill), 1920, 1440));
    CHECK(same(frame(1920, 1200, Fit::Fill), 1920, 1440));
    CHECK(same(frame(2560, 1080, Fit::Fill), 2560, 1920));
    CHECK(same(frame(1080, 1920, Fit::Fill), 2560, 1920));
    CHECK(same(frame(1920, 1080, Fit::Fit), 1440, 1080));
    CHECK(same(frame(1366, 768, Fit::Fill), 1366, 1024));
    for (uint32_t w : {1366u, 1919u, 3439u}) {
        const Size s = frame(w, 1080, Fit::Fill);
        CHECK(s.width % 2 == 0 && s.height % 2 == 0 && s.width >= w && s.height >= 1080);
    }

    const wallpaper::Source wide = wallpaper::sourceRect(Fit::Fill, 1920, 1080);
    CHECK(near(wide.u0, 0) && near(wide.u1, 1) && near(wide.v0, 0.125f) && near(wide.v1, 0.875f));
    const wallpaper::Source tall = wallpaper::sourceRect(Fit::Fill, 1920, 1200);
    CHECK(near(tall.v0, 0.083333f) && near(tall.v1, 0.916667f));
    const wallpaper::Source portrait = wallpaper::sourceRect(Fit::Fill, 1080, 1920);
    CHECK(near(portrait.u0, 0.289062f) && near(portrait.u1, 0.710938f) && near(portrait.v0, 0) && near(portrait.v1, 1));
    const wallpaper::Source whole = wallpaper::sourceRect(Fit::Fit, 1920, 1080);
    CHECK(near(whole.u0, 0) && near(whole.v0, 0) && near(whole.u1, 1) && near(whole.v1, 1));

    const wallpaper::Placement place = wallpaper::fitPlacement(1920, 1080);
    CHECK(near(place.x, 240) && near(place.y, 0) && near(place.width, 1440) && near(place.height, 1080));
    const wallpaper::Placement narrow = wallpaper::fitPlacement(1080, 1920);
    CHECK(near(narrow.x, 0) && near(narrow.width, 1080) && near(narrow.height, 810) && near(narrow.y, 555));

    const std::vector<wallpaper::Need> big{{"a", 3840, 2160, Fit::Fill}, {"b", 1280, 720, Fit::Fill}};
    const std::vector<Size> two = wallpaper::outputsFor(big);
    CHECK(two.size() == 2 && same(two[0], 3840, 2880) && same(two[1], 1280, 960));
    const std::vector<wallpaper::Need> close{{"a", 2560, 1440, Fit::Fill}, {"b", 1920, 1080, Fit::Fill}};
    const std::vector<Size> one = wallpaper::outputsFor(close);
    CHECK(one.size() == 1 && same(one[0], 2560, 1920));
    const std::vector<wallpaper::Need> twins{{"a", 3840, 2160, Fit::Fill}, {"b", 1280, 720, Fit::Fill}, {"c", 1280, 720, Fit::Fill}};
    CHECK(wallpaper::outputsFor(twins).size() == 2);
    CHECK(wallpaper::outputsFor({}).empty());
    const std::vector<wallpaper::Need> three{{"a", 640, 360, Fit::Fill}, {"b", 3840, 2160, Fit::Fill}, {"c", 1280, 720, Fit::Fill}};
    const std::vector<wallpaper::Need> reversed{{"c", 1280, 720, Fit::Fill}, {"b", 3840, 2160, Fit::Fill}, {"a", 640, 360, Fit::Fill}};
    CHECK(wallpaper::outputsFor(three) == wallpaper::outputsFor(reversed));
    CHECK(same(wallpaper::outputsFor(three)[1], 1280, 960) && same(wallpaper::outputsFor(three)[2], 640, 480));
    CHECK(wallpaper::outputIndex(big, two, "b") == 1u);
    CHECK(wallpaper::outputIndex(big, two, "a") == 0u);
    const auto cadence = [](uint32_t rate, int ticks) {
        wallpaper::Pacer pacer;
        pacer.setRate(rate);
        pacer.restart();
        std::string drawn;
        for (int i = 0; i < ticks; ++i) drawn += pacer.tick() ? 'x' : '.';
        return drawn;
    };
    CHECK(cadence(wallpaper::paceFor(60, 0), 6) == "xxxxxx");
    CHECK(cadence(wallpaper::paceFor(30, 0), 6) == "x.x.x.");
    CHECK(cadence(wallpaper::paceFor(20, 0), 6) == "x..x..");
    CHECK(cadence(wallpaper::paceFor(15, 0), 8) == "x...x...");
    CHECK(wallpaper::paceFor(60, 0) == 59940u && wallpaper::paceFor(30, 0) == 29970u && wallpaper::paceFor(20, 0) == 19980u && wallpaper::paceFor(15, 0) == 14985u);
    CHECK(wallpaper::paceFor(60, 160.0) == 59940u && wallpaper::paceFor(60, 143.856) == 59940u);
    CHECK(wallpaper::paceFor(60, 50.0) == 50000u && wallpaper::paceFor(30, 50.0) == 29970u && wallpaper::paceFor(60, 23.976) == 23976u);
    CHECK(wallpaper::paceFor(45, 0) == 59940u && wallpaper::paceFor(0, 0) == 59940u);
    int fifty = 0;
    for (const char c : cadence(50000, 5994)) fifty += c == 'x';
    CHECK(fifty == 5000);
    CHECK(same(wallpaper::renderSize(3840, 2160, 0), 3840, 2160));
    CHECK(same(wallpaper::renderSize(3840, 2160, 2160), 3840, 2160));
    CHECK(same(wallpaper::renderSize(2560, 1440, 2160), 2560, 1440));
    CHECK(same(wallpaper::renderSize(3840, 2160, 1080), 1920, 1080));
    CHECK(same(wallpaper::renderSize(3840, 2160, 480), 853, 480));
    CHECK(same(wallpaper::renderSize(2560, 1440, 720), 1280, 720));
    CHECK(same(wallpaper::renderSize(1080, 1920, 480), 270, 480));
    std::printf("FramingTest passed\n");
    return 0;
}
