import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Left side: a slim rail of icon buttons (one per tab) and, when open, the panel of the chosen tab.
Rectangle {
    id: root
    required property var page
    property bool panelOpen: true
    color: Theme.surface
    implicitWidth: rail.width + (panelOpen ? panel.width + 1 : 0) + 1
    Behavior on implicitWidth { enabled: false }

    Rectangle { id: rail; width: 48; height: parent.height; color: "transparent"
        Column {
            anchors.horizontalCenter: parent.horizontalCenter; anchors.top: parent.top; anchors.topMargin: Theme.s3
            spacing: 4
            Repeater {
                model: root.page.sidebarTabs
                delegate: FButton {
                    required property var modelData
                    objectName: "sidebar-tab-" + modelData.id
                    iconName: modelData.icon; text: modelData.title; showText: false; tip: modelData.title
                    implicitWidth: 36; implicitHeight: 36
                    checkable: true
                    checked: root.page.sidebarTab === modelData.id && root.page.sidebarVisible
                    onClicked: {
                        if (root.page.sidebarTab === modelData.id && root.page.sidebarVisible) root.page.sidebarVisible = false
                        else { root.page.showSidebarTab(modelData.id) }
                    }
                }
            }
        }
    }
    Rectangle { x: rail.width; width: 1; height: parent.height; color: Theme.border }
    SidebarPanel { id: panel; visible: root.panelOpen; x: rail.width + 1; width: 250; height: parent.height; page: root.page }
    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
}
