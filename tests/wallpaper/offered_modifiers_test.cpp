#include <cstdint>
#include <cstdio>
#include <vector>

#include "../check.hpp"
#include "dmabuf_texture.hpp"

using ps2clock::offeredModifiers;
using List = std::vector<uint64_t>;

int main() {
    constexpr uint64_t kLinear = 0, kTiled = 0x200000028a01f04;
    CHECK(offeredModifiers(false, true, {kTiled}).empty());
    CHECK(offeredModifiers(false, false, {}).empty());
    CHECK((offeredModifiers(true, false, {}) == List{kLinear}));
    CHECK((offeredModifiers(true, true, {}) == List{kLinear}));
    CHECK((offeredModifiers(true, true, {kTiled, kLinear}) == List{kTiled, kLinear}));
    CHECK((offeredModifiers(true, true, {kTiled}) == List{kTiled}));
    std::printf("OfferedModifiersTest passed\n");
    return 0;
}
