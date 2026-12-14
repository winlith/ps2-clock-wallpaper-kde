import QtQuick
import QtQuick.Window
import org.kde.plasma.plasmoid
import org.ps2clock.wallpaper

WallpaperItem {
    id: root

    CrystalClock {
        id: clock
        anchors.fill: parent
        bios: root.configuration.Bios
        fill: root.configuration.Fill
        frameRate: root.configuration.FrameRate
        antialiasing: root.configuration.Antialiasing
        resolution: root.configuration.Resolution
        screenName: root.Screen.name
        covered: coverage.active
    }

    Covered {
        id: coverage
        screenGeometry: Qt.rect(root.Screen.virtualX, root.Screen.virtualY, root.Screen.width, root.Screen.height)
    }

    Text {
        anchors.centerIn: parent
        width: Math.min(parent.width * 0.6, 900)
        visible: clock.status === "fallback" && clock.message.length > 0
        text: clock.message
        color: "#c8c6e6"
        font.pixelSize: 18
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
    }
}
