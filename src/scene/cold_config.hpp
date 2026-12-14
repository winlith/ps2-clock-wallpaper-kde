#pragma once
#include <array>
#include <cstdint>

#include "scene/cold_ramps.hpp"
#include "scene/cold_time.hpp"
#include "scene/cold_types.hpp"
#include "scene/menu_types.hpp"
#include "scene/program_image.hpp"

namespace scene {

struct ColdSettingsWords {
    uint32_t param = 0;
    uint32_t date = 0;
    uint32_t keyboard = 0;
};

struct ColdConfigOut {
    ConfigItems items{};
    std::array<ConfigEntry, 9> entries{};
    ConfigPage page;
    MainMenu menu;
    std::array<int32_t, 5> pages{};
    uint32_t param = 0;
};

ColdSettingsWords coldSettingsWords(const ProgramImage& program, const ColdInputs& inputs);

template <class A>
ConfigItems coldItems(const ProgramImage& program, const ColdSettingsWords& words, int videoMode, const ColdTimeOut& time);

template <class A>
ColdConfigOut coldConfig(const ProgramImage& program, const ColdSettingsWords& words, int videoMode, const ColdLengths& lengths, const ColdTimeOut& time, int selected = 0);

template <class A>
ColdConfigOut coldConfig(const ProgramImage& program, const ColdInputs& inputs, const ColdLengths& lengths, const ColdTimeOut& time);

}
