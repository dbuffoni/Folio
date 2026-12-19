import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Search results (FR-VIEW-04): every hit in page order with its snippet; a click jumps there.
Item {
    id: root
    property var controller
    property var page

    Text {
        id: status
        objectName: "search-status"
        x: Theme.s4; width: parent.width - 2 * Theme.s4; y: 0
        text: root.controller ? root.controller.status : ""
        color: Theme.textMuted; font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
        height: implicitHeight + Theme.s2
    }
    ListView {
        id: list
        objectName: "search-list"
        anchors { left: parent.left; right: parent.right; top: status.bottom; bottom: parent.bottom }
        clip: true
        model: root.controller ? root.controller.model : null
        currentIndex: root.controller ? root.controller.current : -1
        boundsBehavior: Flickable.StopAtBounds
        activeFocusOnTab: true
        highlightMoveDuration: 0
        ScrollBar.vertical: FScrollBar { }
        Accessible.name: qsTr("Search results")
        Keys.onPressed: (e) => {
            if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space) { root.controller.activate(currentIndex); e.accepted = true }
            else if (e.key === Qt.Key_Down && currentIndex < count - 1) { root.controller.activate(currentIndex + 1); e.accepted = true }
            else if (e.key === Qt.Key_Up && currentIndex > 0) { root.controller.activate(currentIndex - 1); e.accepted = true }
        }
        onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
        delegate: Item {
            id: row
            objectName: "search-row-" + index
            required property int index
            required property int page
            required property string before
            required property string match
            required property string after
            required property string tip
            width: list.width; height: 50
            readonly property bool selected: index === list.currentIndex
            Rectangle {
                anchors.fill: parent; anchors.leftMargin: 4; anchors.rightMargin: 4; anchors.topMargin: 1; anchors.bottomMargin: 1
                radius: Theme.radiusSmall
                color: row.selected ? Theme.accentSoft : hover.hovered ? Theme.hover : "transparent"
            }
            Column {
                x: Theme.s3; width: parent.width - 2 * Theme.s3; anchors.verticalCenter: parent.verticalCenter
                spacing: 1
                Text { text: qsTr("Page %1").arg(row.page); color: row.selected ? Theme.accent : Theme.textMuted; font.pixelSize: 11; font.weight: Font.DemiBold }
                Text {
                    width: parent.width
                    textFormat: Text.StyledText
                    maximumLineCount: 1; elide: Text.ElideRight
                    color: Theme.text; font.pixelSize: Theme.fontSmall
                    text: row.before.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/ /g, "&nbsp;")
                        + "<b>" + row.match.replace(/&/g, "&amp;").replace(/</g, "&lt;") + "</b>"
                        + row.after.replace(/&/g, "&amp;").replace(/</g, "&lt;")
                }
            }
            HoverHandler { id: hover }
            MouseArea { anchors.fill: parent; onClicked: { list.forceActiveFocus(); root.controller.activate(row.index) } }
        }
    }
}
