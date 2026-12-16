#include <cstdint>
#include <cstdio>
#include <vector>
#include <vk_mem_alloc.h>

#include "../check.hpp"
#include "render/device.hpp"
#include "render/native_renderer.hpp"
#include "scene/frame.hpp"

namespace {

constexpr double kMiB = 1024.0 * 1024.0;
constexpr double kSlackLimit = 8.0 * kMiB;

scene::Vertex corner(float x, float y) {
    scene::Vertex out;
    out.x = x;
    out.y = y;
    out.a = 128;
    return out;
}

}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("SKIPPED: AllocationTest <shaders>\n");
        return 77;
    }
    render::Device device({false});
    {
        render::NativeRenderer renderer(device, argv[1]);
        const std::vector<uint8_t> texture(64 * 64 * 4, 127);
        renderer.setTexture(0, 64, 64, texture);
        renderer.configure({855, 642, 4});
        scene::Frame frame;
        scene::Pass clear;
        clear.name = "clear";
        clear.topology = scene::PassTopology::Sprites;
        clear.vertices = {corner(0, 0), corner(640, 224)};
        frame.passes.push_back(clear);
        renderer.draw(frame);

        VmaTotalStatistics stats{};
        vmaCalculateStatistics(device.allocator(), &stats);
        const VmaStatistics& total = stats.total.statistics;
        const double slack = double(total.blockBytes) - double(total.allocationBytes);
        std::printf("%u blocks %.1f MiB hold %u allocations %.1f MiB: %.1f MiB reserved and unused\n", total.blockCount, total.blockBytes / kMiB, total.allocationCount,
                    total.allocationBytes / kMiB, slack / kMiB);
        CHECK(total.allocationCount > 0);
        CHECK(slack <= kSlackLimit);
    }
    std::printf("AllocationTest passed: the allocator reserves at most 8 MiB beyond what the renderer uses\n");
    return 0;
}
