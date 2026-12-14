import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Kirigami.FormLayout {
    id: root
    twinFormLayouts: parentLayout

    property string cfg_Bios
    property alias cfg_Fill: fillBox.checked
    property int cfg_FrameRate
    property int cfg_Resolution
    property alias cfg_Antialiasing: antialiasingBox.checked
    property alias formLayout: root

    RowLayout {
        Kirigami.FormData.label: "PS2 BIOS dump:"
        QQC2.TextField {
            id: biosField
            Layout.minimumWidth: Kirigami.Units.gridUnit * 20
            text: root.cfg_Bios
            placeholderText: "Choose the .bin file of your own PS2 BIOS"
            onEditingFinished: root.cfg_Bios = text
        }
        QQC2.Button {
            text: "Choose…"
            icon.name: "document-open"
            onClicked: biosDialog.open()
        }
    }

    QQC2.Label {
        Layout.maximumWidth: Kirigami.Units.gridUnit * 28
        wrapMode: Text.WordWrap
        font: Kirigami.Theme.smallFont
        text: "The clock is built from the dump at start and checked against the PS2's own data; nothing is copied anywhere but your cache."
    }

    QQC2.CheckBox {
        id: fillBox
        Kirigami.FormData.label: "Picture:"
        text: "Fill the screen (crop the 4:3 picture)"
    }

    QQC2.ComboBox {
        id: rateBox
        Kirigami.FormData.label: "Frame rate:"
        readonly property var rates: [60, 30, 20, 15]
        model: ["60 fps (the console's own)", "30 fps", "20 fps", "15 fps"]
        currentIndex: Math.max(0, rates.indexOf(root.cfg_FrameRate))
        onActivated: index => root.cfg_FrameRate = rates[index]
    }

    QQC2.ComboBox {
        Kirigami.FormData.label: "Render resolution:"
        readonly property var lines: [0, 2160, 1440, 1080, 720, 480]
        model: ["Native (the screen's own)", "2160p", "1440p", "1080p", "720p", "480p (near the console's 448 lines)"]
        currentIndex: Math.max(0, lines.indexOf(root.cfg_Resolution))
        onActivated: index => root.cfg_Resolution = lines[index]
    }

    QQC2.CheckBox {
        id: antialiasingBox
        Kirigami.FormData.label: "Edges:"
        text: "Antialiasing (4x MSAA)"
    }

    QQC2.Label {
        Layout.maximumWidth: Kirigami.Units.gridUnit * 28
        wrapMode: Text.WordWrap
        font: Kirigami.Theme.smallFont
        text: "Lower frame rates, a lower render resolution and no antialiasing use less of the GPU; a resolution above the screen's own renders at the screen's own; the clock's motion keeps its speed. It never draws faster than the screen refreshes, and pauses while the screen is locked or covered."
    }

    FileDialog {
        id: biosDialog
        title: "Choose your PS2 BIOS dump"
        nameFilters: ["PS2 BIOS (*.bin *.BIN *.rom *.ROM)", "All files (*)"]
        onAccepted: root.cfg_Bios = decodeURIComponent(selectedFile.toString().replace(/^file:\/\//, ""))
    }
}
