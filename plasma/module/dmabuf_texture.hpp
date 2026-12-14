#pragma once
#include <QQuickWindow>
#include <QSGTexture>
#include <cstdint>
#include <memory>
#include <vector>

#include "wallpaper/protocol.hpp"

namespace ps2clock {

std::vector<uint64_t> offeredModifiers(bool canImport, bool canQuery, std::vector<uint64_t> queried);

class DmabufTexture {
public:
    static std::vector<uint64_t> acceptedModifiers();
    static std::unique_ptr<DmabufTexture> import(QQuickWindow* window, const wallpaper::ExportedImage& image);

    ~DmabufTexture();
    DmabufTexture(const DmabufTexture&) = delete;
    DmabufTexture& operator=(const DmabufTexture&) = delete;

    QSGTexture* texture() const { return m_texture.get(); }
    QSize size() const { return m_size; }

private:
    DmabufTexture() = default;

    void* m_display = nullptr;
    void* m_image = nullptr;
    unsigned m_name = 0;
    QSize m_size;
    std::unique_ptr<QSGTexture> m_texture;
};

}
