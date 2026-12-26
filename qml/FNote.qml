import QtQuick
import QtQuick.Layouts
import Folio.Ui

// A note that needs attention: neutral text led by an icon (never orange or yellow); `problem` turns it red (a real error).
RowLayout {
    id: root
    property string text
    property string iconName: "triangle-alert"
    property bool problem: false
    property int pixelSize: Theme.fontSize
    property color textColor: problem ? Theme.danger : Theme.text
    spacing: Theme.s2
    Icon { Layout.alignment: Qt.AlignTop; Layout.topMargin: 1; size: Math.round(root.pixelSize * 1.2); name: root.iconName; color: root.textColor }
    Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: root.textColor; font.pixelSize: root.pixelSize; text: root.text }
}
