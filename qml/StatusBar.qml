import QtQuick
import QtQuick.Controls
import Folio.Ui

Rectangle {
    id: root
    property var page
    property var view: page ? page.view : null
    implicitHeight: Theme.statusBarHeight
    color: Theme.surface
    Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }

    Text {
        id: countText
        anchors.left: parent.left; anchors.leftMargin: Theme.s4; anchors.verticalCenter: parent.verticalCenter
        text: root.page ? qsTr("%n page(s)", "", root.view ? root.view.pageCount : 0) : qsTr("Open a PDF to start")
        color: Theme.textMuted; font.pixelSize: Theme.fontSmall
    }
    // notices about the file (protected / signed / repaired): use the room left between the page count and the page controls
    Item {
        id: notices
        objectName: "status-notices"
        visible: root.page !== null && root.page !== undefined && (root.page.locked || root.page.signedDoc || root.page.repaired)
        anchors.left: countText.right; anchors.leftMargin: Theme.s4
        anchors.right: controls.left; anchors.rightMargin: Theme.s3
        anchors.verticalCenter: parent.verticalCenter
        height: parent.height
        // below this width only the icons stay (the tooltip carries the text)
        readonly property bool iconsOnly: width < 360
        Row {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width; spacing: Theme.s3; clip: true
            Row {
                visible: root.page && root.page.locked; spacing: 4
                Icon { objectName: "status-lock"; name: "lock"; size: 13; color: Theme.textMuted; anchors.verticalCenter: parent.verticalCenter }
                Text { objectName: "status-lock-text"; visible: !notices.iconsOnly; text: root.page ? root.page.lockText : ""; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
                       elide: Text.ElideRight; width: Math.min(implicitWidth, notices.width - 30); anchors.verticalCenter: parent.verticalCenter }
                HoverHandler { id: lockHover }
                ToolTip.visible: lockHover.hovered; ToolTip.text: root.page ? root.page.lockText : ""; ToolTip.delay: 500
            }
            Row {
                visible: root.page && root.page.signedDoc && !(root.page.locked && notices.width < 520); spacing: 4
                Icon { name: "signature"; size: 13; color: Theme.textMuted; anchors.verticalCenter: parent.verticalCenter }
                Text { objectName: "status-signed-text"; visible: !notices.iconsOnly; text: qsTr("Signed document"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall; anchors.verticalCenter: parent.verticalCenter }
                HoverHandler { id: signedHover }
                ToolTip.visible: signedHover.hovered; ToolTip.text: qsTr("Saving asks how to keep the signatures"); ToolTip.delay: 500
            }
            Row {
                visible: root.page && root.page.repaired; spacing: 4
                Icon { name: "triangle-alert"; size: 13; color: Theme.danger; anchors.verticalCenter: parent.verticalCenter }
                Text { objectName: "status-repaired-text"; visible: !notices.iconsOnly; text: qsTr("Repaired file"); color: Theme.danger; font.pixelSize: Theme.fontSmall; anchors.verticalCenter: parent.verticalCenter }
                HoverHandler { id: repHover }
                ToolTip.visible: repHover.hovered; ToolTip.text: qsTr("The file was damaged: Folio opened a repaired copy. Use Save as to keep it."); ToolTip.delay: 500
            }
        }
    }
    Row {
        id: controls
        visible: root.page !== null && root.page !== undefined
        anchors.right: parent.right; anchors.rightMargin: Theme.s3; anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        FButton { objectName: "prev-page"; iconName: "chevron-up"; iconSize: 16; implicitHeight: 24; implicitWidth: 26; text: qsTr("Previous page"); showText: false; tip: qsTr("Previous page"); onClicked: shell.triggerCommand("view.prevpage") }
        TextField {
            id: pageField
            objectName: "page-box"
            width: 40; height: 24
            horizontalAlignment: TextInput.AlignHCenter
            font.pixelSize: Theme.fontSmall
            color: Theme.text
            selectByMouse: true
            validator: IntValidator { bottom: 1; top: Math.max(1, root.view ? root.view.pageCount : 1) }
            Accessible.name: qsTr("Page")
            text: root.view ? String(root.view.currentPage + 1) : ""
            onActiveFocusChanged: if (!activeFocus && root.view) text = String(root.view.currentPage + 1)
            onEditingFinished: if (root.view && text !== "") root.view.goToPage(parseInt(text) - 1)
            background: Rectangle { radius: 5; color: pageField.activeFocus ? Theme.surface : Theme.surfaceAlt; border.width: pageField.activeFocus ? 1 : 0; border.color: Theme.accent }
        }
        Text { anchors.verticalCenter: parent.verticalCenter; text: "/ " + (root.view ? root.view.pageCount : "–"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall; rightPadding: 4 }
        FButton { objectName: "next-page"; iconName: "chevron-down"; iconSize: 16; implicitHeight: 24; implicitWidth: 26; text: qsTr("Next page"); showText: false; tip: qsTr("Next page"); onClicked: shell.triggerCommand("view.nextpage") }
        Rectangle { width: 1; height: 16; color: Theme.border; anchors.verticalCenter: parent.verticalCenter }
        FButton { objectName: "zoom-out-btn"; iconName: "minus"; iconSize: 16; implicitHeight: 24; implicitWidth: 26; text: qsTr("Zoom out"); showText: false; tip: qsTr("Zoom out"); onClicked: shell.triggerCommand("view.zoomout") }
        TextField {
            id: zoomField
            objectName: "zoom-box"
            width: 58; height: 24
            horizontalAlignment: TextInput.AlignHCenter
            font.pixelSize: Theme.fontSmall
            color: Theme.text
            selectByMouse: true
            Accessible.name: qsTr("Zoom")
            text: root.view ? Math.round(root.view.zoomPercent) + "%" : ""
            onActiveFocusChanged: if (!activeFocus && root.view) text = Math.round(root.view.zoomPercent) + "%"
            onAccepted: { var v = parseFloat(text.replace("%", "")); if (root.view && v > 0) root.view.zoomPercentTo(v); focus = false }
            background: Rectangle { radius: 5; color: zoomField.activeFocus ? Theme.surface : Theme.surfaceAlt; border.width: zoomField.activeFocus ? 1 : 0; border.color: Theme.accent }
        }
        FButton { id: zoomMenuBtn; iconName: "chevron-down"; iconSize: 14; implicitHeight: 24; implicitWidth: 24; text: qsTr("Zoom presets"); showText: false; tip: qsTr("Zoom presets")
            onClicked: zoomMenu.popupAt(zoomMenuBtn) }
        FButton { objectName: "zoom-in-btn"; iconName: "plus"; iconSize: 16; implicitHeight: 24; implicitWidth: 26; text: qsTr("Zoom in"); showText: false; tip: qsTr("Zoom in"); onClicked: shell.triggerCommand("view.zoomin") }
    }
    Popup {
        id: zoomMenu
        property Item anchorItem
        function popupAt(it) { anchorItem = it; parent = it; x = it.width - width; y = -height - 6; open() }
        padding: 6
        background: Rectangle { color: Theme.surface; radius: Theme.radius; border.color: Theme.border }
        contentItem: Column {
            Repeater {
                model: [qsTr("Fit width"), qsTr("Fit page"), qsTr("Actual size"), "50%", "75%", "100%", "125%", "150%", "200%", "300%", "400%"]
                delegate: MenuRow {
                    required property string modelData
                    required property int index
                    width: 160
                    text: modelData
                    onActivated: {
                        zoomMenu.close()
                        if (!root.view) return
                        if (index === 0) root.view.fitWidth(); else if (index === 1) root.view.fitPage(); else if (index === 2) root.view.actualSize()
                        else root.view.zoomPercentTo(parseFloat(modelData))
                    }
                }
            }
        }
    }
}
