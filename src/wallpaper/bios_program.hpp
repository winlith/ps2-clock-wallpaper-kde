#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "assets/resources.hpp"
#include "scene/program_image.hpp"
#include "wallpaper/osdsys.hpp"
#include "wallpaper/program_map.inc"

namespace wallpaper {

struct ResolvedBlock {
    uint32_t address = 0;
    uint32_t romOffset = 0;
    std::vector<uint8_t> bytes;
};

std::vector<ResolvedBlock> resolveMap(const Osdsys& osdsys, std::span<const MapEntry> map, const Digest& shortBlocks = kShortBlocks);
std::vector<uint8_t> syntheticElf(std::span<const ResolvedBlock> blocks);

struct BiosData {
    std::shared_ptr<const scene::ProgramImage> program;
    assets::Asset mesh;
    assets::AssetSet textures;
    std::string osdsys;
};

void verifyTextures(const assets::AssetSet& textures);
BiosData loadBios(const std::filesystem::path& rom, const std::filesystem::path& cache);

}
