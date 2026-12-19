import QtQuick
import QtQuick.Controls
import Folio.Ui

AbstractButton {
    id: root
    property string iconName
    property string title
    property string tip
    property bool current: false
    property bool dirty: false
    property bool locked: false
    property bool signedDoc: false
    property bool closable: true
    property int maxWidth: 220
    signal closeRequested()
    hoverEnabled: true
    anchors.bottom: parent ? parent.bottom : undefined
    height: Theme.tabBarHeight - 6
    width: Math.min(maxWidth, row.implicitWidth + 24)
    Accessible.name: title
    ToolTip.visible: hovered && tip !== ""
    ToolTip.text: tip
    ToolTip.delay: 700
    background: Rectangle {
        radius: Theme.radius
        color: root.current ? Theme.surface : root.hovered ? Theme.hover : "transparent"
        border.width: root.current ? 1 : 0
        border.color: Theme.border
        // flatten the bottom so the tab joins the mode bar below
        Rectangle { visible: root.current; anchors.bottom: parent.bottom; width: parent.width - 2; x: 1; height: parent.radius + 1; color: Theme.surface }
        Rectangle { visible: root.current; anchors.bottom: parent.bottom; anchors.bottomMargin: -1; width: parent.width - 2; x: 1; height: 1; color: Theme.surface }
    }
    contentItem: Row {
        id: row
        spacing: 7
        leftPadding: 12; rightPadding: root.closable ? 4 : 12
        Icon { anchors.verticalCenter: parent.verticalCenter; name: root.iconName; size: 16; color: root.current ? Theme.accent : Theme.textMuted }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, root.maxWidth - 24 - 16 - 7 - (root.closable ? 28 : 0))
            text: root.title; elide: Text.ElideMiddle
            color: root.current ? Theme.text : Theme.textMuted
            font.pixelSize: Theme.fontSize; font.weight: root.current ? Font.DemiBold : Font.Normal
        }
        Icon { visible: root.locked; objectName: "tab-lock"; anchors.verticalCenter: parent.verticalCenter; name: "lock"; size: 13; color: Theme.textMuted }
        Icon { visible: root.signedDoc; objectName: "tab-signed"; anchors.verticalCenter: parent.verticalCenter; name: "signature"; size: 13; color: Theme.textMuted }
        Rectangle { visible: root.dirty; anchors.verticalCenter: parent.verticalCenter; width: 7; height: 7; radius: 3.5; color: Theme.accent }
        FButton {
            visible: root.closable
            anchors.verticalCenter: parent.verticalCenter
            iconName: "x"; iconSize: 13; tip: qsTr("Close (Ctrl+W)"); text: qsTr("Close tab"); showText: false
            implicitWidth: 22; implicitHeight: 22
            onClicked: root.closeRequested()
        }
    }
}
