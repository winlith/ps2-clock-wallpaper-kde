#include "wallpaper/code_window.hpp"

namespace wallpaper {

uint32_t normalize(uint32_t instruction) {
    const uint32_t op = instruction >> 26;
    if (op == 0x02 || op == 0x03) return instruction & 0xFC000000u;
    if (op == 0x0F) return instruction & 0xFFFF0000u;
    if (op == 0x08 || op == 0x09 || op == 0x0D || op >= 0x20) return instruction & 0xFFFF0000u;
    return instruction;
}

Digest windowDigest(std::span<const uint8_t> code, size_t at, uint32_t count) {
    std::vector<uint8_t> words(size_t(count) * 4);
    for (uint32_t i = 0; i < count; ++i) {
        const size_t p = at + 4 * size_t(i);
        const uint32_t w = normalize(uint32_t(code[p]) | uint32_t(code[p + 1]) << 8 | uint32_t(code[p + 2]) << 16 | uint32_t(code[p + 3]) << 24);
        for (int k = 0; k < 4; ++k) words[4 * size_t(i) + k] = static_cast<uint8_t>(w >> (8 * k));
    }
    return sha256(words);
}

std::vector<size_t> findWindow(std::span<const uint8_t> image, const Digest& digest, uint32_t count) {
    std::vector<size_t> found;
    const size_t span = size_t(count) * 4;
    for (size_t at = 0; at + span <= image.size(); at += 4)
        if (windowDigest(image, at, count) == digest) found.push_back(at);
    return found;
}

}
