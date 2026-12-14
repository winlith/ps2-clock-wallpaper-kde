#include "wallpaper/bios_program.hpp"

#include <format>
#include <fstream>
#include <iterator>
#include <optional>

#include "wallpaper/code_window.hpp"

namespace wallpaper {

namespace {

constexpr uint32_t kRodFaces = 16;
constexpr uint32_t kRodPositions = 0x002B4B90, kRodNormals = 0x002B5390, kRodCoordinates = 0x002B4F90;

uint32_t wordAt(std::span<const uint8_t> d, size_t at) {
    return uint32_t(d[at]) | uint32_t(d[at + 1]) << 8 | uint32_t(d[at + 2]) << 16 | uint32_t(d[at + 3]) << 24;
}
int32_t lowOf(uint32_t w) { return static_cast<int16_t>(w & 0xFFFF); }

void put32(std::vector<uint8_t>& d, size_t at, uint32_t v) {
    for (int i = 0; i < 4; ++i) d[at + i] = static_cast<uint8_t>(v >> (8 * i));
}
void put16(std::vector<uint8_t>& d, size_t at, uint16_t v) {
    d[at] = static_cast<uint8_t>(v);
    d[at + 1] = static_cast<uint8_t>(v >> 8);
}

std::vector<uint8_t> readFile(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) throw BiosError("cannot read " + file.string());
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), {});
}

BiosError unsupported(const Osdsys& osdsys, const MapEntry& entry, const char* why) {
    return BiosError(std::format("unsupported OSDSYS {}: 0x{:X} {}", hex(osdsys.member), entry.address, why));
}

std::optional<uint32_t> locate(const Osdsys& osdsys, std::span<const MapEntry> map, const std::vector<ResolvedBlock>& done, size_t index) {
    const MapEntry& e = map[index];
    switch (e.locator) {
    case Locator::Zero:
    case Locator::Value: return std::nullopt;
    case Locator::Anchor: {
        std::optional<uint32_t> found;
        for (size_t at = 0; at + e.length <= osdsys.image.size(); at += 4)
            if (sha256(std::span(osdsys.image).subspan(at, e.length)) == e.digest) {
                if (found) throw unsupported(osdsys, e, "ambiguous");
                found = static_cast<uint32_t>(at);
            }
        if (!found) throw unsupported(osdsys, e, "not found");
        return found;
    }
    case Locator::Data: return done[e.anchor].romOffset + (e.address - map[e.anchor].address);
    case Locator::Code: {
        const std::vector<size_t> windows = findWindow(osdsys.image, e.window, e.windowCount);
        if (windows.empty()) throw unsupported(osdsys, e, "not found");
        if (windows.size() > 1) throw unsupported(osdsys, e, "ambiguous");
        const uint32_t low = wordAt(osdsys.image, windows[0] + e.loadOffset);
        uint32_t address = 0;
        if (e.luiOffset < 0) address = osdsys.gp + static_cast<uint32_t>(lowOf(low));
        else address = (wordAt(osdsys.image, windows[0] + e.luiOffset) << 16) + static_cast<uint32_t>(lowOf(low));
        return address - static_cast<uint32_t>(e.targetDelta) - osdsys.base;
    }
    }
    return std::nullopt;
}

ResolvedBlock materialize(const Osdsys& osdsys, const MapEntry& e, std::optional<uint32_t> offset) {
    ResolvedBlock block{e.address, offset.value_or(0), std::vector<uint8_t>(e.length, 0)};
    if (e.locator == Locator::Value)
        for (uint32_t i = 0; i < e.length && i < 4; ++i) block.bytes[i] = static_cast<uint8_t>(e.value >> (8 * i));
    if (offset) {
        if (size_t(*offset) + e.length > osdsys.image.size()) throw unsupported(osdsys, e, "not found");
        block.bytes.assign(osdsys.image.begin() + *offset, osdsys.image.begin() + *offset + e.length);
    }
    const bool own = e.length >= kShortLength && e.locator != Locator::Zero && e.locator != Locator::Value;
    if (own && sha256(block.bytes) != e.digest) throw unsupported(osdsys, e, "differs");
    return block;
}

assets::Asset meshOf(std::span<const ResolvedBlock> blocks) {
    assets::Asset mesh{"RODMESH", assets::AssetKind::Mesh, kRodFaces, 0, 0, {}};
    for (const uint32_t address : {kRodPositions, kRodNormals, kRodCoordinates}) {
        auto it = std::find_if(blocks.begin(), blocks.end(), [&](const ResolvedBlock& b) { return b.address == address; });
        if (it == blocks.end()) throw BiosError(std::format("the program map has no mesh block 0x{:X}", address));
        mesh.data.insert(mesh.data.end(), it->bytes.begin(), it->bytes.end());
    }
    return mesh;
}

bool isShort(const MapEntry& e) { return e.length < kShortLength && (e.locator == Locator::Data || e.locator == Locator::Code); }

void checkShort(const Osdsys& osdsys, std::span<const MapEntry> map, std::span<const ResolvedBlock> blocks, const Digest& shortBlocks) {
    std::vector<uint8_t> all;
    for (size_t i = 0; i < map.size(); ++i)
        if (isShort(map[i])) all.insert(all.end(), blocks[i].bytes.begin(), blocks[i].bytes.end());
    if (sha256(all) != shortBlocks) throw BiosError(std::format("unsupported OSDSYS {}: short blocks differ", hex(osdsys.member)));
}

