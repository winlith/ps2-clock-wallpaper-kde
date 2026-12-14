#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include "../check.hpp"
#include "scene/program_image.hpp"

namespace {

void put32(std::vector<uint8_t>& d, size_t at, uint32_t v) {
    for (int i = 0; i < 4; ++i) d[at + i] = static_cast<uint8_t>(v >> (8 * i));
}
void put16(std::vector<uint8_t>& d, size_t at, uint16_t v) {
    d[at] = static_cast<uint8_t>(v);
    d[at + 1] = static_cast<uint8_t>(v >> 8);
}

std::vector<uint8_t> tinyElf() {
    std::vector<uint8_t> elf(0x54 + 16, 0);
    std::memcpy(elf.data(), "\x7f" "ELF", 4);
    put32(elf, 28, 0x34);
    put16(elf, 42, 0x20);
    put16(elf, 44, 1);
    put32(elf, 0x34, 1);
    put32(elf, 0x34 + 4, 0x54);
    put32(elf, 0x34 + 8, 0x1000);
    put32(elf, 0x34 + 16, 16);
    std::memcpy(elf.data() + 0x54, "ab\0", 3);
    put32(elf, 0x54 + 4, 0x12345678);
    return elf;
}

}

int main() {
    const scene::ProgramImage program(tinyElf());
    std::vector<std::pair<uint32_t, uint32_t>> reads;
    program.observe([&](uint32_t address, uint32_t length) { reads.emplace_back(address, length); });
    CHECK(program.word(0x1004) == 0x12345678u);
    CHECK(program.string(0x1000) == "ab");
    CHECK(reads.size() == 2);
    CHECK(reads[0] == std::make_pair(0x1004u, 4u));
    CHECK(reads[1] == std::make_pair(0x1000u, 3u));
    program.observe(nullptr);
    CHECK(program.word(0x1004) == 0x12345678u);
    CHECK(reads.size() == 2);
    std::printf("ProgramImageTest passed\n");
    return 0;
}
