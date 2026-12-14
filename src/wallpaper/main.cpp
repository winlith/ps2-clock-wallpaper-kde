#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "wallpaper/helper.hpp"

namespace {

std::filesystem::path cacheHome() {
    if (const char* xdg = std::getenv("XDG_CACHE_HOME"); xdg && *xdg) return std::filesystem::path(xdg) / "ps2-clock-wallpaper";
    if (const char* home = std::getenv("HOME"); home && *home) return std::filesystem::path(home) / ".cache" / "ps2-clock-wallpaper";
    return std::filesystem::current_path() / "cache";
}

}

int main(int argc, char** argv) {
    int socket = -1;
    wallpaper::HelperOptions options;
    options.cache = cacheHome();
    options.shaders = std::filesystem::canonical("/proc/self/exe").parent_path() / "shaders";
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const bool more = i + 1 < argc;
        if (arg == "--socket" && more) socket = std::atoi(argv[++i]);
        else if (arg == "--bios" && more) options.bios = argv[++i];
        else if (arg == "--cache" && more) options.cache = argv[++i];
        else if (arg == "--shaders" && more) options.shaders = argv[++i];
        else if (arg == "--validate" && more && std::string(argv[i + 1]) == "sync") options.validation = options.syncValidation = (++i, true);
        else {
            std::fprintf(stderr, "usage: PS2ClockWallpaper --socket fd --bios rom.bin [--cache dir] [--shaders dir] [--validate sync]\n");
            return 2;
        }
    }
    if (socket < 0 || options.bios.empty()) {
        std::fprintf(stderr, "PS2ClockWallpaper: --socket and --bios are required\n");
        return 2;
    }
    return wallpaper::runHelper(socket, options);
}
