import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Bookmarks (FR-VIEW-02, FR-VIEW-05): an expandable list; a click jumps to the page or asks before opening a link.
Item {
    id: root
    property var controller
    property var page
    readonly property bool empty: controller ? controller.empty : false

    FEmpty {
        visible: root.empty
        anchors.centerIn: parent
        width: parent.width - 2 * Theme.s4
        icon: "list-tree"
        text: qsTr("This document has no bookmarks.")
    }
    ListView {
        id: list
        objectName: "outline-list"
        anchors.fill: parent
        visible: !root.empty
        clip: true
        model: root.controller ? root.controller.model : null
        currentIndex: -1
        boundsBehavior: Flickable.StopAtBounds
        activeFocusOnTab: true
        ScrollBar.vertical: FScrollBar { }
        ScrollBar.horizontal: FScrollBar { }
        contentWidth: width
        Accessible.name: qsTr("Bookmarks")
        Keys.onPressed: (e) => {
            var c = root.controller
            if (!c || currentIndex < 0) return
            if (e.key === Qt.Key_Down) currentIndex = Math.min(count - 1, currentIndex + 1)
            else if (e.key === Qt.Key_Up) currentIndex = Math.max(0, currentIndex - 1)
            else if (e.key === Qt.Key_Right) { if (currentItem && currentItem.hasChildren && !currentItem.expanded) c.toggle(currentIndex); else currentIndex = Math.min(count - 1, currentIndex + 1) }
            else if (e.key === Qt.Key_Left) { if (currentItem && currentItem.hasChildren && currentItem.expanded) c.toggle(currentIndex) }
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space) c.activate(currentIndex)
            else return
            e.accepted = true
        }
        onActiveFocusChanged: if (activeFocus && currentIndex < 0 && count > 0) currentIndex = 0
        delegate: Item {
            id: row
            objectName: "outline-row-" + index
            required property int index
            required property string title
            required property int depth
            required property bool hasChildren
            required property bool expanded
            required property int page
            required property string uri
            required property string tip
            width: list.width; height: 32
            Rectangle {
                anchors.fill: parent; anchors.leftMargin: 4; anchors.rightMargin: 4; radius: Theme.radiusSmall
                color: ListView.isCurrentItem && list.activeFocus ? Theme.accentSoft : hover.hovered ? Theme.hover : "transparent"
            }
            MouseArea {
                anchors.fill: parent
                onClicked: { list.currentIndex = row.index; list.forceActiveFocus(); root.controller.activate(row.index) }
            }
            Item {
                id: chevron
                x: 8 + row.depth * 16; width: 22; height: parent.height
                visible: row.hasChildren
                Icon { anchors.centerIn: parent; name: row.expanded ? "chevron-down" : "chevron-right"; size: 14; color: Theme.textMuted }
                MouseArea { anchors.fill: parent; onClicked: root.controller.toggle(row.index) }
            }
            Text {
                x: chevron.x + 24; width: parent.width - x - 12; height: parent.height
                verticalAlignment: Text.AlignVCenter
                text: row.title; elide: Text.ElideRight
                color: Theme.text; font.pixelSize: Theme.fontSize
            }
            HoverHandler { id: hover }
            ToolTip.visible: hover.hovered && row.tip !== ""
            ToolTip.delay: 700
            ToolTip.text: row.tip
        }
    }
}
