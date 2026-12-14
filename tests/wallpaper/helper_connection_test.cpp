#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <functional>

#include "../check.hpp"
#include "helper_connection.hpp"

namespace {

bool spin(const std::function<bool()>& done, int ms) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return done();
}

QString logOf(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

ps2clock::HelperConnection::Options options(const char* fake) {
    ps2clock::HelperConnection::Options o;
    o.helper = QString::fromUtf8(fake);
    o.backoffUnitMs = 50;
    o.stallMs = 200;
    return o;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 2) return 2;
    QTemporaryDir dir;
    const QString log = dir.filePath("helper.log");
    qputenv("FAKE_HELPER_LOG", log.toUtf8());

    {
        qputenv("FAKE_HELPER_MODE", "normal");
        ps2clock::HelperConnection connection("bios.bin", options(argv[1]));
        int frames = 0, buffered = -1;
        QObject::connect(&connection, &ps2clock::HelperConnection::buffers, [&](int output) { buffered = output; });
        QObject::connect(&connection, &ps2clock::HelperConnection::frame, [&](int, int index) {
            ++frames;
            connection.release(0, index);
        });
        connection.need("A", {1920, 1080}, wallpaper::Fit::Fill);
        CHECK(spin([&] { return frames > 10; }, 3000));
        CHECK(buffered == 0 && connection.images(0).size() == 3);
        CHECK(logOf(log).contains("need A 1920 1080 fill"));
        connection.setVisible("A", false);
        CHECK(spin([&] { return logOf(log).contains("pause"); }, 1000));
        connection.setVisible("A", true);
        CHECK(spin([&] { return logOf(log).contains("resume"); }, 1000));
        CHECK(connection.restarts() == 0);
    }
    {
        const QString paceLog = dir.filePath("pace.log");
        qputenv("FAKE_HELPER_LOG", paceLog.toUtf8());
        qputenv("FAKE_HELPER_MODE", "normal");
        ps2clock::HelperConnection connection("bios.bin", options(argv[1]));
        QObject::connect(&connection, &ps2clock::HelperConnection::frame, [&](int output, int index) { connection.release(output, index); });
        connection.need("A", {1920, 1080}, wallpaper::Fit::Fill);
        CHECK(spin([&] { return logOf(paceLog).contains("pace 59940 4"); }, 3000));
        connection.need("B", {1280, 720}, wallpaper::Fit::Fill);
        connection.setPace("A", 29970, 1);
        connection.setPace("B", 14985, 4);
        CHECK(spin([&] { return logOf(paceLog).endsWith("pace 29970 4\n"); }, 1000));
        connection.setVisible("A", false);
        CHECK(spin([&] { return logOf(paceLog).endsWith("pace 14985 4\n"); }, 1000));
        connection.setPace("B", 14985, 1);
        CHECK(spin([&] { return logOf(paceLog).endsWith("pace 14985 1\n"); }, 1000));
        const QString before = logOf(paceLog);
        connection.release(0, 2);
        connection.release(7, 0);
        spin([] { return false; }, 100);
        CHECK(!logOf(paceLog).mid(before.size()).contains("release 7 0"));
        connection.setLocked(true);
        CHECK(spin([&] { return logOf(paceLog).endsWith("pause\n"); }, 1000));
        connection.setLocked(false);
        CHECK(spin([&] { return logOf(paceLog).endsWith("resume\n"); }, 1000));
        qputenv("FAKE_HELPER_LOG", log.toUtf8());
    }
    {
        qputenv("FAKE_HELPER_MODE", "hang");
        ps2clock::HelperConnection connection("bios.bin", options(argv[1]));
        connection.need("A", {640, 480}, wallpaper::Fit::Fill);
        CHECK(spin([&] { return connection.restarts() >= 1; }, 3000));
    }
    {
        qputenv("FAKE_HELPER_MODE", "crash");
        ps2clock::HelperConnection connection("bios.bin", options(argv[1]));
        QString kind;
        QObject::connect(&connection, &ps2clock::HelperConnection::failed, [&](const QString& k, const QString&) { kind = k; });
        connection.need("A", {640, 480}, wallpaper::Fit::Fill);
        CHECK(spin([&] { return kind == "crash"; }, 10000));
        const int restarts = connection.restarts();
        spin([] { return false; }, 1000);
        CHECK(connection.restarts() == restarts);
    }
    {
        qputenv("FAKE_HELPER_MODE", "bios");
        ps2clock::HelperConnection connection("bios.bin", options(argv[1]));
        QString kind, text;
        QObject::connect(&connection, &ps2clock::HelperConnection::failed, [&](const QString& k, const QString& t) { kind = k, text = t; });
        connection.need("A", {640, 480}, wallpaper::Fit::Fill);
        CHECK(spin([&] { return kind == "bios"; }, 3000));
        CHECK(text == "x");
        spin([] { return false; }, 500);
        CHECK(connection.restarts() == 0);
    }
    std::printf("HelperConnectionTest passed\n");
    return 0;
}
