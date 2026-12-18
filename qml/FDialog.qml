import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Base of every Folio dialog: modal card with a title, content and a button row.
//   FDialog { title: ...; acceptText: qsTr("Save"); result: ({ ... }) ; ColumnLayout { ...content... } }
// The host reads `result` when the dialog is accepted. `controller` is the C++ object passed to execDialog.
Popup {
    id: root
    property string title
    property string acceptText: qsTr("OK")
    property string rejectText: qsTr("Cancel")
    property bool showReject: true
    property bool acceptEnabled: true
    property bool dangerAccept: false
    property int dialogWidth: 440
    property var controller
    property var result: ({})
    property var shellProps: ({})
    property int dialogId: 0
    default property alias content: body.data
    property alias footerExtra: extra.data
    // handleAccept: the accept button / Enter emit acceptRequested() instead of closing (wizards, slide shows)
    property bool handleAccept: false
    signal acceptRequested()
    signal accepted()
    signal rejected()
    property bool done: false

    function accept() { if (!acceptEnabled) return; if (done) return; done = true; accepted(); close(); shell.finishDialog(dialogId, true, result) }
    function activate() { if (handleAccept) acceptRequested(); else accept() }
    function reject() { if (done) return; done = true; rejected(); close(); shell.finishDialog(dialogId, false, ({})) }

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    dim: true
    focus: true
    padding: 0
    width: Math.min(dialogWidth, (parent ? parent.width : 600) - 32)
    closePolicy: Popup.CloseOnEscape
    onClosed: if (!done) { done = true; shell.finishDialog(dialogId, false, ({})) }
    Overlay.modal: Rectangle { color: Theme.scrim }

    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 100 } }
    background: Rectangle {
        radius: Theme.radius + 4
        color: Theme.surface
        border.width: 1; border.color: Theme.border
    }

    contentItem: ColumnLayout {
        spacing: 0
        focus: true
        Keys.onReturnPressed: (e) => { if (root.acceptEnabled && !(Window.activeFocusItem instanceof TextArea)) root.activate() }
        Keys.onEnterPressed: (e) => { if (root.acceptEnabled && !(Window.activeFocusItem instanceof TextArea)) root.activate() }
        Text {
            text: root.title
            visible: root.title !== ""
            Layout.fillWidth: true; Layout.margins: Theme.s5; Layout.bottomMargin: Theme.s3
            font.pixelSize: Theme.fontLarge + 2; font.weight: Font.DemiBold; color: Theme.text
            wrapMode: Text.Wrap
        }
        ColumnLayout {
            id: body
            Layout.fillWidth: true
            Layout.leftMargin: Theme.s5; Layout.rightMargin: Theme.s5
            spacing: Theme.s3
        }
        RowLayout {
            Layout.fillWidth: true; Layout.margins: Theme.s5; Layout.topMargin: Theme.s4
            spacing: Theme.s2
            RowLayout { id: extra; spacing: Theme.s2 }
            Item { Layout.fillWidth: true }
            FButton { objectName: "dialog-reject"; visible: root.showReject; text: root.rejectText; outlined: true; onClicked: root.reject() }
            FButton { objectName: "dialog-accept"; text: root.acceptText; primary: true; danger: false; enabled: root.acceptEnabled; onClicked: root.activate() }
        }
    }
}
