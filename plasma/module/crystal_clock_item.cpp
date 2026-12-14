#include "crystal_clock_item.hpp"

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QQuickWindow>
#include <QScreen>
#include <QRunnable>
#include <QSGRendererInterface>
#include <QSGSimpleRectNode>
#include <QSGSimpleTextureNode>

namespace ps2clock {

namespace {

const QColor kFallback(0x0b, 0x0a, 0x1c);
constexpr GLuint64 kGpuWaitNs = 100'000'000;

void waitForGpu() {
    QOpenGLContext* context = QOpenGLContext::currentContext();
    if (!context) return;
    const QSurfaceFormat format = context->format();
    const bool hasSync = context->isOpenGLES() ? format.majorVersion() >= 3 : (format.version() >= qMakePair(3, 2) || context->hasExtension("GL_ARB_sync"));
    if (!hasSync) {
        context->functions()->glFinish();
        return;
    }
    QOpenGLExtraFunctions* gl = context->extraFunctions();
    const GLsync fence = gl->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!fence) return;
    gl->glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, kGpuWaitNs);
    gl->glDeleteSync(fence);
}
int serial = 0;

}

struct CrystalClockItem::RenderState {
    std::array<std::unique_ptr<DmabufTexture>, 3> textures;
    int version = -1;
};

CrystalClockItem::CrystalClockItem(QQuickItem* parent) : QQuickItem(parent), m_render(std::make_shared<RenderState>()) {
    setFlag(ItemHasContents);
    m_key = QStringLiteral("item#%1").arg(++serial);
    connect(this, &QQuickItem::visibleChanged, this, [this] { updateVisibility(); });
}

CrystalClockItem::~CrystalClockItem() {
    if (m_connection) m_connection->gone(screenKey());
    if (window()) releaseResources();
}

void CrystalClockItem::settle(const std::vector<FrameSlots::Release>& released, FrameSlots::Release shownBefore) {
    for (const FrameSlots::Release& r : released) {
        if (r == shownBefore) {
            m_toRelease.push_back(r);
            update();
        } else if (m_connection) {
            m_connection->release(r.output, r.index);
        }
    }
}

void CrystalClockItem::releaseAll(const std::vector<FrameSlots::Release>& released) {
    if (!m_connection) return;
    for (const FrameSlots::Release& r : released) m_connection->release(r.output, r.index);
}

void CrystalClockItem::setBios(const QString& bios) {
    if (bios == m_bios) return;
    m_bios = bios;
    emit biosChanged();
    restart();
}

void CrystalClockItem::setFill(bool fill) {
    if (fill == m_fill) return;
    m_fill = fill;
    emit fillChanged();
    sendNeed();
    update();
}

void CrystalClockItem::setFrameRate(int frameRate) {
    if (frameRate == m_frameRate) return;
    m_frameRate = frameRate;
    emit frameRateChanged();
    sendPace();
}

void CrystalClockItem::setResolution(int lines) {
    if (lines == m_resolution) return;
    m_resolution = lines;
    emit resolutionChanged();
    sendNeed();
}

void CrystalClockItem::setAntialiasing(bool antialiasing) {
    if (antialiasing == m_antialiasing) return;
    m_antialiasing = antialiasing;
    emit antialiasingChanged();
    sendPace();
}

void CrystalClockItem::sendPace() {
    if (!m_connection) return;
    const double refresh = window() && window()->screen() ? window()->screen()->refreshRate() : 0.0;
    m_connection->setPace(screenKey(), wallpaper::paceFor(static_cast<uint32_t>(std::max(0, m_frameRate)), refresh), m_antialiasing ? 4u : 1u);
}

void CrystalClockItem::followScreen() {
    disconnect(m_refreshWatch);
    if (window() && window()->screen()) m_refreshWatch = connect(window()->screen(), &QScreen::refreshRateChanged, this, [this] { sendPace(); });
    sendPace();
}

void CrystalClockItem::setScreenName(const QString& name) {
    if (name == m_screenName) return;
    if (m_connection) m_connection->gone(screenKey());
    m_screenName = name;
    m_key = QStringLiteral("%1#%2").arg(name.isEmpty() ? QStringLiteral("item") : QString(name).replace(QLatin1Char(' '), QLatin1Char('_'))).arg(++serial);
    emit screenNameChanged();
    sendNeed();
    sendPace();
    updateVisibility();
}

