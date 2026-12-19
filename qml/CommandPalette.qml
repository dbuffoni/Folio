import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Ctrl+K: type to find any command. Lists every command registered with MainWindow::addCommand.
Popup {
    id: root
    objectName: "command-palette"
    parent: Overlay.overlay
    x: (parent.width - width) / 2; y: Math.max(40, parent.height * 0.14)
    width: Math.min(560, parent.width - 32)
    height: Math.min(440, parent.height - 80)
    modal: true; dim: true; padding: 0; focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: Theme.scrim }
    onOpened: { field.text = ""; field.forceActiveFocus(); list.currentIndex = 0 }
    background: Rectangle { radius: Theme.radius + 4; color: Theme.surface; border.width: 1; border.color: Theme.border }
    contentItem: ColumnLayout {
        spacing: 0
        TextField {
            id: field
            objectName: "palette-field"
            Layout.fillWidth: true; Layout.preferredHeight: 48
            placeholderText: qsTr("Type a command…")
            color: Theme.text; placeholderTextColor: Theme.textMuted; font.pixelSize: Theme.fontLarge
            leftPadding: 44
            background: Item {
                Icon { x: 16; anchors.verticalCenter: parent.verticalCenter; name: "search"; color: Theme.textMuted; size: 18 }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            }
            onTextChanged: { list.currentIndex = 0; if (typeof paletteModel !== "undefined") paletteModel.query = text }
            Keys.onDownPressed: list.currentIndex = Math.min(list.count - 1, list.currentIndex + 1)
            Keys.onUpPressed: list.currentIndex = Math.max(0, list.currentIndex - 1)
            Keys.onReturnPressed: list.runCurrent()
            Keys.onEnterPressed: list.runCurrent()
        }
        ListView {
            id: list
            objectName: "palette-list"
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            currentIndex: 0
            model: typeof paletteModel !== "undefined" ? paletteModel : shell.commands
            function runCurrent() { var it = list.itemAtIndex(list.currentIndex); if (it && it.visible && it.enabled) it.activate() }
            ScrollBar.vertical: FScrollBar { }
            Text {
                objectName: "palette-empty"
                anchors.centerIn: parent; visible: list.count === 0; width: parent.width - 48; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                text: qsTr("No command matches “%1”. Try a shorter word, or part of a menu name such as “rotate” or “sign”.").arg(field.text)
                color: Theme.textMuted; font.pixelSize: Theme.fontSize
            }
            delegate: Item {
                id: cmd
                readonly property bool match: model.text !== "" && (typeof paletteModel !== "undefined" || field.text === "" || model.text.toLowerCase().indexOf(field.text.toLowerCase()) >= 0)
                width: list.width
                height: match ? 38 : 0
                visible: match
                enabled: model.enabled
                function activate() { root.close(); if (typeof paletteModel !== "undefined") paletteModel.remember(model.action); model.action.trigger() }
                Rectangle { anchors.fill: parent; anchors.margins: 4; radius: Theme.radiusSmall; color: ListView.isCurrentItem ? Theme.accentSoft : (ma.containsMouse ? Theme.hover : "transparent") }
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 16; anchors.rightMargin: 16; spacing: 12
                    Icon { name: model.icon; size: 16; color: cmd.enabled ? Theme.textMuted : Theme.textDisabled }
                    Text { text: model.text; Layout.fillWidth: true; elide: Text.ElideRight; color: cmd.enabled ? Theme.text : Theme.textDisabled; font.pixelSize: Theme.fontSize }
                    Text { visible: field.text === "" && typeof paletteModel !== "undefined" && paletteModel.isRecent(model.action); text: qsTr("Recent")
                           color: Theme.accent; font.pixelSize: Theme.fontSmall; objectName: "palette-recent-tag" }
                    Text { text: model.shortcut; color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
                }
                MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: cmd.activate(); onEntered: list.currentIndex = index }
            }
        }
    }
}
