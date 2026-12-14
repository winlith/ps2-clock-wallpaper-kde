#include "helper_connection.hpp"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QElapsedTimer>
#include <algorithm>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

namespace ps2clock {

namespace {

constexpr int kCrashLimit = 5;
constexpr qint64 kCrashWindowMs = 60000;
constexpr int kBackoffCapUnits = 30;
constexpr int kChildSocket = 3;

qint64 now() {
    static QElapsedTimer clock = [] {
        QElapsedTimer t;
        t.start();
        return t;
    }();
    return clock.elapsed();
}

}

std::shared_ptr<HelperConnection> HelperConnection::shared(const QString& bios) {
    static std::map<QString, std::weak_ptr<HelperConnection>> connections;
    if (auto existing = connections[bios].lock()) return existing;
    auto created = std::make_shared<HelperConnection>(bios, Options{defaultHelper()});
    connections[bios] = created;
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString service = QStringLiteral("org.freedesktop.ScreenSaver");
    bus.connect(service, QString(), service, QStringLiteral("ActiveChanged"), created.get(), SLOT(setLocked(bool)));
    auto* call = new QDBusPendingCallWatcher(bus.asyncCall(QDBusMessage::createMethodCall(service, QStringLiteral("/ScreenSaver"), service, QStringLiteral("GetActive"))), created.get());
    QObject::connect(call, &QDBusPendingCallWatcher::finished, created.get(), [connection = created.get()](QDBusPendingCallWatcher* watcher) {
        const QDBusPendingReply<bool> reply = *watcher;
        if (reply.isValid()) connection->setLocked(reply.value());
        watcher->deleteLater();
    });
    return created;
}

QString HelperConnection::defaultHelper() {
    const QByteArray fromEnvironment = qgetenv("PS2CLOCK_HELPER");
    return fromEnvironment.isEmpty() ? QStringLiteral(PS2CLOCK_HELPER_DEFAULT) : QString::fromUtf8(fromEnvironment);
}

HelperConnection::HelperConnection(QString bios, Options options) : m_bios(std::move(bios)), m_options(std::move(options)) {
    m_restartTimer.setSingleShot(true);
    connect(&m_restartTimer, &QTimer::timeout, this, [this] { start(); });
    m_stallTimer.setInterval(std::max(50, m_options.stallMs / 4));
    connect(&m_stallTimer, &QTimer::timeout, this, [this] { checkStall(); });
}

HelperConnection::~HelperConnection() {
    stop();
    closeImages();
}

void HelperConnection::setModifiers(std::vector<uint64_t> modifiers) { m_modifiers = std::move(modifiers); }

std::vector<wallpaper::Need> HelperConnection::needs() const {
    std::vector<wallpaper::Need> out;
    for (const auto& [screen, need] : m_needs) out.push_back(need);
    return out;
}

void HelperConnection::need(const QString& screen, QSize pixels, wallpaper::Fit fit) {
    wallpaper::Need n{screen.toStdString(), static_cast<uint32_t>(std::max(1, pixels.width())), static_cast<uint32_t>(std::max(1, pixels.height())), fit};
    m_needs[screen] = n;
    if (m_stopped) {
        m_stopped = false;
        m_crashTimes.clear();
    }
    if (!m_process && !m_restartTimer.isActive()) start();
    else if (m_ready) send(wallpaper::protocol::need(n));
    updatePause();
}

void HelperConnection::gone(const QString& screen) {
    m_needs.erase(screen);
    m_visible.erase(screen);
    m_paces.erase(screen);
    if (m_needs.empty()) {
        stop();
        return;
    }
    if (m_ready) send(wallpaper::protocol::gone(screen.toStdString()));
    updatePause();
    updatePace();
}

void HelperConnection::setVisible(const QString& screen, bool visible) {
    m_visible[screen] = visible;
    updatePause();
    updatePace();
}

void HelperConnection::setPace(const QString& screen, uint32_t rate, uint32_t samples) {
    m_paces[screen] = {rate, samples};
    updatePace();
}

void HelperConnection::setLocked(bool locked) {
    m_locked = locked;
    updatePause();
}

void HelperConnection::updatePace() {
    wallpaper::protocol::Pace pace{0, 1};
    bool any = false;
    for (const auto& [screen, need] : m_needs) {
        const auto found = m_paces.find(screen);
        const wallpaper::protocol::Pace own = found == m_paces.end() ? wallpaper::protocol::Pace{} : found->second;
        pace.samples = std::max(pace.samples, own.samples);
        const auto visible = m_visible.find(screen);
        if (visible != m_visible.end() && !visible->second) continue;
        pace.rate = std::max(pace.rate, own.rate);
        any = true;
    }
    if (!any || pace.rate == 0) return;
    if (m_sentPace && m_sentPace->rate == pace.rate && m_sentPace->samples == pace.samples) return;
    if (!m_ready) return;
    m_sentPace = pace;
    send(wallpaper::protocol::pace(pace));
}

void HelperConnection::updatePause() {
    const bool paused = !m_needs.empty() && (m_locked || std::ranges::all_of(m_needs, [&](const auto& entry) {
        const auto found = m_visible.find(entry.first);
        return found != m_visible.end() && !found->second;
    }));
    if (paused == m_paused) return;
    m_paused = paused;
    if (!paused) m_lastFrame = now();
    if (m_ready) send(paused ? "pause" : "resume");
}

void HelperConnection::release(int output, int index) {
    const auto key = std::make_pair(output, index);
    auto held = m_holders.find(key);
    if (held == m_holders.end()) return;
    if (--held->second > 0) return;
    m_holders.erase(held);
    if (m_ready) send(wallpaper::protocol::release(static_cast<uint32_t>(output), static_cast<uint32_t>(index)));
}

int HelperConnection::screensOn(int output) const {
    int count = 0;
    for (const auto& [screen, need] : m_needs)
        if (outputFor(screen) == output) ++count;
    return std::max(1, count);
}

const std::vector<wallpaper::ExportedImage>& HelperConnection::images(int output) const {
    static const std::vector<wallpaper::ExportedImage> none;
    const auto found = m_images.find(output);
    return found == m_images.end() ? none : found->second;
}

int HelperConnection::outputFor(const QString& screen) const {
    const std::vector<wallpaper::Need> all = needs();
    const std::vector<wallpaper::Size> outputs = wallpaper::outputsFor(all);
    return static_cast<int>(wallpaper::outputIndex(all, outputs, screen.toStdString()));
}

void HelperConnection::start() {
    if (m_needs.empty() || m_stopped) return;
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair) != 0) {
        emit failed(QStringLiteral("capability"), QStringLiteral("cannot create the helper's socket"));
        return;
    }
    m_socket = pair[0];
    const int child = pair[1];
    m_process = std::make_unique<QProcess>();
    m_process->setProgram(m_options.helper);
    m_process->setArguments({QStringLiteral("--socket"), QString::number(kChildSocket), QStringLiteral("--bios"), m_bios});
    m_process->setProcessChannelMode(QProcess::ForwardedChannels);
    m_process->setChildProcessModifier([child] {
        if (child == kChildSocket) fcntl(kChildSocket, F_SETFD, 0);
        else dup2(child, kChildSocket);
    });
    QProcess* process = m_process.get();
    connect(process, &QProcess::finished, this, [this, process] {
        if (process != m_process.get()) return;
        readSocket();
        crashed();
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (process != m_process.get() || error != QProcess::FailedToStart) return;
        emit failed(QStringLiteral("capability"), QStringLiteral("cannot start ") + m_options.helper);
        m_stopped = true;
        stop();
    });
    m_process->start();
    close(child);
    m_reader = std::make_unique<wallpaper::protocol::Reader>(m_socket);
    m_notifier = std::make_unique<QSocketNotifier>(m_socket, QSocketNotifier::Read);
    connect(m_notifier.get(), &QSocketNotifier::activated, this, [this] { readSocket(); });
    m_ready = false;
    m_lastFrame = now();
    m_stallTimer.start();
    send(wallpaper::protocol::hello(m_modifiers));
}

