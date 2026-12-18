import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Find bar (FR-VIEW-04), floated over the top right of the page canvas. All state lives in the FindController.
Item {
    id: root
    property var view
    property var page
    property var controller
    readonly property bool shown: controller ? controller.barVisible : false
    // on narrow windows the sidebar panel floats over the left of the canvas (DocumentView): keep the bar clear of it
    readonly property real leftClear: (page && page.sidebarVisible && Window.width < 1000) ? Math.min(280, width * 0.6) : 0

    Rectangle {
        id: bar
        objectName: "find-bar"
        visible: root.shown
        anchors.top: parent.top; anchors.topMargin: Theme.s2
        anchors.right: parent.right; anchors.rightMargin: Theme.s5
        width: Math.min(row.implicitWidth + 2 * Theme.s2, root.width - root.leftClear - 2 * Theme.s3)
        height: 44
        radius: Theme.radius
        color: Theme.surface
        border.width: 1; border.color: Theme.border
        // soft shadow
        Rectangle { z: -1; anchors.fill: parent; anchors.topMargin: 2; anchors.leftMargin: -1; anchors.rightMargin: -1; anchors.bottomMargin: -3; radius: parent.radius + 1; color: Theme.shadow }

        RowLayout {
            id: row
            anchors.fill: parent; anchors.leftMargin: Theme.s2; anchors.rightMargin: Theme.s2
            spacing: 2
            FTextField {
                id: input
                objectName: "find-input"
                Layout.preferredWidth: 200; Layout.minimumWidth: 90; Layout.fillWidth: true
                implicitHeight: 30
                placeholderText: qsTr("Find in document")
                Accessible.name: qsTr("Find in document")
                text: root.controller ? root.controller.query : ""
                onTextEdited: root.controller.typed(text)
                onAccepted: root.controller.submit(false)
                Keys.onPressed: (e) => {
                    if (e.key === Qt.Key_Escape) { root.controller.closeBar(); e.accepted = true }
                    else if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.ShiftModifier)) { root.controller.submit(true); e.accepted = true }
                    else if (e.key === Qt.Key_Down) { root.controller.next(); e.accepted = true }
                    else if (e.key === Qt.Key_Up) { root.controller.previous(); e.accepted = true }
                }
            }
            Text {
                objectName: "find-status"
                Layout.preferredWidth: Math.max(72, implicitWidth)
                Layout.leftMargin: Theme.s1; Layout.rightMargin: Theme.s1
                horizontalAlignment: Text.AlignHCenter
                text: root.controller ? root.controller.status : ""
                color: root.controller && root.controller.hitCount === 0 && !root.controller.searching && root.controller.query !== "" ? Theme.danger : Theme.textMuted
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideRight
            }
            FButton { objectName: "find-case"; iconName: "case-sensitive"; text: qsTr("Match case"); showText: false; tip: qsTr("Match case")
                checkable: true; checked: root.controller ? root.controller.caseSensitive : false
                onClicked: root.controller.caseSensitive = checked }
            FButton { objectName: "find-word"; iconName: "whole-word"; text: qsTr("Whole words"); showText: false; tip: qsTr("Whole words")
                checkable: true; checked: root.controller ? root.controller.wholeWord : false
                onClicked: root.controller.wholeWord = checked }
            Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 20; color: Theme.border }
            FButton { objectName: "find-prev"; iconName: "chevron-up"; text: qsTr("Previous match"); showText: false; tip: qsTr("Previous match (Shift+F3)"); onClicked: root.controller.previous() }
            FButton { objectName: "find-next"; iconName: "chevron-down"; text: qsTr("Next match"); showText: false; tip: qsTr("Next match (F3)"); onClicked: root.controller.next() }
            FButton { objectName: "find-close"; iconName: "x"; text: qsTr("Close"); showText: false; tip: qsTr("Close (Esc)"); onClicked: root.controller.closeBar() }
        }
    }

    Connections {
        target: root.controller ? root.controller : null
        ignoreUnknownSignals: true
        function onFocusRequested() { input.forceActiveFocus(); input.selectAll() }
    }
    // Esc closes the bar from anywhere in the window while it is open (the input handles it itself too)
    Shortcut {
        sequence: "Escape"
        enabled: root.shown && root.visible
        onActivated: root.controller.closeBar()
    }
}
