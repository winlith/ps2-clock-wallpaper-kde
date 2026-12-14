#pragma once
#include <filesystem>

namespace wallpaper {

struct HelperOptions {
    std::filesystem::path bios, cache, shaders;
    bool validation = false;
    bool syncValidation = false;
};

int runHelper(int socket, const HelperOptions& options);

}