void HelperConnection::stop() {
    m_stallTimer.stop();
    m_restartTimer.stop();
    m_notifier.reset();
    if (m_process) {
        QProcess* process = m_process.release();
        process->disconnect(this);
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(1000);
        }
        process->deleteLater();
    }
    m_reader.reset();
    if (m_socket >= 0) close(m_socket);
    m_socket = -1;
    m_ready = false;
}

void HelperConnection::crashed() {
    stop();
    if (m_stopped || m_needs.empty()) return;
    const qint64 t = now();
    m_crashTimes.push_back(t);
    while (!m_crashTimes.empty() && t - m_crashTimes.front() > kCrashWindowMs) m_crashTimes.pop_front();
    if (static_cast<int>(m_crashTimes.size()) >= kCrashLimit) {
        m_stopped = true;
        emit failed(QStringLiteral("crash"), QStringLiteral("the wallpaper's helper stopped %1 times in a minute").arg(kCrashLimit));
        return;
    }
    ++m_restarts;
    const int units = std::min(kBackoffCapUnits, 1 << (m_crashTimes.size() - 1));
    m_restartTimer.start(units * m_options.backoffUnitMs);
}

void HelperConnection::send(const std::string& line) {
    if (m_socket < 0) return;
    try {
        wallpaper::protocol::send(m_socket, {line, {}});
    } catch (const std::exception&) {
    }
}

