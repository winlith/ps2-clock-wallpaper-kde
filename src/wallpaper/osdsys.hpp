#pragma once
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "wallpaper/sha256.hpp"

namespace wallpaper {

struct BiosError : std::runtime_error {
    explicit BiosError(const std::string& what) : std::runtime_error("bios: " + what) {}
};

struct Osdsys {
    std::vector<uint8_t> image;
    uint32_t base = 0;
    uint32_t gp = 0;
    Digest member{};
};

uint32_t gpOf(std::span<const uint8_t> code);
Osdsys readOsdsys(std::span<const uint8_t> rom);

}
