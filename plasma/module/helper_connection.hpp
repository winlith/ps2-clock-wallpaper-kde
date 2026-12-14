#pragma once
#include <QObject>
#include <QProcess>
#include <QSize>
#include <QSocketNotifier>
#include <QString>
#include <QTimer>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "wallpaper/framing.hpp"
#include "wallpaper/protocol.hpp"

namespace ps2clock {

class HelperConnection : public QObject {
    Q_OBJECT
public:
    struct Options {
        QString helper;
        int backoffUnitMs = 1000;
        int stallMs = 1000;
    };

    static std::shared_ptr<HelperConnection> shared(const QString& bios);
    static QString defaultHelper();

    HelperConnection(QString bios, Options options);
    ~HelperConnection() override;

    void setModifiers(std::vector<uint64_t> modifiers);
    void need(const QString& screen, QSize pixels, wallpaper::Fit fit);
    void gone(const QString& screen);
    void setVisible(const QString& screen, bool visible);
    void setPace(const QString& screen, uint32_t rate, uint32_t samples);
    Q_SLOT void setLocked(bool locked);
    void release(int output, int index);

    const std::vector<wallpaper::ExportedImage>& images(int output) const;
    int outputFor(const QString& screen) const;
    int restarts() const { return m_restarts; }

signals:
    void buffers(int output);
    void frame(int output, int index);
    void failed(const QString& kind, const QString& text);

private:
    void start();
    void stop();
    void crashed();
    void readSocket();
    void send(const std::string& line);
    void checkStall();
    void updatePause();
    void updatePace();
    void closeImages();
    std::vector<wallpaper::Need> needs() const;
    int screensOn(int output) const;

    QString m_bios;
    Options m_options;
    std::vector<uint64_t> m_modifiers;
    std::map<QString, wallpaper::Need> m_needs;
    std::map<QString, bool> m_visible;
    std::map<QString, wallpaper::protocol::Pace> m_paces;
    std::optional<wallpaper::protocol::Pace> m_sentPace;
    bool m_locked = false;
    std::map<int, std::vector<wallpaper::ExportedImage>> m_images;
    std::map<std::pair<int, int>, int> m_holders;
    std::unique_ptr<QProcess> m_process;
    std::unique_ptr<QSocketNotifier> m_notifier;
    std::unique_ptr<wallpaper::protocol::Reader> m_reader;
    int m_socket = -1;
    bool m_ready = false;
    bool m_paused = false;
    bool m_stopped = false;
    qint64 m_lastFrame = 0;
    int m_restarts = 0;
    std::deque<qint64> m_crashTimes;
    QTimer m_restartTimer;
    QTimer m_stallTimer;
};

}
