#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <vector>

#include "../check.hpp"
#include "crystal_clock_item.hpp"
#include "dmabuf_texture.hpp"
#include "render/device.hpp"
#include "wallpaper/export_ring.hpp"

namespace {

class Shown : public QQuickItem {
public:
    Shown() { setFlag(ItemHasContents); }
    std::optional<wallpaper::ExportedImage> image;
    std::vector<uint64_t> modifiers;
    bool probed = false;
    bool imported = false;

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override {
        if (!probed) {
            modifiers = ps2clock::DmabufTexture::acceptedModifiers();
            probed = true;
        }
        if (!image) return old;
        auto* node = static_cast<QSGSimpleTextureNode*>(old);
        if (!node) {
            m_texture = ps2clock::DmabufTexture::import(window(), *image);
            if (!m_texture) return nullptr;
            imported = true;
            node = new QSGSimpleTextureNode;
            node->setTexture(m_texture->texture());
        }
        node->setRect(boundingRect());
        return node;
    }

private:
    std::unique_ptr<ps2clock::DmabufTexture> m_texture;
};

void spin(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) QGuiApplication::processEvents(QEventLoop::AllEvents, 10);
}

}

int main(int argc, char** argv) {
    const bool vulkan = argc > 1 && std::strcmp(argv[1], "vulkan") == 0;
    const bool linear = argc > 1 && std::strcmp(argv[1], "linear") == 0;
    if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("DISPLAY")) {
        std::printf("SKIPPED: no Wayland or X11 session\n");
        return 77;
    }
    QQuickWindow::setGraphicsApi(vulkan ? QSGRendererInterface::Vulkan : QSGRendererInterface::OpenGL);
    QGuiApplication app(argc, argv);

    if (vulkan) {
        QQuickWindow window;
        window.resize(320, 240);
        auto* clock = new ps2clock::CrystalClockItem;
        clock->setParentItem(window.contentItem());
        clock->setSize({320, 240});
        clock->setBios("/nonexistent.bin");
        window.show();
        spin(1500);
        CHECK(clock->status() == "fallback");
        CHECK(clock->message().contains("OpenGL"));
        std::printf("DmabufTextureTest passed (Vulkan scene graph: fallback)\n");
        return 0;
    }

    QQuickWindow window;
    window.resize(320, 240);
    auto* shown = new Shown;
    shown->setParentItem(window.contentItem());
    shown->setSize({320, 240});
    window.show();
    spin(500);
    CHECK(shown->probed && !shown->modifiers.empty());

    render::Device device({false, false, true});
    wallpaper::ExportRing ring(device, 320, 240, linear ? std::vector<uint64_t>{0} : shown->modifiers);
    const uint32_t index = *ring.acquire();
    if (linear) CHECK(ring.images()[index].modifier == 0);
    ring.clear(index, {0.2f, 0.4f, 0.6f, 0.0f});
    shown->image = ring.images()[index];
    shown->update();
    spin(1000);
    CHECK(shown->imported);
    const QImage grabbed = window.grabWindow().convertToFormat(QImage::Format_RGBA8888);
    CHECK(!grabbed.isNull());
    size_t wrong = 0;
    for (int y = 0; y < grabbed.height(); ++y)
        for (int x = 0; x < grabbed.width(); ++x) {
            const QColor c = grabbed.pixelColor(x, y);
            if (c.red() != 51 || c.green() != 102 || c.blue() != 153 || c.alpha() != 255) ++wrong;
        }
    if (wrong) {
        const QColor c = grabbed.pixelColor(grabbed.width() / 2, grabbed.height() / 2);
        std::fprintf(stderr, "%zu of %d pixels wrong; centre %d,%d,%d alpha %d\n", wrong, grabbed.width() * grabbed.height(), c.red(), c.green(), c.blue(), c.alpha());
        return 1;
    }
    std::printf("DmabufTextureTest passed: %dx%d, modifier 0x%llx\n", grabbed.width(), grabbed.height(), static_cast<unsigned long long>(ring.images()[index].modifier));
    return 0;
}
