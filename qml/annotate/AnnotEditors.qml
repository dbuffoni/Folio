import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Floated over the canvas: the inline free-text editor and the note (comment) popup.
Item {
    id: root
    property var view
    property var page
    property var controller
    readonly property bool ready: controller !== null && controller !== undefined

    // ---- inline text box editor ----
    Rectangle {
        id: box
        objectName: "annot-inline-box"
        visible: root.ready && root.controller.inlineActive
        x: root.ready ? root.controller.inlineRect.x : 0
        y: root.ready ? root.controller.inlineRect.y : 0
        width: root.ready ? Math.max(24, root.controller.inlineRect.width) : 0
        height: root.ready ? Math.max(18, root.controller.inlineRect.height) : 0
        color: root.ready ? root.controller.inlineFill : "white"
        border.width: 1; border.color: Theme.accent
        clip: true
        TextEdit {
            id: te
            objectName: "annot-inline-edit"
            anchors.fill: parent; anchors.margins: 3
            wrapMode: TextEdit.Wrap
            selectByMouse: true
            color: root.ready ? root.controller.inlineColor : "black"
            font.family: root.ready ? root.controller.inlineFamily : "Liberation Sans"
            font.pixelSize: root.ready ? root.controller.inlinePixelSize : 14
            font.bold: root.ready && root.controller.inlineBold
            font.italic: root.ready && root.controller.inlineItalic
            horizontalAlignment: root.ready && root.controller.inlineAlign === 1 ? TextEdit.AlignHCenter : root.ready && root.controller.inlineAlign === 2 ? TextEdit.AlignRight : TextEdit.AlignLeft
            onTextChanged: if (root.ready && root.controller.inlineActive) root.controller.inlineText = text
            onActiveFocusChanged: if (!activeFocus && root.ready && root.controller.inlineActive) root.controller.commitInline(false)
            Keys.onPressed: (e) => {
                if (e.key === Qt.Key_Escape) { root.controller.cancelInline(true); e.accepted = true }
                else if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.ControlModifier)) { root.controller.commitInline(true); e.accepted = true }
            }
        }
    }

    // ---- note / comment popup ----
    Popup {
        id: pop
        objectName: "annot-note-popup"
        parent: root
        x: root.ready ? Math.max(8, Math.min(root.controller.notePos.x, root.width - width - 8)) : 0
        y: root.ready ? Math.max(8, Math.min(root.controller.notePos.y, root.height - height - 8)) : 0
        width: 320
        padding: Theme.s3
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: if (root.ready && root.controller.noteActive) root.controller.commitNote(true)
        background: Rectangle {
            radius: Theme.radius; color: Theme.surface; border.width: 1; border.color: Theme.border
        }
        contentItem: ColumnLayout {
            spacing: Theme.s2
            Text {
                objectName: "annot-note-head"
                Layout.fillWidth: true
                text: root.ready ? root.controller.noteHead : ""
                color: Theme.textMuted; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight
            }
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 116
                radius: Theme.radiusSmall
                color: nt.activeFocus ? Theme.surface : Theme.surfaceAlt
                border.width: 1; border.color: nt.activeFocus ? Theme.accent : Theme.border
                ScrollView {
                    anchors.fill: parent; anchors.margins: 2
                    TextArea {
                        id: nt
                        objectName: "annot-note-edit"
                        wrapMode: TextEdit.Wrap
                        color: Theme.text; font.pixelSize: Theme.fontSize
                        placeholderText: qsTr("Type a comment…")
                        placeholderTextColor: Theme.textMuted
                        selectByMouse: true
                        background: null
                        onTextChanged: if (root.ready && root.controller.noteActive) root.controller.noteText = text
                        Keys.onPressed: (e) => {
                            if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.ControlModifier)) { root.controller.commitNote(true); pop.close(); e.accepted = true }
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.s2
                FButton { objectName: "annot-note-delete"; text: qsTr("Delete"); iconName: "trash-2"; danger: true; tip: qsTr("Delete this annotation"); onClicked: { root.controller.deleteNote(); pop.close() } }
                Item { Layout.fillWidth: true }
                FButton { objectName: "annot-note-done"; text: qsTr("Done"); primary: true; tip: qsTr("Save the comment (Ctrl+Enter)"); onClicked: { root.controller.commitNote(true); pop.close() } }
            }
        }
    }

    Connections {
        target: root.ready ? root.controller : null
        ignoreUnknownSignals: true
        function onInlineChanged() {
            if (root.controller.inlineActive) { te.text = root.controller.inlineText; te.forceActiveFocus(); te.selectAll() }
        }
        function onNoteChanged() {
            if (root.controller.noteActive) { nt.text = root.controller.noteText; pop.open(); nt.forceActiveFocus() }
            else if (pop.opened) pop.close()
        }
    }
}
