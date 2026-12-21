import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Inspector of the form: searchable field list, the properties of the selected field (while authoring) and the
// detection of fields on flat pages.
FPanel {
    id: root
    readonly property var form: controller ? controller.form : null
    readonly property var author: controller ? controller.author : null
    readonly property bool authoring: controller ? controller.authoring : false
    readonly property var sel: author ? author.sel : ({})

    function iconFor(t) {
        switch (t) {
        case "Text": return "text-cursor-input"
        case "Checkbox": return "square-check"
        case "Radio": return "circle-dot"
        case "Dropdown": case "Combo": return "chevrons-up-down"
        case "List": return "list"
        case "Button": return "toggle-left"
        case "Signature": return "signature"
        }
        return "form-input"
    }

    // ---- field authoring: the way in, and the field types to draw ----
    FSection {
        title: qsTr("Fillable fields")
        FButton {
            objectName: "fill-author-toggle"
            visible: !root.authoring
            text: qsTr("Edit fields"); iconName: "form-input"; outlined: true
            onClicked: shell.triggerCommand("author.toggle")
        }
        GridLayout {
            visible: root.authoring
            Layout.fillWidth: true
            columns: 2; columnSpacing: Theme.s1; rowSpacing: Theme.s1
            Repeater {
                model: [
                    { id: "author.select", icon: "mouse-pointer-2", label: qsTr("Select"), tool: -1 },
                    { id: "author.text", icon: "text-cursor-input", label: qsTr("Text"), tool: 0 },
                    { id: "author.multiline", icon: "rows-3", label: qsTr("Multi-line"), tool: 1 },
                    { id: "author.checkbox", icon: "square-check", label: qsTr("Check box"), tool: 2 },
                    { id: "author.radio", icon: "circle-dot", label: qsTr("Radio"), tool: 3 },
                    { id: "author.dropdown", icon: "chevrons-up-down", label: qsTr("Dropdown"), tool: 4 },
                    { id: "author.listbox", icon: "list", label: qsTr("List box"), tool: 5 },
                    { id: "author.button", icon: "toggle-left", label: qsTr("Button"), tool: 6 },
                    { id: "author.signature", icon: "signature", label: qsTr("Signature"), tool: 7 }
                ]
                delegate: FButton {
                    required property var modelData
                    objectName: "fill-" + modelData.id.replace(".", "-")
                    Layout.fillWidth: true
                    text: modelData.label; iconName: modelData.icon; outlined: true
                    checkable: true; checked: root.author && root.author.fieldTool === modelData.tool
                    onClicked: shell.triggerCommand(modelData.id)
                }
            }
        }
        FButton {
            visible: root.authoring
            Layout.fillWidth: true
            text: qsTr("Done"); iconName: "check"
            onClicked: shell.triggerCommand("author.toggle")
        }
    }

    // ---- field list ----
    FSection {
        title: qsTr("Fields")
        FTextField {
            id: search
            objectName: "fill-search"
            Layout.fillWidth: true
            placeholderText: qsTr("Search fields")
            Accessible.name: qsTr("Search fields")
            onTextChanged: if (root.form) root.form.fieldsModel.filter = text
        }
        ListView {
            id: list
            objectName: "fill-fieldlist"
            Layout.fillWidth: true
            Layout.preferredHeight: count === 0 ? 130 : Math.min(contentHeight, 200)
            clip: true
            interactive: contentHeight > height
            model: root.form ? root.form.fieldsModel : null
            ScrollBar.vertical: FScrollBar { }
            currentIndex: -1
            delegate: ItemDelegate {
                required property int index
                required property int fieldId
                required property string fieldName
                required property string fieldType
                required property int fieldPage
                objectName: "fill-field-" + index
                width: list.width; height: 34
                highlighted: root.author && root.author.hasSelection && root.author.selectedId === fieldId
                contentItem: RowLayout {
                    spacing: Theme.s2
                    Icon { name: root.iconFor(fieldType); size: 16; color: Theme.textMuted }
                    Text { Layout.fillWidth: true; text: fieldName; color: Theme.text; font.pixelSize: Theme.fontSize; elide: Text.ElideRight }
                    Text { text: qsTr("p. %1").arg(fieldPage); color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
                }
                background: Rectangle { radius: Theme.radiusSmall; color: parent.highlighted ? Theme.accentSoft : parent.hovered ? Theme.hover : "transparent" }
                onClicked: root.controller.goToField(fieldId)
            }
            FEmpty {
                anchors.centerIn: parent; width: parent.width - 16
                visible: list.count === 0
                icon: "form-input"
                text: search.text === "" ? qsTr("This document has no form fields.") : qsTr("No field matches.")
                hint: search.text === "" && root.authoring ? qsTr("Pick a field type in \u201cAdd field\u201d and draw on the page.") : ""
            }
        }
    }

    // ---- selected field ----
    FSection {
        visible: root.authoring && root.author && root.author.hasSelection
        title: root.sel.title !== undefined ? root.sel.title : ""
        FField {
            label: qsTr("Name")
            FTextField {
                id: nameField
                objectName: "fill-prop-name"
                Layout.fillWidth: true
                text: root.sel.name !== undefined ? root.sel.name : ""
                invalid: root.author && root.author.error !== ""
                onEditingFinished: if (text !== root.sel.name) root.author.rename(text)
            }
        }
        Text {
            objectName: "fill-prop-error"
            visible: root.author && root.author.error !== ""
            Layout.fillWidth: true
            text: root.author ? root.author.error : ""
            color: Theme.danger; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap
        }
        FField {
            label: qsTr("Tooltip")
            FTextField {
                objectName: "fill-prop-tip"
                Layout.fillWidth: true
                text: root.sel.tooltip !== undefined ? root.sel.tooltip : ""
                onEditingFinished: if (text !== root.sel.tooltip) root.author.patch("tooltip", text)
            }
        }
        FCheckBox { objectName: "fill-prop-required"; text: qsTr("Required"); checked: !!root.sel.required; onToggled: root.author.patch("required", checked) }
        FCheckBox { objectName: "fill-prop-readonly"; text: qsTr("Read-only"); checked: !!root.sel.readOnly; onToggled: root.author.patch("readOnly", checked) }
        FCheckBox { objectName: "fill-prop-multiline"; visible: !!root.sel.isText; text: qsTr("Several lines"); checked: !!root.sel.multiline; onToggled: root.author.patch("multiline", checked) }
        FField {
            visible: !!root.sel.isText
            label: qsTr("Max length (0 = no limit)")
            FSpinBox {
                objectName: "fill-prop-maxlen"
                from: 0; to: 9999
                value: root.sel.maxLen !== undefined ? root.sel.maxLen : 0
                onValueModified: root.author.patch("maxLen", value)
            }
        }
        FField {
            visible: !!root.sel.isChoice
            label: qsTr("Type")
            FComboBox {
                objectName: "fill-prop-kind"
                Layout.fillWidth: true
                model: [qsTr("Dropdown"), qsTr("List box")]
                currentIndex: root.sel.kind !== undefined ? root.sel.kind : 0
                onActivated: (i) => root.author.patch("kind", i)
            }
        }
        FField {
            visible: !!root.sel.isChoice
            label: qsTr("Choices (one per line)")
            FillTextArea {
                id: choices
                objectName: "fill-prop-choices"
                Layout.fillWidth: true; Layout.preferredHeight: 90
                text: root.sel.choices !== undefined ? root.sel.choices : ""
                onActiveFocusChanged: if (!activeFocus && text !== root.sel.choices) root.author.patch("choices", text)
            }
        }
        FField {
            visible: !!root.sel.isButton
            label: qsTr("Caption")
            FTextField {
                objectName: "fill-prop-caption"
                Layout.fillWidth: true
                onEditingFinished: root.author.patch("caption", text)
            }
        }
        FButton {
            objectName: "fill-prop-delete"
            text: root.sel.deleteText !== undefined ? root.sel.deleteText : qsTr("Delete field")
            iconName: "trash-2"; danger: true; outlined: true
            onClicked: root.author.deleteSelected()
        }
    }

    // ---- detection on flat pages ----
    FSection {
        visible: root.authoring
        title: qsTr("Flat pages")
        Text {
            Layout.fillWidth: true
            text: qsTr("Suggest fields for this page from lines, boxes and underscores.")
            color: Theme.textMuted; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap
        }
        FCheckBox {
            objectName: "fill-all-pages"
            visible: root.author && root.author.pageCount > 1
            text: qsTr("All %1 pages").arg(root.author ? root.author.pageCount : 0)
            checked: root.author && root.author.allPages
            onToggled: root.author.allPages = checked
        }
        FButton {
            objectName: "fill-detect"
            text: qsTr("Detect fields"); iconName: "wand-sparkles"; outlined: true
            onClicked: root.author.detect()
        }
        Text {
            objectName: "fill-ai-hint"
            visible: root.author && root.author.detected && root.author.suggestAi
            Layout.fillWidth: true
            text: qsTr("Few or uncertain fields found. An AI model can look at the page picture and find them.")
            color: Theme.warning; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap
        }
        FButton {
            objectName: "fill-find-ai"
            visible: root.author && root.author.detected
            enabled: root.author && !root.author.busy
            text: qsTr("Find with AI"); iconName: "sparkles"; outlined: true
            onClicked: root.author.findWithAi()
        }
        ListView {
            id: props
            objectName: "fill-proposals"
            visible: root.author && root.author.detected && count > 0
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 180)
            clip: true
            interactive: contentHeight > height
            model: root.author ? root.author.proposalList : []
            ScrollBar.vertical: FScrollBar { }
            delegate: RowLayout {
                required property var modelData
                required property int index
                width: props.width; height: 32
                spacing: Theme.s2
                FCheckBox { checked: modelData.checked; onToggled: root.author.setProposalChecked(index, checked); Accessible.name: modelData.label }
                FTextField {
                    objectName: "fill-proposal-label-" + index
                    Layout.fillWidth: true; implicitHeight: 28
                    text: modelData.label === qsTr("(no label)") ? "" : modelData.label
                    placeholderText: qsTr("(no label)")
                    onTextEdited: root.author.setProposalLabel(index, text)
                    Accessible.name: qsTr("Label of the field")
                }
                Text { text: modelData.kind; color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
            }
        }
        Text {
            objectName: "fill-proposals-empty"
            visible: root.author && root.author.detected && props.count === 0
            Layout.fillWidth: true
            text: qsTr("Nothing that looks like a field was found.")
            color: Theme.textMuted; font.pixelSize: Theme.fontSize; wrapMode: Text.Wrap
        }
        RowLayout {
            visible: root.author && root.author.detected && props.count > 0
            Layout.fillWidth: true; spacing: Theme.s1
            Text { text: qsTr("Field size"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
            Repeater {
                model: [qsTr("Compact"), qsTr("Normal"), qsTr("Large")]
                delegate: FButton {
                    required property string modelData
                    required property int index
                    objectName: "fill-field-size-" + index
                    Layout.fillWidth: true
                    text: modelData; outlined: true
                    checkable: true; checked: root.author && root.author.fieldSize === index
                    onClicked: root.author.fieldSize = index
                }
            }
        }
        FButton {
            objectName: "fill-create-checked"
            visible: root.author && root.author.detected && props.count > 0
            text: qsTr("Create checked fields"); primary: true
            onClicked: root.author.createChecked()
        }
    }
}
