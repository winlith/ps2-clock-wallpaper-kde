#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace wallpaper {

using Digest = std::array<uint8_t, 32>;

Digest sha256(std::span<const uint8_t> bytes);
std::string hex(const Digest& digest);

}
