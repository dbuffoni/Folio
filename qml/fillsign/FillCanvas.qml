import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Everything Fill & Sign floats over the page canvas: the form banner, in-place field editors (text, multi-line, choice
// popup), the cover-and-type editor, field tooltips and the placement bar of signatures/stamps.
// `controller` is the FillController of the document; geometry is computed in C++ (viewport coordinates).
Item {
    id: root
    property var view
    property var page
    property var controller
    readonly property var form: controller ? controller.form : null
    readonly property var cover: controller ? controller.cover : null
    readonly property var place: controller ? controller.place : null
    readonly property bool fillMode: shell.mode === 0 || shell.mode === 3

    // ---- banner ----
    Rectangle {
        id: banner
        objectName: "fill-banner"
        visible: root.form !== null && root.form.bannerVisible
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.s2
        width: Math.min(parent.width - 2 * Theme.s3, bannerRow.implicitWidth + 2 * Theme.s3)
        height: 38
        radius: Theme.radius
        color: Theme.surface
        border.width: 1; border.color: Theme.border
        RowLayout {
            id: bannerRow
            anchors.fill: parent
            anchors.leftMargin: Theme.s3; anchors.rightMargin: Theme.s1
            spacing: Theme.s3
            Icon { name: "form-input"; color: Theme.accent }
            Text {
                objectName: "fill-banner-text"
                Layout.fillWidth: true
                text: root.form ? root.form.bannerText : ""
                color: Theme.text; font.pixelSize: Theme.fontSize
                elide: Text.ElideRight
            }
            FCheckBox {
                objectName: "fill-banner-highlight"
                visible: root.form !== null && !root.form.xfa && banner.width > 420
                text: qsTr("Highlight fields")
                checked: root.form ? root.form.highlight : true
                onToggled: root.form.highlight = checked
            }
            FButton {
                objectName: "fill-banner-dismiss"
                iconName: "x"; iconSize: 14; implicitWidth: 28; implicitHeight: 28
                text: qsTr("Dismiss"); showText: false; tip: qsTr("Dismiss")
                onClicked: root.form.dismissBanner()
            }
        }
    }

    // ---- field tooltip ----
    ToolTip {
        visible: root.form !== null && root.fillMode && root.form.hoverTip !== ""
        delay: 500
        x: root.form ? root.form.hoverPos.x + 12 : 0
        y: root.form ? root.form.hoverPos.y + 18 : 0
        text: root.form ? root.form.hoverTip : ""
        contentItem: Text { text: root.form ? root.form.hoverTip : ""; color: Theme.text; font.pixelSize: Theme.fontSmall }
        background: Rectangle { radius: Theme.radiusSmall; color: Theme.surface; border.width: 1; border.color: Theme.border }
    }

    // ---- in-place editor: single line ----
    TextField {
        id: lineEditor
        objectName: "fill-editor"
        visible: root.form !== null && root.form.editorKind === "text"
        x: root.form ? root.form.editorRect.x : 0
        y: root.form ? root.form.editorRect.y : 0
        width: root.form ? root.form.editorRect.width : 0
        height: root.form ? root.form.editorRect.height : 0
        font.pixelSize: root.form ? root.form.editorFont : 12
        maximumLength: root.form && root.form.editorMaxLen > 0 ? root.form.editorMaxLen : 32767
        echoMode: root.form && root.form.editorPassword ? TextInput.Password : TextInput.Normal
        horizontalAlignment: root.form ? root.form.editorAlign : Text.AlignLeft
        verticalAlignment: Text.AlignVCenter
        color: "#111111"       // the editor sits on the (white) page in both themes
        placeholderText: root.form && root.form.editorSuggestion !== "" ? root.form.editorSuggestion + "  \u21E5" : ""
        placeholderTextColor: "#6b7280"
        selectionColor: "#bfd4ff"; selectedTextColor: "#111111"
        selectByMouse: true
        topPadding: 0; bottomPadding: 0; leftPadding: 4; rightPadding: 4
        background: Rectangle { color: "#ffffff"; border.width: 2; border.color: Theme.accent; radius: 2 }
        onTextEdited: root.form.editorText = text
        Keys.onReturnPressed: root.form.closeEditor(true)
        Keys.onEnterPressed: root.form.closeEditor(true)
        Keys.onEscapePressed: root.form.closeEditor(false)
        Keys.onTabPressed: { if (text === "" && root.form.editorSuggestion !== "") { root.form.acceptSuggestion(); text = root.form.editorText } else root.form.tabFromEditor(false) }
        Keys.onBacktabPressed: root.form.tabFromEditor(true)
        onActiveFocusChanged: if (!activeFocus && visible) Qt.callLater(function () { if (root.form && root.form.editorKind === "text" && !lineEditor.activeFocus) root.form.closeEditor(true) })
        ToolTip.visible: root.form !== null && root.form.editorTip !== "" && visible && hovered
        ToolTip.text: root.form ? root.form.editorTip : ""
        Connections {
            target: root.form
            function onEditorOpened() {
                if (root.form.editorKind !== "text") return
                lineEditor.text = root.form.editorText
                lineEditor.forceActiveFocus()
                lineEditor.selectAll()
            }
        }
    }

    // ---- in-place editor: several lines ----
    Rectangle {
        id: multiBox
        objectName: "fill-editor-multi-box"
        visible: root.form !== null && root.form.editorKind === "multi"
        x: root.form ? root.form.editorRect.x : 0
        y: root.form ? root.form.editorRect.y : 0
        width: root.form ? root.form.editorRect.width : 0
        height: root.form ? root.form.editorRect.height : 0
        color: "#ffffff"; border.width: 2; border.color: Theme.accent; radius: 2
        clip: true
        Flickable {
            id: multiFlick
            anchors.fill: parent; anchors.margins: 2
            contentWidth: width; contentHeight: multiEditor.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: FScrollBar { }
            TextArea.flickable: TextArea {
                id: multiEditor
                objectName: "fill-editor-multi"
                font.pixelSize: root.form ? root.form.editorFont : 11
                color: "#111111"
                selectionColor: "#bfd4ff"; selectedTextColor: "#111111"
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                leftPadding: 4; rightPadding: 4; topPadding: 2; bottomPadding: 2
                background: null
                onTextChanged: if (activeFocus) root.form.editorText = text
                Keys.onReturnPressed: (e) => { if (e.modifiers & Qt.ControlModifier) root.form.closeEditor(true); else e.accepted = false }
                Keys.onEnterPressed: (e) => { if (e.modifiers & Qt.ControlModifier) root.form.closeEditor(true); else e.accepted = false }
                Keys.onEscapePressed: root.form.closeEditor(false)
                Keys.onTabPressed: root.form.tabFromEditor(false)
                Keys.onBacktabPressed: root.form.tabFromEditor(true)
                onActiveFocusChanged: if (!activeFocus && multiBox.visible) Qt.callLater(function () { if (root.form && root.form.editorKind === "multi" && !multiEditor.activeFocus) root.form.closeEditor(true) })
            }
        }
        Connections {
            target: root.form
            function onEditorOpened() {
                if (root.form.editorKind !== "multi") return
                multiEditor.text = root.form.editorText
                multiEditor.forceActiveFocus()
                multiEditor.selectAll()
            }
        }
    }

    // ---- choice popup (combo box / list box) ----
    Popup {
        id: choice
        objectName: "fill-choice"
        parent: root
        x: root.form ? root.form.choiceRect.x : 0
        y: root.form ? root.form.choiceRect.y + root.form.choiceRect.height + 2 : 0
        width: Math.max(root.form ? root.form.choiceRect.width : 0, 180)
        padding: 4
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: if (root.form && root.form.choiceOpen) root.form.closeChoice()
        Connections {
            target: root.form
            function onChoiceChanged() { if (root.form.choiceOpen) choice.open(); else choice.close() }
        }
        background: Rectangle { radius: Theme.radius; color: Theme.surface; border.width: 1; border.color: Theme.border }
        contentItem: ListView {
            id: choiceList
            objectName: "fill-choice-list"
            implicitHeight: Math.min(contentHeight, 240)
            clip: true
            model: root.form ? root.form.choiceOptions : []
            ScrollBar.vertical: FScrollBar { }
            delegate: ItemDelegate {
                required property var modelData
                required property int index
                objectName: "fill-choice-" + index
                width: choiceList.width; height: 30
                contentItem: RowLayout {
                    spacing: 8
                    Icon { Layout.preferredWidth: 16; name: modelData.selected ? "check" : ""; size: 14; color: Theme.accent }
                    Text { Layout.fillWidth: true; text: modelData.label; color: Theme.text; font.pixelSize: Theme.fontSize; elide: Text.ElideRight }
                }
                background: Rectangle { radius: Theme.radiusSmall; color: parent.hovered ? Theme.hover : "transparent" }
                onClicked: root.form.chooseOption(index)
            }
        }
    }

    // ---- cover & type editor (flat forms) ----
    TextField {
        id: coverEditor
        objectName: "fill-cover-edit"
        visible: root.cover !== null && root.cover.editorOpen
        x: root.cover ? root.cover.editorRect.x : 0
        y: root.cover ? root.cover.editorRect.y : 0
        width: root.cover ? Math.max(root.cover.editorRect.width, 40) : 0
        height: root.cover ? root.cover.editorRect.height : 0
        font.pixelSize: root.cover ? root.cover.editorFont : 11
        verticalAlignment: Text.AlignVCenter
        color: "#111111"
        placeholderText: root.cover ? root.cover.placeholder : ""
        placeholderTextColor: "#6b7280"
        selectionColor: "#bfd4ff"; selectedTextColor: "#111111"
        selectByMouse: true
        topPadding: 0; bottomPadding: 0; leftPadding: 3; rightPadding: 3
        background: Rectangle { color: "#ffffff"; border.width: 2; border.color: Theme.accent; radius: 2 }
        onTextEdited: root.cover.setEditorText(text)
        Keys.onReturnPressed: root.cover.commit()
        Keys.onEnterPressed: root.cover.commit()
        Keys.onEscapePressed: root.cover.cancel()
        Keys.onTabPressed: { if (text === "" && root.cover.suggestion !== "") { root.cover.acceptSuggestion(); text = root.cover.editorText } }
        onActiveFocusChanged: if (!activeFocus && visible) Qt.callLater(function () { if (root.cover && root.cover.editorOpen && !coverEditor.activeFocus) root.cover.commit() })
        Connections {
            target: root.cover
            function onEditorOpened() { coverEditor.text = ""; coverEditor.forceActiveFocus() }
        }
    }

    // ---- placement bar (signature / initials / date / stamp) ----
    Rectangle {
        id: bar
        objectName: "sign-bar"
        visible: root.place !== null && root.place.barVisible
        anchors.horizontalCenter: parent.horizontalCenter
        // top of the canvas (below the banner): signatures usually go near the bottom of a page, where a bottom bar would cover them
        y: (banner.visible ? banner.y + banner.height : 0) + Theme.s2
        width: Math.min(parent.width - 2 * Theme.s3, 720)
        height: barCol.implicitHeight + 2 * Theme.s3
        radius: Theme.radius
        color: Theme.surface
        border.width: 1; border.color: Theme.border
        ColumnLayout {
            id: barCol
            anchors.fill: parent; anchors.margins: Theme.s3
            spacing: Theme.s2
            Text {
                Layout.fillWidth: true
                text: qsTr("Drag to move, corners resize, top handle rotates. Enter places, Esc cancels.")
                color: Theme.textMuted; font.pixelSize: Theme.fontSmall
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.s2
                FComboBox {
                    id: scope
                    objectName: "sign-scope"
                    implicitWidth: 150
                    model: [qsTr("This page"), qsTr("Every page"), qsTr("Pages\u2026"), qsTr("All pages")]
                    currentIndex: root.place ? root.place.scopeIndex : 0
                    onActivated: (i) => root.place.scopeIndex = i
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Apply to more pages (position-matched)")
                }
                FTextField {
                    objectName: "sign-pages"
                    visible: scope.currentIndex === 2
                    Layout.preferredWidth: 130
                    placeholderText: qsTr("1,3,5-7")
                    text: root.place ? root.place.pagesText : ""
                    onTextEdited: root.place.pagesText = text
                    Keys.onReturnPressed: root.place.confirm()
                }
                Item { Layout.fillWidth: true }
                FButton {
                    objectName: "sign-cancel"
                    text: qsTr("Cancel"); outlined: true
                    onClicked: root.place.cancel()
                }
                FButton {
                    objectName: "sign-ok"
                    text: qsTr("Place"); primary: true; iconName: "check"
                    onClicked: root.place.confirm()
                }
            }
        }
    }
}
