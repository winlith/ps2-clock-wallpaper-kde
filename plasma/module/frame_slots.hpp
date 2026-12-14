#pragma once
#include <vector>

namespace ps2clock {

class FrameSlots {
public:
    struct Release {
        int output = -1, index = -1;
        bool operator==(const Release&) const = default;
    };

    std::vector<Release> adopt(int output);
    std::vector<Release> frame(int output, int index, int mine, bool imagesReady, bool shown);
    std::vector<Release> present();

    int output() const { return m_output; }
    int pending() const { return m_pending; }
    int shown() const { return m_shown; }
    int version() const { return m_version; }

private:
    int m_output = -1;
    int m_pending = -1;
    int m_shown = -1;
    int m_version = 0;
};

}
