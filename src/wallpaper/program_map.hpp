#pragma once
#include <cstdint>
#include <string_view>

#include "wallpaper/sha256.hpp"

namespace wallpaper {

inline constexpr uint32_t kShortLength = 16;

enum class Locator : uint8_t { Zero, Value, Anchor, Data, Code };

struct MapEntry {
    uint32_t address;
    uint32_t length;
    Digest digest;
    Locator locator;
    uint32_t anchor;
    uint32_t windowCount;
    Digest window;
    int32_t loadOffset;
    int32_t targetDelta;
    int32_t luiOffset;
    uint32_t value;
};

struct TextureDigest {
    std::string_view name;
    Digest digest;
};

}
