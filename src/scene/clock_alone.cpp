#include "scene/clock_alone.hpp"

#include "scene/menus.hpp"

namespace scene {

// The clock's side of HDD OSD 1.10U's way to the clock alone, without the menus: System Configuration opening
// (startSystemConfiguration: the rods' appearance up, the vignette hidden, the grey shown) and square (the menu
// ramp shown, so the blur level falls to 0). The menus tick the menu ramp; here nothing does, so it starts complete.
void startClockAlone(ColdStartOut& start) {
    ClockInputs& clock = start.clock;
    start.frame.timeFilled = clock.state.timeFilled;
    clock.state.mode = 0;
    clock.state.overlayLevel = 0x80;
    Ramp& appearance = clock.state.appearance;
    appearance.counter = 0;
    appearance.changed = 0;
    appearance.state = 0;
    Menus::show(appearance);
    for (Ramp* vignette : {&clock.state.vignetteRamp, &clock.head.vignetteRamp}) {
        vignette->counter = 0;
        vignette->changed = 0;
        vignette->state = 0;
    }
    Menus::show(clock.head.greyRamp);
    Ramp& menu = clock.state.menuRamp;
    menu.counter = menu.length;
    menu.changed = 0;
    menu.state = 2;
}

}
