import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Bookmark (outline) editor: indented list, add / rename / delete / indent / move, drag to reorder.
Item {
    id: root
    objectName: "edit-bookmark-panel"
    property var controller
    property var page
    readonly property int rows: controller ? controller.count : 0

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.s3; anchors.rightMargin: Theme.s3; anchors.bottomMargin: Theme.s2
        spacing: Theme.s2

        RowLayout {
            Layout.fillWidth: true
            spacing: 2
            FButton { objectName: "bm-add"; Layout.fillWidth: true; Layout.minimumWidth: 24; Layout.maximumWidth: 40; iconName: "bookmark-plus"; text: qsTr("Add bookmark at the current page"); showText: false; tip: text + " (Ctrl+Shift+B)"; onClicked: root.controller.addAtCurrentPage() }
            FButton { objectName: "bm-rename"; Layout.fillWidth: true; Layout.minimumWidth: 24; Layout.maximumWidth: 40; iconName: "pencil"; text: qsTr("Rename bookmark"); showText: false; tip: text + " (F2)"; enabled: list.currentIndex >= 0; onClicked: root.controller.renameCurrent() }
            FButton { objectName: "bm-delete"; Layout.fillWidth: true; Layout.minimumWidth: 24; Layout.maximumWidth: 40; iconName: "trash-2"; text: qsTr("Delete bookmark"); showText: false; tip: text + " (Del)"; enabled: list.currentIndex >= 0; onClicked: root.controller.deleteCurrent() }
            Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: Theme.controlHeight - 12; color: Theme.border }
            FButton { objectName: "bm-indent"; Layout.fillWidth: true; Layout.minimumWidth: 24; Layout.maximumWidth: 40; iconName: "arrow-right"; text: qsTr("Indent"); showText: false; tip: text + " (Alt+Right)"; enabled: list.currentIndex >= 0; onClicked: root.controller.indent(true) }
            FButton { objectName: "bm-outdent"; Layout.fillWidth: true; Layout.minimumWidth: 24; Layout.maximumWidth: 40; iconName: "arrow-left"; text: qsTr("Outdent"); showText: false; tip: text + " (Alt+Left)"; enabled: list.currentIndex >= 0; onClicked: root.controller.indent(false) }
            FButton { objectName: "bm-up"; Layout.fillWidth: true; Layout.minimumWidth: 24; Layout.maximumWidth: 40; iconName: "arrow-up"; text: qsTr("Move up"); showText: false; tip: text + " (Alt+Up)"; enabled: list.currentIndex >= 0; onClicked: root.controller.moveCurrent(-1) }
            FButton { objectName: "bm-down"; Layout.fillWidth: true; Layout.minimumWidth: 24; Layout.maximumWidth: 40; iconName: "arrow-down"; text: qsTr("Move down"); showText: false; tip: text + " (Alt+Down)"; enabled: list.currentIndex >= 0; onClicked: root.controller.moveCurrent(1) }
        }

        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            ListView {
                id: list
                objectName: "bm-list"
                anchors.fill: parent
                clip: true
                model: root.controller
                currentIndex: root.controller ? root.controller.currentRow : -1
                boundsBehavior: Flickable.StopAtBounds
                activeFocusOnTab: true
                keyNavigationEnabled: false
                Accessible.name: qsTr("Bookmarks")
                Accessible.role: Accessible.Tree
                ScrollBar.vertical: FScrollBar { }
                property int dropRow: -1
                property int dropZone: 1

                function zoneAt(y, h) { return y < h * 0.28 ? 0 : y > h * 0.72 ? 2 : 1 }

                Keys.onPressed: (e) => {
                    var alt = e.modifiers & Qt.AltModifier
                    if (alt && e.key === Qt.Key_Right) { root.controller.indent(true); e.accepted = true }
                    else if (alt && e.key === Qt.Key_Left) { root.controller.indent(false); e.accepted = true }
                    else if (alt && e.key === Qt.Key_Up) { root.controller.moveCurrent(-1); e.accepted = true }
                    else if (alt && e.key === Qt.Key_Down) { root.controller.moveCurrent(1); e.accepted = true }
                    else if (e.key === Qt.Key_Up) { root.controller.select(Math.max(0, currentIndex - 1)); e.accepted = true }
                    else if (e.key === Qt.Key_Down) { root.controller.select(Math.min(count - 1, currentIndex + 1)); e.accepted = true }
                    else if (e.key === Qt.Key_Home) { root.controller.select(0); e.accepted = true }
                    else if (e.key === Qt.Key_End) { root.controller.select(count - 1); e.accepted = true }
                    else if (e.key === Qt.Key_F2) { root.controller.renameCurrent(); e.accepted = true }
                    else if (e.key === Qt.Key_Delete) { root.controller.deleteCurrent(); e.accepted = true }
                    else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { root.controller.activate(currentIndex); e.accepted = true }
                }
                onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)

                delegate: Rectangle {
                    id: row
                    required property int index
                    required property string title
                    required property int depth
                    required property int page
                    required property string tip
                    objectName: "bm-row-" + index
                    width: ListView.view.width
                    height: 34
                    radius: Theme.radiusSmall
                    readonly property bool current: ListView.isCurrentItem
                    color: current ? Theme.accentSoft : rowMouse.containsMouse ? Theme.hover : "transparent"
                    opacity: rowMouse.drag.active ? 0.5 : 1

                    Icon {
                        id: ic
                        x: Theme.s2 + row.depth * 16; anchors.verticalCenter: parent.verticalCenter
                        name: "bookmark"; size: 15; color: row.current ? Theme.accent : Theme.textMuted
                    }
                    Text {
                        anchors { left: ic.right; leftMargin: Theme.s2; right: pageLabel.left; rightMargin: Theme.s2; verticalCenter: parent.verticalCenter }
                        text: row.title; elide: Text.ElideRight
                        color: Theme.text; font.pixelSize: Theme.fontSize
                        font.weight: row.current ? Font.Medium : Font.Normal
                    }
                    Text {
                        id: pageLabel
                        anchors { right: parent.right; rightMargin: Theme.s2; verticalCenter: parent.verticalCenter }
                        text: row.page >= 0 ? String(row.page + 1) : ""
                        color: Theme.textMuted; font.pixelSize: Theme.fontSmall
                    }
                    // drop indicator while dragging another row over this one
                    Rectangle {
                        visible: list.dropRow === row.index
                        anchors.fill: parent; radius: Theme.radiusSmall; color: "transparent"
                        border.width: list.dropZone === 1 ? 2 : 0; border.color: Theme.accent
                        Rectangle {
                            visible: list.dropZone !== 1
                            x: 0; width: parent.width; height: 2; color: Theme.accent
                            y: list.dropZone === 0 ? 0 : parent.height - 2
                        }
                    }
                    ToolTip.visible: rowMouse.containsMouse && !rowMouse.pressed && tip !== ""
                    ToolTip.delay: 700
                    ToolTip.text: tip

                    MouseArea {
                        id: rowMouse
                        objectName: "bm-mouse-" + row.index
                        anchors.fill: parent
                        hoverEnabled: true
                        property bool dragging: false
                        property point pressPos
                        drag.target: null
                        onPressed: (m) => { pressPos = Qt.point(m.x, m.y); dragging = false; root.controller.select(row.index); list.forceActiveFocus() }
                        onPositionChanged: (m) => {
                            if (!pressed) return
                            if (!dragging && Math.abs(m.y - pressPos.y) > 8) dragging = true
                            if (!dragging) return
                            var p = mapToItem(list.contentItem, m.x, m.y)
                            var i = list.indexAt(p.x, p.y)
                            if (i >= 0 && i !== row.index) {
                                var it = list.itemAtIndex(i)
                                list.dropRow = i
                                list.dropZone = list.zoneAt(p.y - it.y, it.height)
                            } else list.dropRow = -1
                        }
                        onReleased: {
                            if (dragging && list.dropRow >= 0) root.controller.dropMove(row.index, list.dropRow, list.dropZone)
                            dragging = false; list.dropRow = -1
                        }
                        onCanceled: { dragging = false; list.dropRow = -1 }
                        onClicked: root.controller.activate(row.index)
                        onDoubleClicked: root.controller.renameCurrent()
                    }
                }
            }
            FEmpty {
                visible: root.rows === 0
                anchors.centerIn: parent
                width: parent.width - 2 * Theme.s4
                icon: "bookmark"
                text: qsTr("No bookmarks yet")
                hint: qsTr("Go to a page and add a bookmark to build the document outline.")
            }
        }
        FButton {
            visible: root.rows === 0
            Layout.alignment: Qt.AlignHCenter
            iconName: "bookmark-plus"; text: qsTr("Add bookmark"); outlined: true
            onClicked: root.controller.addAtCurrentPage()
        }
    }
}
