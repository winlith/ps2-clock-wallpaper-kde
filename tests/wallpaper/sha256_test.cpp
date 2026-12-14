#include <cstdio>
#include <string>
#include <vector>

#include "../check.hpp"
#include "wallpaper/sha256.hpp"

namespace {

std::string of(const std::string& text) {
    return wallpaper::hex(wallpaper::sha256({reinterpret_cast<const uint8_t*>(text.data()), text.size()}));
}

}

int main() {
    CHECK(of("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(of("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    const std::vector<uint8_t> million(1000000, 'a');
    CHECK(wallpaper::hex(wallpaper::sha256(million)) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    std::printf("Sha256Test passed\n");
    return 0;
}
