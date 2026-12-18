import QtQuick
import Folio.Ui

// Hosts the QML component of the current sidebar tab.
Item {
    id: root
    required property var page
    readonly property var tabInfo: {
        var tabs = page.sidebarTabs
        for (var i = 0; i < tabs.length; ++i) if (tabs[i].id === page.sidebarTab) return tabs[i]
        return null
    }
    Text {
        id: head
        x: Theme.s4; y: Theme.s3; height: 24
        text: root.tabInfo ? root.tabInfo.title : ""
        color: Theme.text; font.pixelSize: Theme.fontLarge; font.weight: Font.DemiBold
    }
    Loader {
        id: loader
        anchors { left: parent.left; right: parent.right; top: head.bottom; bottom: parent.bottom; topMargin: Theme.s2 }
        source: root.tabInfo ? root.tabInfo.url : ""
        onLoaded: { if ("page" in item) item.page = root.page; if ("controller" in item) item.controller = root.tabInfo.controller }
    }
}
