#include <cstdio>
#include <vector>

#include "../check.hpp"
#include "wallpaper/code_window.hpp"

namespace {

void put(std::vector<uint8_t>& image, size_t word, uint32_t value) {
    for (int i = 0; i < 4; ++i) image[4 * word + i] = static_cast<uint8_t>(value >> (8 * i));
}

}

int main() {
    using wallpaper::normalize;
    CHECK(normalize(0x0C080040u) == 0x0C000000u);
    CHECK(normalize(0x08080040u) == 0x08000000u);
    CHECK(normalize(0x3C02005Bu) == 0x3C020000u);
    CHECK(normalize(0x8F828010u) == 0x8F820000u);
    CHECK(normalize(0xC7808010u) == 0xC7800000u);
    CHECK(normalize(0x2442E830u) == 0x24420000u);
    CHECK(normalize(0x00851021u) == 0x00851021u);
    CHECK(normalize(0x1420FFFAu) == 0x1420FFFAu);

    const uint32_t pattern[4] = {0x27BDFFF0u, 0x8F828010u, 0x00851021u, 0x03E00008u};
    const uint32_t shifted[4] = {0x27BDFFE0u, 0x8F827FF0u, 0x00851021u, 0x03E00008u};
    std::vector<uint8_t> image(64 * 4, 0);
    for (size_t i = 0; i < 64; ++i) put(image, i, 0x00000025u + static_cast<uint32_t>(i << 11));
    for (size_t i = 0; i < 4; ++i) put(image, 10 + i, pattern[i]);
    const wallpaper::Digest digest = wallpaper::windowDigest(image, 40, 4);
    CHECK(wallpaper::findWindow(image, digest, 4) == std::vector<size_t>{40});
    for (size_t i = 0; i < 4; ++i) put(image, 30 + i, shifted[i]);
    CHECK(wallpaper::findWindow(image, digest, 4) == (std::vector<size_t>{40, 120}));
    std::printf("CodeWindowTest passed\n");
    return 0;
}
