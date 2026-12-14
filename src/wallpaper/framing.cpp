#include "wallpaper/framing.hpp"

#include <algorithm>
#include <cmath>

namespace wallpaper {

namespace {

constexpr double kAspect = 4.0 / 3.0;

uint32_t even(double value) { return 2 * static_cast<uint32_t>(std::lround(value / 2)); }

}

Size frameSize(const Need& need) {
    const double byHeight = need.height * kAspect;
    const double width = need.fit == Fit::Fill ? std::max<double>(need.width, std::ceil(byHeight)) : std::min<double>(need.width, std::floor(byHeight));
    const uint32_t w = 2 * static_cast<uint32_t>(std::ceil(width / 2));
    return {w, even(w / kAspect)};
}

std::vector<Size> outputsFor(std::span<const Need> needs) {
    std::vector<Size> out;
    if (needs.empty()) return out;
    Size largest{};
    for (const Need& need : needs) {
        const Size s = frameSize(need);
        if (s.width > largest.width) largest = s;
    }
    out.push_back(largest);
    for (const Need& need : needs) {
        const Size s = frameSize(need);
        if (2 * s.width < largest.width && std::ranges::find(out, s) == out.end()) out.push_back(s);
    }
    std::sort(out.begin() + 1, out.end(), [](const Size& a, const Size& b) { return a.width != b.width ? a.width > b.width : a.height > b.height; });
    return out;
}

uint32_t outputIndex(std::span<const Need> needs, std::span<const Size> outputs, const std::string& screen) {
    for (const Need& need : needs) {
        if (need.screen != screen) continue;
        const Size s = frameSize(need);
        for (size_t i = 1; i < outputs.size(); ++i)
            if (outputs[i] == s) return static_cast<uint32_t>(i);
    }
    return 0;
}

Source sourceRect(Fit fit, uint32_t screenWidth, uint32_t screenHeight) {
    if (fit == Fit::Fit || screenWidth == 0 || screenHeight == 0) return {};
    const double aspect = static_cast<double>(screenWidth) / screenHeight;
    if (aspect >= kAspect) {
        const float part = static_cast<float>(kAspect / aspect);
        return {0, (1 - part) / 2, 1, (1 + part) / 2};
    }
    const float part = static_cast<float>(aspect / kAspect);
    return {(1 - part) / 2, 0, (1 + part) / 2, 1};
}

Placement fitPlacement(uint32_t screenWidth, uint32_t screenHeight) {
    const double width = std::min<double>(screenWidth, screenHeight * kAspect);
    const double height = width / kAspect;
    return {static_cast<float>((screenWidth - width) / 2), static_cast<float>((screenHeight - height) / 2), static_cast<float>(width), static_cast<float>(height)};
}

Size renderSize(uint32_t screenWidth, uint32_t screenHeight, uint32_t lines) {
    if (lines == 0 || lines >= screenHeight) return {screenWidth, screenHeight};
    const double scale = double(lines) / screenHeight;
    return {std::max<uint32_t>(1, static_cast<uint32_t>(std::lround(screenWidth * scale))), lines};
}

uint32_t paceFor(uint32_t limitHz, double refreshHz) {
    uint32_t rate = kConsoleMilliHz;
    if (limitHz == 30) rate = kConsoleMilliHz / 2;
    else if (limitHz == 20) rate = kConsoleMilliHz / 3;
    else if (limitHz == 15) rate = kConsoleMilliHz / 4;
    if (refreshHz > 0) rate = std::min(rate, static_cast<uint32_t>(std::max(1.0, std::round(refreshHz * 1000.0))));
    return rate;
}

void Pacer::setRate(uint32_t milliHz) { m_rate = std::clamp<uint32_t>(milliHz, 1, kConsoleMilliHz); }

void Pacer::restart() { m_credit = kConsoleMilliHz - m_rate; }

bool Pacer::tick() {
    m_credit += m_rate;
    if (m_credit < kConsoleMilliHz) return false;
    m_credit -= kConsoleMilliHz;
    return true;
}

}
