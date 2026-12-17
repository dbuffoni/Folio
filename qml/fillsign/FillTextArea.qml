import QtQuick
import QtQuick.Controls
import Folio.Ui

// Multi-line text input in the Folio look (the shared controls only have single-line fields).
TextArea {
    id: root
    property bool invalid: false
    color: enabled ? Theme.text : Theme.textDisabled
    placeholderTextColor: Theme.textMuted
    selectionColor: Theme.accentSoft
    selectedTextColor: Theme.text
    font.pixelSize: Theme.fontSize
    selectByMouse: true
    wrapMode: TextEdit.Wrap
    leftPadding: 10; rightPadding: 10; topPadding: 7; bottomPadding: 7
    background: Rectangle {
        radius: Theme.radiusSmall
        color: root.activeFocus ? Theme.surface : Theme.surfaceAlt
        border.width: 1
        border.color: root.invalid ? Theme.danger : root.activeFocus ? Theme.accent : Theme.border
    }
}
