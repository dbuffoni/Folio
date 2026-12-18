import QtQuick
import QtQuick.Layouts

// Empty-state message for lists and panels.
ColumnLayout {
    property string icon: "info"
    property string text
    property string hint
    spacing: Theme.s2
    Icon { Layout.alignment: Qt.AlignHCenter; name: parent.icon; size: 28; color: Theme.textDisabled; strokeWidth: 1.5 }
    Text { Layout.alignment: Qt.AlignHCenter; Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: parent.text; color: Theme.textMuted; font.pixelSize: Theme.fontSize }
    Text { Layout.alignment: Qt.AlignHCenter; Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; visible: parent.hint !== ""; text: parent.hint; color: Theme.textDisabled; font.pixelSize: Theme.fontSmall }
}
