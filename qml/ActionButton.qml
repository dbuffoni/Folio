import QtQuick
import Folio.Ui

FButton {
    id: root
    property int priority: 5
    property bool wanted: true
    // widths for the bar's layout pass
    readonly property real compactWidth: Theme.controlHeight + (hasMenu ? 16 : 0)
    readonly property real fullWidth: (iconName !== "" ? Theme.icon + 7 : 0) + labelMetrics.width + (hasMenu ? 21 : 0) + 24
    TextMetrics { id: labelMetrics; text: root.text; font.pixelSize: Theme.fontSize; font.weight: Font.Medium }
    iconSize: 18
    focusPolicy: Qt.TabFocus
}
