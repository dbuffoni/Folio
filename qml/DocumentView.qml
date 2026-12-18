import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// One open document: sidebar | canvas | inspector.
Item {
    id: root
    required property var page
    readonly property var canvasInfo: page ? page.modeCanvas : null
    readonly property bool hasModeCanvas: canvasInfo && canvasInfo.url !== undefined
    readonly property bool narrow: width < 1000
    property bool overlayOpen: false
    onNarrowChanged: overlayOpen = false

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            id: sidebar
            page: root.page
            Layout.fillHeight: true
            visible: root.page.sidebarTabs.length > 0
            panelOpen: root.page.sidebarVisible && !root.narrow
            narrow: root.narrow
            overlayOpen: root.overlayOpen
            onOverlayToggled: root.overlayOpen = !root.overlayOpen
        }

        Item {
            id: canvasArea
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Item {
                id: holder
                anchors.fill: parent
                visible: !root.hasModeCanvas
                Component.onCompleted: root.page.view.parent = holder
                Binding { target: root.page.view; property: "width"; value: holder.width }
                Binding { target: root.page.view; property: "height"; value: holder.height }
                Binding { target: root.page.view; property: "visible"; value: !root.hasModeCanvas }
                Binding { target: root.page.view; property: "canvasColor"; value: Theme.canvas }
                CanvasScroll { view: root.page.view; anchors.fill: parent; z: 5 }
                Repeater {
                    model: root.page.canvasItems
                    delegate: Loader {
                        required property var modelData
                        anchors.fill: parent
                        z: 10
                        source: modelData.url
                        visible: modelData.modes.length === 0 || modelData.modes.indexOf(shell.mode) >= 0
                        onLoaded: { if ("view" in item) item.view = root.page.view; if ("page" in item) item.page = root.page; if ("controller" in item) item.controller = modelData.controller }
                    }
                }
            }
            Loader {
                id: modeCanvas
                anchors.fill: parent
                active: root.hasModeCanvas
                source: root.hasModeCanvas ? root.canvasInfo.url : ""
                onLoaded: { if ("page" in item) item.page = root.page; if ("controller" in item) item.controller = root.canvasInfo.controller }
            }
            // narrow windows: the sidebar panel floats over the canvas instead of squeezing it
            Rectangle {
                visible: root.narrow && root.overlayOpen && root.page.sidebarTabs.length > 0
                anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
                width: Math.min(280, parent.width * 0.6)
                color: Theme.surface
                border.color: Theme.border
                SidebarPanel { anchors.fill: parent; page: root.page }
            }
        }

        Rectangle { visible: inspector.visible; width: 1; Layout.fillHeight: true; color: Theme.border }
        Inspector {
            id: inspector
            page: root.page
            Layout.fillHeight: true
            visible: root.page.inspector && root.page.inspector.url !== undefined
            Layout.preferredWidth: root.width < 1000 ? 260 : 300
        }
    }
}