void CrystalClockItem::setCovered(bool covered) {
    if (covered == m_covered) return;
    m_covered = covered;
    emit coveredChanged();
    updateVisibility();
}

void CrystalClockItem::fallback(const QString& message) {
    if (m_status == QStringLiteral("fallback") && m_message == message) return;
    m_status = QStringLiteral("fallback");
    m_message = message;
    emit statusChanged();
    update();
}

void CrystalClockItem::running() {
    if (m_status == QStringLiteral("running")) return;
    m_status = QStringLiteral("running");
    m_message.clear();
    emit statusChanged();
}

void CrystalClockItem::restart() {
    if (m_connection) {
        m_connection->disconnect(this);
        m_connection->gone(screenKey());
        m_connection.reset();
    }
    m_slots = FrameSlots();
    m_toRelease.clear();
    m_failed = false;
    m_importFailed = false;
    if (m_bios.isEmpty()) {
        fallback(QStringLiteral("Choose your PS2 BIOS dump in the wallpaper's settings."));
        return;
    }
    if (!m_modifiers) {
        update();
        return;
    }
    if (m_modifiers->empty()) {
        fallback(QStringLiteral("This GPU's EGL accepts no DMA-BUF images in the format the wallpaper uses."));
        return;
    }
    m_connection = HelperConnection::shared(m_bios);
    m_connection->setModifiers(*m_modifiers);
    connectHelper();
    sendNeed();
    sendPace();
    updateVisibility();
}

void CrystalClockItem::connectHelper() {
    HelperConnection* connection = m_connection.get();
    connect(connection, &HelperConnection::buffers, this, [this](int output) {
        if (output != m_connection->outputFor(screenKey())) return;
        const FrameSlots::Release shownBefore{m_slots.output(), m_slots.shown()};
        settle(m_slots.adopt(output), shownBefore);
        m_importFailed = false;
        update();
    });
    connect(connection, &HelperConnection::frame, this, [this](int output, int index) {
        const int mine = m_connection->outputFor(screenKey());
        const int before = m_slots.version();
        const bool shown = isVisible() && window() && window()->isVisible() && !m_covered;
        const FrameSlots::Release shownBefore{m_slots.output(), m_slots.shown()};
        settle(m_slots.frame(output, index, mine, !m_connection->images(output).empty(), shown), shownBefore);
        if (output != mine) return;
        if (m_slots.version() != before) m_importFailed = false;
        m_failed = false;
        if (shown && !m_importFailed) running();
        update();
    });
    connect(connection, &HelperConnection::failed, this, [this](const QString& kind, const QString& text) {
        m_failed = true;
        fallback(kind == QStringLiteral("bios") ? QStringLiteral("This BIOS cannot be used: ") + text : text);
    });
}

void CrystalClockItem::sendNeed() {
    if (!m_connection || width() <= 0 || height() <= 0) return;
    const qreal ratio = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const wallpaper::Size size = wallpaper::renderSize(static_cast<uint32_t>(qRound(width() * ratio)), static_cast<uint32_t>(qRound(height() * ratio)), static_cast<uint32_t>(std::max(0, m_resolution)));
    m_connection->need(screenKey(), QSize(static_cast<int>(size.width), static_cast<int>(size.height)), m_fill ? wallpaper::Fit::Fill : wallpaper::Fit::Fit);
}

void CrystalClockItem::updateVisibility() {
    if (!m_connection) return;
    const bool visible = isVisible() && window() && window()->isVisible() && window()->visibility() != QWindow::Minimized && !m_covered;
    m_connection->setVisible(screenKey(), visible);
}

void CrystalClockItem::geometryChange(const QRectF& now, const QRectF& before) {
    QQuickItem::geometryChange(now, before);
    if (now.size() != before.size()) sendNeed();
}

void CrystalClockItem::itemChange(ItemChange change, const ItemChangeData& value) {
    QQuickItem::itemChange(change, value);
    if (change != ItemSceneChange || !value.window) return;
    disconnect(m_visibilityWatch);
    m_visibilityWatch = connect(value.window, &QWindow::visibilityChanged, this, [this] { updateVisibility(); });
    disconnect(m_screenWatch);
    m_screenWatch = connect(value.window, &QWindow::screenChanged, this, [this] { followScreen(); });
    followScreen();
    sendNeed();
    updateVisibility();
}

