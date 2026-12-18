import QtQuick
import QtQuick.Layouts

// A titled group inside a panel or dialog.
ColumnLayout {
    id: root
    property string title
    default property alias content: inner.data
    spacing: Theme.s2
    Layout.fillWidth: true
    Text { visible: root.title !== ""; text: root.title.toUpperCase(); color: Theme.textMuted; font.pixelSize: 11; font.weight: Font.DemiBold; font.letterSpacing: 0.6; Layout.fillWidth: true }
    ColumnLayout { id: inner; spacing: Theme.s2; Layout.fillWidth: true }
}
