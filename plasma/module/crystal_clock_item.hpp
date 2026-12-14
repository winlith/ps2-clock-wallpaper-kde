#pragma once
#include <QQuickItem>
#include <QString>
#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "dmabuf_texture.hpp"
#include "frame_slots.hpp"
#include "helper_connection.hpp"

namespace ps2clock {

class CrystalClockItem : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(CrystalClock)
    Q_PROPERTY(QString bios READ bios WRITE setBios NOTIFY biosChanged)
    Q_PROPERTY(bool fill READ fill WRITE setFill NOTIFY fillChanged)
    Q_PROPERTY(int frameRate READ frameRate WRITE setFrameRate NOTIFY frameRateChanged)
    Q_PROPERTY(int resolution READ resolution WRITE setResolution NOTIFY resolutionChanged)
    Q_PROPERTY(bool antialiasing READ antialiasing WRITE setAntialiasing NOTIFY antialiasingChanged)
    Q_PROPERTY(QString screenName READ screenName WRITE setScreenName NOTIFY screenNameChanged)
    Q_PROPERTY(bool covered READ covered WRITE setCovered NOTIFY coveredChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString message READ message NOTIFY statusChanged)

public:
    explicit CrystalClockItem(QQuickItem* parent = nullptr);
    ~CrystalClockItem() override;

    QString bios() const { return m_bios; }
    void setBios(const QString& bios);
    bool fill() const { return m_fill; }
    void setFill(bool fill);
    int frameRate() const { return m_frameRate; }
    void setFrameRate(int frameRate);
    int resolution() const { return m_resolution; }
    void setResolution(int lines);
    bool antialiasing() const { return m_antialiasing; }
    void setAntialiasing(bool antialiasing);
    QString screenName() const { return m_screenName; }
    void setScreenName(const QString& name);
    bool covered() const { return m_covered; }
    void setCovered(bool covered);
    QString status() const { return m_status; }
    QString message() const { return m_message; }

signals:
    void biosChanged();
    void fillChanged();
    void frameRateChanged();
    void antialiasingChanged();
    void resolutionChanged();
    void screenNameChanged();
    void coveredChanged();
    void statusChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& now, const QRectF& before) override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;
    void releaseResources() override;

private:
    void restart();
    void connectHelper();
    void sendNeed();
    void sendPace();
    void followScreen();
    void updateVisibility();
    void fallback(const QString& message);
    void running();
    QString screenKey() const { return m_key; }
    void releaseAll(const std::vector<FrameSlots::Release>& released);
    void settle(const std::vector<FrameSlots::Release>& released, FrameSlots::Release shownBefore);
    void flushReleases();

    QString m_bios;
    bool m_fill = true;
    int m_frameRate = 60;
    bool m_antialiasing = true;
    int m_resolution = 0;
    QMetaObject::Connection m_screenWatch;
    QMetaObject::Connection m_refreshWatch;
    QString m_screenName;
    bool m_covered = false;
    QString m_status = QStringLiteral("fallback");
    QString m_message;
    std::shared_ptr<HelperConnection> m_connection;
    std::optional<std::vector<uint64_t>> m_modifiers;
    bool m_modifiersAsked = false;
    FrameSlots m_slots;
    std::vector<FrameSlots::Release> m_toRelease;
    bool m_failed = false;
    bool m_importFailed = false;
    QString m_key;
    QMetaObject::Connection m_visibilityWatch;

    struct RenderState;
    std::shared_ptr<RenderState> m_render;
};

}
