#include "wallpaper/osdsys.hpp"

#include <optional>

#include "assets/expand.hpp"
#include "assets/romdir.hpp"

namespace wallpaper {

namespace {

constexpr size_t kRomdirLimit = 0x10000;
constexpr uint32_t kBase = 0x200000;
constexpr size_t kLeastConsumed = 0x10000;
constexpr uint32_t kLeastSize = 0x10000, kMostSize = 0x1000000;
constexpr size_t kGpSearch = 0x200;

uint32_t wordAt(std::span<const uint8_t> d, size_t at) {
    return uint32_t(d[at]) | uint32_t(d[at + 1]) << 8 | uint32_t(d[at + 2]) << 16 | uint32_t(d[at + 3]) << 24;
}

std::vector<uint8_t> packedBody(std::span<const uint8_t> member) {
    for (size_t at = 0; at + 8 <= member.size(); at += 4) {
        const uint32_t size = wordAt(member, at);
        if (size < kLeastSize || size > kMostSize) continue;
        try {
            assets::Expanded expanded = assets::expand(member, at, kMostSize);
            if (expanded.produced >= expanded.size && expanded.consumed >= kLeastConsumed) {
                expanded.out.resize(expanded.size);
                return std::move(expanded.out);
            }
        } catch (const std::runtime_error&) {
        }
    }
    throw BiosError("OSDSYS: no packed body");
}



}

uint32_t gpOf(std::span<const uint8_t> code) {
    const size_t end = std::min(code.size(), kGpSearch);
    for (size_t at = 0; at + 4 <= end; at += 4) {
        const uint32_t move = wordAt(code, at);
        const uint32_t funct = move & 0x3F, rd = (move >> 11) & 31, rt = (move >> 16) & 31, source = (move >> 21) & 31;
        if (move >> 26 != 0 || rd != 28 || rt != 0 || (funct != 0x2D && funct != 0x21)) continue;
        std::optional<uint32_t> upper, lower;
        for (size_t back = at; back >= 4 && !(upper && lower); back -= 4) {
            const uint32_t w = wordAt(code, back - 4);
            const uint32_t op = w >> 26, rs = (w >> 21) & 31, target = (w >> 16) & 31;
            if (!upper && op == 0x0F && target == source) upper = w & 0xFFFF;
            if (!lower && op == 0x09 && target == source && rs == source) lower = w & 0xFFFF;
        }
        if (upper && lower) return (*upper << 16) + static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(*lower)));
    }
    throw BiosError("OSDSYS: no gp");
}

Osdsys readOsdsys(std::span<const uint8_t> rom) {
    const int64_t start = assets::romdirStart(rom, kRomdirLimit);
    if (start < 0) throw BiosError("no ROMDIR");
    const std::vector<assets::RomdirEntry> entries = assets::romdirEntries(rom, static_cast<size_t>(start));
    if (!assets::romdirFind(entries, "OSDSYS")) throw BiosError("this BIOS has no OSDSYS");
    std::span<const uint8_t> member;
    try {
        member = assets::romdirMember(rom, entries, "OSDSYS");
    } catch (const std::runtime_error&) {
        throw BiosError("OSDSYS runs past the image");
    }
    Osdsys out;
    out.member = sha256(member);
    out.image = packedBody(member);
    out.base = kBase;
    out.gp = gpOf(out.image);
    return out;
}

}
