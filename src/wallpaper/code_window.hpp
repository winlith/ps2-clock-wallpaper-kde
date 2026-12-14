#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "wallpaper/sha256.hpp"

namespace wallpaper {

uint32_t normalize(uint32_t instruction);
Digest windowDigest(std::span<const uint8_t> code, size_t at, uint32_t count);
std::vector<size_t> findWindow(std::span<const uint8_t> image, const Digest& digest, uint32_t count);

}