void CrystalClockItem::releaseResources() {
    if (!window()) return;
    window()->scheduleRenderJob(QRunnable::create([state = std::move(m_render)] {}), QQuickWindow::BeforeSynchronizingStage);
    m_render = std::make_shared<RenderState>();
}

QSGNode* CrystalClockItem::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* root = old;
    QSGSimpleRectNode* background = nullptr;
    QSGSimpleTextureNode* picture = nullptr;
    if (!root) {
        root = new QSGNode;
        background = new QSGSimpleRectNode;
        root->appendChildNode(background);
    } else {
        background = static_cast<QSGSimpleRectNode*>(root->firstChild());
        picture = static_cast<QSGSimpleTextureNode*>(background->nextSibling());
    }
    background->setRect(boundingRect());
    const auto noPicture = [&] {
        if (!picture) return;
        root->removeChildNode(picture);
        delete picture;
    };

    if (window()->rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL) {
        background->setColor(kFallback);
        noPicture();
        QMetaObject::invokeMethod(this, [this] { fallback(QStringLiteral("The PS2 Crystal Clock wallpaper needs Qt Quick on OpenGL.")); }, Qt::QueuedConnection);
        return root;
    }
    flushReleases();
    if (!m_modifiersAsked) {
        m_modifiersAsked = true;
        const std::vector<uint64_t> modifiers = DmabufTexture::acceptedModifiers();
        QMetaObject::invokeMethod(this, [this, modifiers] {
            m_modifiers = modifiers;
            restart();
        }, Qt::QueuedConnection);
    }
    const bool live = m_connection && !m_failed && !m_importFailed && m_slots.output() >= 0 && m_slots.pending() >= 0 && m_status == QStringLiteral("running");
    background->setColor(live ? QColor(Qt::black) : kFallback);
    if (!live) {
        noPicture();
        return root;
    }

    RenderState& state = *m_render;
    if (state.version != m_slots.version()) {
        state.textures = {};
        const std::vector<wallpaper::ExportedImage>& images = m_connection->images(m_slots.output());
        for (size_t i = 0; i < images.size() && i < state.textures.size(); ++i) state.textures[i] = DmabufTexture::import(window(), images[i]);
        state.version = m_slots.version();
    }
    const int pending = m_slots.pending();
    DmabufTexture* texture = pending < static_cast<int>(state.textures.size()) ? state.textures[static_cast<size_t>(pending)].get() : nullptr;
    if (!texture) {
        background->setColor(kFallback);
        noPicture();
        m_importFailed = true;
        QMetaObject::invokeMethod(this, [this] { fallback(QStringLiteral("The helper's images could not be imported into OpenGL.")); }, Qt::QueuedConnection);
        return root;
    }
    if (!picture) {
        picture = new QSGSimpleTextureNode;
        root->appendChildNode(picture);
    }
    picture->setTexture(texture->texture());
    const wallpaper::Fit fit = m_fill ? wallpaper::Fit::Fill : wallpaper::Fit::Fit;
    const wallpaper::Source source = wallpaper::sourceRect(fit, static_cast<uint32_t>(width()), static_cast<uint32_t>(height()));
    const QSizeF size = texture->size();
    picture->setSourceRect(QRectF(source.u0 * size.width(), source.v0 * size.height(), (source.u1 - source.u0) * size.width(), (source.v1 - source.v0) * size.height()));
    if (m_fill) picture->setRect(boundingRect());
    else {
        const wallpaper::Placement place = wallpaper::fitPlacement(static_cast<uint32_t>(width()), static_cast<uint32_t>(height()));
        picture->setRect(QRectF(place.x, place.y, place.width, place.height));
    }
    picture->setFiltering(QSGTexture::Linear);
    for (const FrameSlots::Release& r : m_slots.present()) m_toRelease.push_back(r);
    flushReleases();
    return root;
}

void CrystalClockItem::flushReleases() {
    if (m_toRelease.empty()) return;
    waitForGpu();
    const std::vector<FrameSlots::Release> released = std::exchange(m_toRelease, {});
    QMetaObject::invokeMethod(this, [this, released] { releaseAll(released); }, Qt::QueuedConnection);
}

}