std::optional<std::vector<ResolvedBlock>> fromCache(const Osdsys& osdsys, std::span<const MapEntry> map, const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) return std::nullopt;
    std::vector<ResolvedBlock> blocks;
    try {
        for (const MapEntry& e : map) {
            long long offset = -1;
            if (!(in >> offset)) return std::nullopt;
            blocks.push_back(materialize(osdsys, e, offset < 0 ? std::nullopt : std::optional<uint32_t>(static_cast<uint32_t>(offset))));
        }
        checkShort(osdsys, map, blocks, kShortBlocks);
    } catch (const BiosError&) {
        return std::nullopt;
    }
    return blocks;
}

void toCache(std::span<const MapEntry> map, std::span<const ResolvedBlock> blocks, const std::filesystem::path& file) {
    std::ofstream out(file);
    for (size_t i = 0; i < map.size(); ++i) {
        const bool located = map[i].locator != Locator::Zero && map[i].locator != Locator::Value;
        out << (located ? static_cast<long long>(blocks[i].romOffset) : -1LL) << '\n';
    }
}

}

std::vector<ResolvedBlock> resolveMap(const Osdsys& osdsys, std::span<const MapEntry> map, const Digest& shortBlocks) {
    std::vector<ResolvedBlock> done;
    done.reserve(map.size());
    for (size_t i = 0; i < map.size(); ++i) done.push_back(materialize(osdsys, map[i], locate(osdsys, map, done, i)));
    checkShort(osdsys, map, done, shortBlocks);
    return done;
}

std::vector<uint8_t> syntheticElf(std::span<const ResolvedBlock> blocks) {
    const size_t header = 0x34, entry = 0x20;
    size_t offset = header + entry * blocks.size();
    std::vector<uint8_t> elf(offset, 0);
    elf[0] = 0x7F, elf[1] = 'E', elf[2] = 'L', elf[3] = 'F', elf[4] = 1, elf[5] = 1, elf[6] = 1;
    put16(elf, 16, 2);
    put16(elf, 18, 8);
    put32(elf, 20, 1);
    put32(elf, 28, header);
    put16(elf, 40, header);
    put16(elf, 42, entry);
    put16(elf, 44, static_cast<uint16_t>(blocks.size()));
    for (size_t i = 0; i < blocks.size(); ++i) {
        const size_t at = header + entry * i;
        put32(elf, at, 1);
        put32(elf, at + 4, static_cast<uint32_t>(elf.size()));
        put32(elf, at + 8, blocks[i].address);
        put32(elf, at + 12, blocks[i].address);
        put32(elf, at + 16, static_cast<uint32_t>(blocks[i].bytes.size()));
        put32(elf, at + 20, static_cast<uint32_t>(blocks[i].bytes.size()));
        put32(elf, at + 24, 4);
        elf.insert(elf.end(), blocks[i].bytes.begin(), blocks[i].bytes.end());
    }
    return elf;
}

void verifyTextures(const assets::AssetSet& textures) {
    for (const TextureDigest& want : kClockTextureDigests) {
        const assets::Asset* texture = textures.find(want.name);
        if (!texture || sha256(texture->data) != want.digest) throw BiosError(std::format("the clock texture {} differs from HDD OSD 1.10U's", want.name));
    }
}

BiosData loadBios(const std::filesystem::path& rom, const std::filesystem::path& cache) {
    const std::vector<uint8_t> image = readFile(rom);
    const Osdsys osdsys = readOsdsys(image);
    BiosData out;
    out.osdsys = hex(osdsys.member);
    const std::filesystem::path folder = cache / out.osdsys;
    std::filesystem::create_directories(folder);
    const auto extract = [&] {
        try {
            assets::extractBios(rom, folder);
        } catch (const std::exception& error) {
            throw BiosError(error.what());
        }
        if (!std::filesystem::exists(folder / "TEXIMAGE")) throw BiosError("this BIOS has no TEXIMAGE");
    };
    const auto textures = [&] {
        assets::AssetSet set;
        try {
            set = assets::decodeFolder(folder);
        } catch (const std::exception& error) {
            throw BiosError(std::string("TEXIMAGE: ") + error.what());
        }
        verifyTextures(set);
        return set;
    };
    if (!std::filesystem::exists(folder / "TEXIMAGE")) extract();
    try {
        out.textures = textures();
    } catch (const BiosError&) {
        for (const char* name : {"TEXIMAGE", "SNDIMAGE", "ICOIMAGE"}) std::filesystem::remove(folder / name);
        extract();
        out.textures = textures();
    }
    std::optional<std::vector<ResolvedBlock>> blocks = fromCache(osdsys, kProgramMap, folder / "offsets");
    if (!blocks) {
        blocks = resolveMap(osdsys, kProgramMap);
        toCache(kProgramMap, *blocks, folder / "offsets");
    }
    out.program = std::make_shared<const scene::ProgramImage>(syntheticElf(*blocks));
    out.mesh = meshOf(*blocks);
    return out;
}

}
