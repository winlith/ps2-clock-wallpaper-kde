#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace wallpaper {

enum class Fit : uint8_t { Fill, Fit };

inline constexpr uint32_t kConsoleMilliHz = 59940;
inline constexpr uint32_t kCrop = 1;

struct Need {
    std::string screen;
    uint32_t width = 0, height = 0;
    Fit fit = Fit::Fill;
};

struct Size {
    uint32_t width = 0, height = 0;
    bool operator==(const Size&) const = default;
};

struct Source {
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
};

struct Placement {
    float x = 0, y = 0, width = 0, height = 0;
};

Size frameSize(const Need& need);
std::vector<Size> outputsFor(std::span<const Need> needs);
uint32_t outputIndex(std::span<const Need> needs, std::span<const Size> outputs, const std::string& screen);
Source sourceRect(Fit fit, uint32_t screenWidth, uint32_t screenHeight);
Placement fitPlacement(uint32_t screenWidth, uint32_t screenHeight);
uint32_t paceFor(uint32_t limitHz, double refreshHz);
Size renderSize(uint32_t screenWidth, uint32_t screenHeight, uint32_t lines);

class Pacer {
public:
    void setRate(uint32_t milliHz);
    void restart();
    bool tick();
    uint32_t rate() const { return m_rate; }

private:
    uint32_t m_rate = kConsoleMilliHz;
    uint32_t m_credit = 0;
};

}
