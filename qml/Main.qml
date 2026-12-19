import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQml
import Folio.Ui

ApplicationWindow {
    id: win
    objectName: "main-window"
    width: 1280; height: 820
    minimumWidth: 640; minimumHeight: 420
    title: shell.windowTitle
    color: Theme.bg
    font.pixelSize: Theme.fontSize
    onClosing: (close) => { close.accepted = shell.requestClose() }

    // every command's shortcut is window-wide
    Instantiator {
        model: shell.commands
        delegate: Shortcut {
            sequence: model.seq
            enabled: model.enabled && model.seq !== ""
            context: Qt.WindowShortcut
            onActivated: model.action.trigger()
        }
    }
    Shortcut { sequence: "F10"; context: Qt.WindowShortcut; onActivated: { appMenu.popupAt(tabStrip.menuButton); appMenu.move(1) } }
    Shortcut { sequences: ["Ctrl+Tab", "Ctrl+PgDown"]; onActivated: shell.currentIndex = (shell.currentIndex + 1) % (shell.tabs.length + 1) }
    Shortcut { sequences: ["Ctrl+Shift+Tab", "Ctrl+PgUp"]; onActivated: shell.currentIndex = (shell.currentIndex + shell.tabs.length) % (shell.tabs.length + 1) }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        TabStrip {
            id: tabStrip
            menuOpen: appMenu.visible
            Layout.fillWidth: true
            onMenuRequested: (anchor) => appMenu.popupAt(anchor)
            onPaletteRequested: palette.open()
        }
        ModeBar { Layout.fillWidth: true; visible: shell.currentIndex > 0 }
        ActionBar {
            id: toolbar
            Layout.fillWidth: true
            visible: shell.currentIndex > 0 && model !== null && model.count > 0
            model: shell.toolbarFor(shell.mode)
            objectName: "toolbar"
        }
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            HomeView { anchors.fill: parent; visible: shell.currentIndex === 0 }
            Repeater {
                model: shell.tabs
                delegate: DocumentView {
                    required property var modelData
                    required property int index
                    anchors.fill: parent
                    page: modelData.page
                    visible: shell.currentIndex === index + 1
                }
            }
        }
        StatusBar { Layout.fillWidth: true; page: shell.current }
    }

    // application menu (File, Edit, View, Tools, Help as sub-menus)
    ActionMenu { id: appMenu; objectName: "app-menu"; model: shell.appMenu; minWidth: 200 }
    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]
        onDropped: (drop) => { if (drop.hasUrls) shell.openUrls(drop.urls) }
    }
    CommandPalette { id: palette }
    DialogHost { anchors.fill: parent }
    Toast { anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: Theme.statusBarHeight + 16 }
}
