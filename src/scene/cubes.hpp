#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "scene/clock_state.hpp"
#include "scene/frame_head.hpp"
#include "scene/menu_types.hpp"
#include "scene/rods.hpp"

namespace scene {

// References/model/clock_cubes.mjs, HDD OSD 1.10U (the ring of six).
enum class CubeSend { RefractedFar, GrainOffsetFar, GrainPlainFar, EdgeColour, Depth, HalfBuffer, RefractedNear, GrainOffsetNear, GrainPlainNear,
                      LayerClear, LayerReflection, LayerAlpha, Added, ChainShrink, ChainStretch, ToDisplay };

struct CubeDraw {
    CubeSend send = CubeSend::RefractedFar;
    std::string label;
    std::vector<RodFaceDraw> faces;
    std::optional<HeadDraw> rectangle;
    Colour clear{};
};

struct CubeFrameInputs {
    int32_t width = 640, height = 224, field = 0, body = 0;
};

template <class A>
class Cubes {
public:
    explicit Cubes(RodMesh mesh);

    std::vector<CubeDraw> frame(CubeState& cubes, HeadState& head, const ClockState& clock, const CubeFrameInputs& in);

private:
    RodMesh m_mesh;
};

}
