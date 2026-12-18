import QtQuick
import QtQuick.Controls
import Folio.Ui

// The in-place text editor: floats over the canvas at the line being edited (geometry from the controller, which
// follows scroll and zoom). Enter (or Ctrl+Enter for new multi-line text) commits, Esc cancels, losing focus commits.
Item {
    id: root
    property var view
    property var page
    property var controller
    readonly property bool active: controller ? controller.editing : false
    property bool finished: true
    readonly property alias editor: ta

    function commit() {
        if (finished || !controller) return
        finished = true
        controller.commitEditor(ta.text)
    }
    function cancel() {
        if (finished || !controller) return
        finished = true
        controller.cancelEditor()
    }

    Connections {
        target: root.controller
        // the controller is assigned after creation: Qt 6.4 would warn about the handler while the target is still null
        ignoreUnknownSignals: true
        function onEditorChanged() {
            if (root.controller.editing) {
                root.finished = false
                ta.text = root.controller.editorText
                ta.forceActiveFocus()
                ta.cursorPosition = ta.length
            }
        }
        function onCommitRequested() { root.commit() }
    }

    Rectangle {
        id: frame
        objectName: "edit-inline-frame"
        visible: root.active
        x: root.controller ? root.controller.editorRect.x : 0
        y: root.controller ? root.controller.editorRect.y : 0
        width: root.controller ? root.controller.editorRect.width : 0
        height: root.controller ? root.controller.editorRect.height : 0
        radius: 2
        color: root.controller && root.controller.editorOverflow ? "#fff0c8" : "#ffffff"
        border.width: 1.5
        border.color: root.controller && root.controller.editorOverflow ? Theme.warning : Theme.accent
        ToolTip.visible: root.active && root.controller && root.controller.editorOverflow
        ToolTip.text: qsTr("The new text is wider than the space available and may overlap other content.")

        TextArea {
            id: ta
            objectName: "edit-inline-editor"
            anchors.fill: parent
            padding: 1; topPadding: 1; bottomPadding: 1; leftPadding: 2; rightPadding: 2
            background: null
            selectByMouse: true
            wrapMode: root.controller && root.controller.editorMulti ? TextEdit.Wrap : TextEdit.NoWrap
            font.family: root.controller ? root.controller.editorFamily : ""
            font.bold: root.controller ? root.controller.editorBold : false
            font.italic: root.controller ? root.controller.editorItalic : false
            font.pixelSize: root.controller ? Math.max(6, root.controller.editorPixelSize) : 12
            color: root.controller && root.controller.editorColor.hslLightness < 0.75 ? root.controller.editorColor : "#000000"
            selectionColor: Theme.accentSoft
            selectedTextColor: "#000000"
            Accessible.name: qsTr("Inline text editor")
            onTextChanged: if (root.active && !root.finished) root.controller.textEdited(text)
            onActiveFocusChanged: if (!activeFocus && root.active && !root.finished) root.commit()
            Keys.onPressed: (e) => {
                if (e.key === Qt.Key_Escape) { root.cancel(); e.accepted = true }
                else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) {
                    if (!root.controller.editorMulti || (e.modifiers & Qt.ControlModifier)) { root.commit(); e.accepted = true }
                }
            }
        }
    }
}
