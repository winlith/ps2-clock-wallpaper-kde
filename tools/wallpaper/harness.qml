import QtQuick
import QtQuick.Window
import org.ps2clock.wallpaper

Window {
    id: root
    width: 1280
    height: 720
    visible: true
    title: clock.status === "running" ? "Crystal Clock (" + (clock.fill ? "Fill" : "Fit") + ", click to switch)" : "Crystal Clock: " + clock.message
    color: "black"

    CrystalClock {
        id: clock
        anchors.fill: parent
        bios: Qt.application.arguments[Qt.application.arguments.length - 1]
        screenName: "harness"
    }

    MouseArea {
        anchors.fill: parent
        onClicked: clock.fill = !clock.fill
    }
}
