#include "frame_slots.hpp"

namespace ps2clock {

std::vector<FrameSlots::Release> FrameSlots::adopt(int output) {
    std::vector<Release> released;
    if (m_output >= 0 && m_output != output) {
        if (m_pending >= 0 && m_pending != m_shown) released.push_back({m_output, m_pending});
        if (m_shown >= 0) released.push_back({m_output, m_shown});
    }
    m_output = output;
    m_pending = m_shown = -1;
    ++m_version;
    return released;
}

std::vector<FrameSlots::Release> FrameSlots::frame(int output, int index, int mine, bool imagesReady, bool shown) {
    if (output != mine) return {};
    std::vector<Release> released;
    if (output != m_output) {
        if (!imagesReady) return {{output, index}};
        released = adopt(output);
    }
    if (!shown) {
        released.push_back({output, index});
        return released;
    }
    if (m_pending >= 0 && m_pending != m_shown) released.push_back({output, m_pending});
    m_pending = index;
    return released;
}

std::vector<FrameSlots::Release> FrameSlots::present() {
    if (m_shown == m_pending) return {};
    std::vector<Release> released;
    if (m_shown >= 0) released.push_back({m_output, m_shown});
    m_shown = m_pending;
    return released;
}

}