void HelperConnection::readSocket() {
    if (!m_reader) return;
    while (auto message = m_reader->next()) {
        const std::string& line = message->line;
        if (!m_ready && wallpaper::protocol::parseHello(line)) {
            m_ready = true;
            for (const wallpaper::Need& n : needs()) send(wallpaper::protocol::need(n));
            m_sentPace.reset();
            updatePace();
            if (m_paused) send("pause");
        } else if (auto buffers = wallpaper::protocol::parseBuffers(line); buffers && message->fds.size() == 3) {
            const int output = static_cast<int>(buffers->output);
            for (const wallpaper::ExportedImage& old : m_images[output])
                if (old.fd >= 0) close(old.fd);
            std::vector<wallpaper::ExportedImage>& images = m_images[output];
            images.clear();
            std::erase_if(m_holders, [&](const auto& entry) { return entry.first.first == output; });
            for (int fd : message->fds) {
                wallpaper::ExportedImage image = buffers->image;
                image.fd = fd;
                images.push_back(image);
            }
            emit this->buffers(output);
        } else if (buffers) {
            for (int fd : message->fds) close(fd);
            if (m_process) m_process->kill();
            return;
        } else if (const auto frame = wallpaper::protocol::parseFrame(line)) {
            m_lastFrame = now();
            m_holders[{static_cast<int>(frame->output), static_cast<int>(frame->index)}] = screensOn(static_cast<int>(frame->output));
            emit this->frame(static_cast<int>(frame->output), static_cast<int>(frame->index));
        } else if (const auto error = wallpaper::protocol::parseError(line)) {
            if (error->kind != "render") m_stopped = true;
            emit failed(QString::fromStdString(error->kind), QString::fromStdString(error->text));
        } else {
            for (int fd : message->fds) close(fd);
        }
    }
}

void HelperConnection::checkStall() {
    if (!m_process || !m_ready || m_paused || m_images.empty()) return;
    if (now() - m_lastFrame > m_options.stallMs) m_process->kill();
}

void HelperConnection::closeImages() {
    for (auto& [output, images] : m_images)
        for (const wallpaper::ExportedImage& image : images)
            if (image.fd >= 0) close(image.fd);
    m_images.clear();
}

}
