#pragma once
#include <memory>

#include "scene/clock.hpp"
#include "scene/cold_types.hpp"
#include "scene/font.hpp"
#include "scene/program_image.hpp"
#include "scene/rods.hpp"

namespace scene {

struct ColdAssets {
    std::shared_ptr<const ProgramImage> program;
    std::shared_ptr<const Font> font;
    RodMesh mesh;
    RodMesh cubeMesh;
};

struct ColdStartOut {
    ClockInputs clock;
    FrameInputs frame;
};

template <class A>
ColdStartOut coldStartClock(const ColdAssets& assets, const ColdInputs& inputs);

template <class A>
ColdStartOut coldStart(const ColdAssets& assets, const ColdInputs& inputs);

inline void fillTime(FrameInputs& frame) { frame.timeFilled = 1; }


}
