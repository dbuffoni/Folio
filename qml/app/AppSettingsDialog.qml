import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Edit > Settings (Ctrl+,). Every control writes through `controller` (SettingsController) at once; there is no OK/Cancel.
FDialog {
    id: root
    objectName: "settings-dialog"
    title: qsTr("Settings")
    acceptText: qsTr("Close")
    showReject: false
    dialogWidth: 500

    readonly property var themes: [{ t: qsTr("System"), v: "system" }, { t: qsTr("Light"), v: "light" }, { t: qsTr("Dark"), v: "dark" }]
    readonly property var zooms: [{ t: qsTr("Fit width"), v: "width" }, { t: qsTr("Fit page"), v: "page" }, { t: qsTr("Actual size"), v: "actual" },
        { t: "50%", v: "50" }, { t: "75%", v: "75" }, { t: "100%", v: "100" }, { t: "125%", v: "125" }, { t: "150%", v: "150" }, { t: "200%", v: "200" }]
    readonly property var unitList: [{ t: qsTr("Millimetres"), v: "mm" }, { t: qsTr("Inches"), v: "in" }, { t: qsTr("Points"), v: "pt" }]
    readonly property var readings: [{ t: qsTr("Normal"), v: 0 }, { t: qsTr("Dark pages"), v: 1 }, { t: qsTr("Sepia"), v: 2 }, { t: qsTr("High contrast"), v: 3 }]
    function indexOf(list, v) { for (var i = 0; i < list.length; ++i) if (String(list[i].v) === String(v)) return i; return 0 }
    function texts(list) { return list.map(function (x) { return x.t }) }

    footerExtra: FButton {
        objectName: "settings-reset"
        text: qsTr("Reset to defaults"); iconName: "rotate-ccw"; outlined: true
        onClicked: root.controller.resetToDefaults()
    }

    FSection {
        title: qsTr("Appearance")
        FField {
            label: qsTr("Theme")
            FComboBox { objectName: "set-theme"; Layout.fillWidth: true; model: root.texts(root.themes)
                currentIndex: root.indexOf(root.themes, root.controller.theme)
                onActivated: (i) => root.controller.theme = root.themes[i].v
                Accessible.description: qsTr("Applies immediately.") }
        }
        FField {
            label: qsTr("Reading mode")
            FComboBox { objectName: "set-reading"; Layout.fillWidth: true; model: root.texts(root.readings)
                currentIndex: root.indexOf(root.readings, root.controller.reading)
                onActivated: (i) => root.controller.reading = root.readings[i].v }
        }
    }
    FSection {
        title: qsTr("Documents")
        RowLayout {
            Layout.fillWidth: true; spacing: Theme.s3
            FField {
                label: qsTr("Default zoom")
                FComboBox { objectName: "set-zoom"; Layout.fillWidth: true; model: root.texts(root.zooms)
                    currentIndex: root.indexOf(root.zooms, root.controller.zoom)
                    onActivated: (i) => root.controller.zoom = root.zooms[i].v }
            }
            FField {
                label: qsTr("Units")
                FComboBox { objectName: "set-units"; Layout.fillWidth: true; model: root.texts(root.unitList)
                    currentIndex: root.indexOf(root.unitList, root.controller.units)
                    onActivated: (i) => root.controller.units = root.unitList[i].v }
            }
        }
        Text { text: qsTr("The default zoom is used for files that have no remembered zoom."); color: Theme.textMuted; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap; Layout.fillWidth: true }
        FField {
            label: qsTr("Author name")
            FTextField { objectName: "set-author"; Layout.fillWidth: true; text: root.controller.author
                onEditingFinished: root.controller.author = text
                Accessible.description: qsTr("Used for comments and annotations you add.") }
        }
    }
    FSection {
        title: qsTr("Recovery")
        RowLayout {
            Layout.fillWidth: true; spacing: Theme.s3
            FSpinBox { objectName: "set-recovery"; from: 5; to: 600; stepSize: 5; value: root.controller.recovery
                textFromValue: function (v) { return qsTr("%1 s").arg(v) }
                valueFromText: function (t) { return parseInt(t) || 30 }
                onValueModified: root.controller.recovery = value
                Accessible.name: qsTr("Recovery interval") }
            Text { text: qsTr("How often unsaved changes are written to the recovery folder."); color: Theme.textMuted; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap; Layout.fillWidth: true }
        }
        Text { text: qsTr("Folio keeps everything on this device. Unsaved changes are written to a recovery folder and offered the next time Folio starts."); color: Theme.textMuted; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap; Layout.fillWidth: true }
    }
}
