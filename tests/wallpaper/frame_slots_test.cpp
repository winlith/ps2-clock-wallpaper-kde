#include <cstdio>
#include <vector>

#include "../check.hpp"
#include "frame_slots.hpp"

using ps2clock::FrameSlots;
using Releases = std::vector<FrameSlots::Release>;

int main() {
    {
        FrameSlots slots;
        CHECK(slots.frame(0, 1, 0, true, true).empty());
        CHECK(slots.output() == 0 && slots.pending() == 1 && slots.version() == 1);
        CHECK(slots.present().empty() && slots.shown() == 1);
        CHECK(slots.frame(0, 2, 0, true, true).empty());
        CHECK((slots.present() == Releases{{0, 1}}));
        CHECK(slots.frame(0, 0, 0, true, true).empty());
        CHECK((slots.frame(0, 1, 0, true, true) == Releases{{0, 0}}));
        CHECK(slots.pending() == 1 && slots.shown() == 2);
    }
    {
        FrameSlots slots;
        CHECK((slots.frame(0, 1, 0, false, true) == Releases{{0, 1}}));
        CHECK(slots.output() == -1);
        CHECK(slots.frame(1, 1, 0, true, true).empty());
        CHECK(slots.output() == -1);
        CHECK((slots.frame(0, 2, 0, true, false) == Releases{{0, 2}}));
        CHECK(slots.output() == 0 && slots.pending() == -1);
    }
    {
        FrameSlots slots;
        slots.frame(0, 1, 0, true, true);
        slots.present();
        slots.frame(0, 2, 0, true, true);
        CHECK((slots.frame(1, 0, 1, true, true) == Releases{{0, 2}, {0, 1}}));
        CHECK(slots.output() == 1 && slots.pending() == 0 && slots.shown() == -1 && slots.version() == 2);
    }
    {
        FrameSlots slots;
        slots.frame(0, 1, 0, true, true);
        slots.present();
        CHECK(slots.adopt(0).empty());
        CHECK(slots.output() == 0 && slots.pending() == -1 && slots.shown() == -1 && slots.version() == 2);
        CHECK(slots.present().empty());
    }
    std::printf("FrameSlotsTest passed\n");
    return 0;
}
