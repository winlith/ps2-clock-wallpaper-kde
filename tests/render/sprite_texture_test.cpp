#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "../check.hpp"
#include "render/device.hpp"
#include "render/native_renderer.hpp"
#include "scene/frame.hpp"

namespace {

constexpr int32_t kTexture = 6;
constexpr uint32_t kScale = 6;

scene::Vertex corner(float x, float y, float u, float v, uint8_t grey, uint8_t alpha) {
    scene::Vertex out;
    out.x = x;
    out.y = y;
    out.u = u;
    out.v = v;
    out.r = out.g = out.b = grey;
    out.a = alpha;
    return out;
}

std::vector<uint8_t> circle() {
    std::vector<uint8_t> rgba(64 * 64 * 4, 255);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const double dx = x - 31.5, dy = y - 31.5;
            rgba[static_cast<size_t>(y * 64 + x) * 4 + 3] = dx * dx + dy * dy <= 32.0 * 32.0 ? 127 : 0;
        }
    return rgba;
}

}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("SKIPPED: SpriteTextureTest <shaders>\n");
        return 77;
    }
    render::Device device({false});
    render::NativeRenderer renderer(device, argv[1]);
    const std::vector<uint8_t> texture = circle();
    renderer.setTexture(kTexture, 64, 64, texture);
    renderer.configure({640 * kScale, 448 * kScale, 1});

    scene::Frame frame;
    scene::Pass clear;
    clear.name = "clear";
    clear.topology = scene::PassTopology::Sprites;
    clear.vertices = {corner(0, 0, 0, 0, 0, 128), corner(640, 224, 0, 0, 0, 128)};
    frame.passes.push_back(clear);

    scene::Pass disc;
    disc.name = "disc";
    disc.topology = scene::PassTopology::Sprites;
    disc.material.source = scene::SourceKind::Texture;
    disc.material.texture = kTexture;
    disc.material.sampling = scene::Sampling::Clamp;
    disc.material.bilinear = true;
    disc.material.blend = scene::BlendOp::Add;
    disc.material.depthWrite = false;
    constexpr float x0 = 300, x1 = 310, y0 = 100, y1 = 105;
    disc.vertices = {corner(x0, y0, 0, 0, 128, 128), corner(x1, y1, 64, 64, 128, 128)};
    frame.passes.push_back(disc);

    renderer.draw(frame);
    const std::vector<uint8_t> pixels = renderer.readTarget(scene::TargetName::Display);
    const uint32_t width = 640 * kScale;
    const auto lit = [&](uint32_t x, uint32_t y) { return pixels[(size_t(y) * width + x) * 4] > 127; };

    const uint32_t left = uint32_t(x0) * kScale, right = uint32_t(x1) * kScale, top = uint32_t(y0) * 2 * kScale, bottom = uint32_t(y1) * 2 * kScale;
    size_t lits = 0, outside = 0;
    double sumX = 0, sumY = 0;
    for (uint32_t y = top - kScale * 2; y < bottom + kScale * 2; ++y)
        for (uint32_t x = left - kScale * 2; x < right + kScale * 2; ++x) {
            if (!lit(x, y)) continue;
            if (x < left || x >= right || y < top || y >= bottom) ++outside;
            ++lits;
            sumX += x + 0.5;
            sumY += y + 0.5;
        }
    const double offX = sumX / double(lits) - (left + right) / 2.0, offY = sumY / double(lits) - (top + bottom) / 2.0;
    std::printf("sprite %ux%u output pixels: %zu lit, %zu outside it, circle centre off by %.2f, %.2f output pixels\n", right - left, bottom - top, lits, outside, offX, offY);
    CHECK(lits > 0);
    CHECK(outside == 0);
    CHECK(std::fabs(offX) <= 0.5 && std::fabs(offY) <= 0.5);
    std::printf("SpriteTextureTest passed: a texture sits centred in its sprite at %ux\n", kScale);
    return 0;
}
