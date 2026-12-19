import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Merge PDFs / Images to PDF. controller: MergeController. The dialog returns { action: "open" | "save" }; the merge itself runs
// afterwards with the shell's progress dialog (and this dialog opens again with the same list when it fails or is cancelled).
FDialog {
    id: root
    property bool imagesOnly: false
    title: imagesOnly ? qsTr("Images to PDF") : qsTr("Merge PDFs")
    acceptText: imagesOnly ? qsTr("Create & open") : qsTr("Merge & open")
    dialogWidth: 860
    acceptEnabled: controller ? controller.ready : false
    property string action: "open"
    result: ({ action: action })
    readonly property real listH: 220
    readonly property bool wide: width > 700

    footerExtra: FButton { objectName: "merge-save"; text: root.imagesOnly ? qsTr("Create & save as…") : qsTr("Merge & save as…"); outlined: true; enabled: root.acceptEnabled
        onClicked: { root.action = "save"; root.accept() } }

    OrganiseScroll {
        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
            text: root.imagesOnly ? qsTr("Add pictures (JPG, PNG, WebP, TIFF), put them in order, and choose how they fit on the pages.")
                                  : qsTr("Add PDF files (and pictures), drag the grip to put them in order, and give each a page range such as 1-3,7,10-.") }

        RowLayout {
            Layout.fillWidth: true; spacing: Theme.s3
            // the list of files
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: root.listH
                color: Theme.surfaceAlt; radius: Theme.radius; border.width: 1; border.color: drop.containsDrag ? Theme.accent : Theme.border
                clip: true
                ListView {
                    id: list
                    objectName: "merge-list"
                    anchors.fill: parent; anchors.margins: 4
                    model: root.controller
                    spacing: 2
                    clip: true
                    currentIndex: -1
                    ScrollBar.vertical: FScrollBar { }
                    delegate: Rectangle {
                        id: row
                        required property int index
                        required property string name
                        required property string path
                        required property string pages
                        required property string range
                        required property string size
                        required property string status
                        required property bool problem
                        required property string thumb
                        required property bool editable
                        required property bool needsPassword
                        objectName: "merge-row-" + index
                        width: list.width - 8; height: 58; radius: Theme.radiusSmall
                        color: list.currentIndex === index ? Theme.accentSoft : (rowHover.hovered ? Theme.hover : Theme.surface)
                        border.width: problem ? 1 : 0; border.color: Theme.warning
                        HoverHandler { id: rowHover }
                        TapHandler { onTapped: list.currentIndex = row.index }
                        property int applied: 0
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 4; anchors.rightMargin: Theme.s2; spacing: Theme.s2
                            Item {
                                Layout.preferredWidth: 22; Layout.fillHeight: true
                                Icon { anchors.centerIn: parent; name: "menu"; size: 14; color: Theme.textMuted }
                                HoverHandler { cursorShape: Qt.SizeVerCursor }
                                DragHandler {
                                    target: null; yAxis.enabled: true; xAxis.enabled: false
                                    onActiveChanged: if (active) { row.applied = 0; list.currentIndex = row.index }
                                    onActiveTranslationChanged: {
                                        var step = Math.round(activeTranslation.y / (row.height + list.spacing)) - row.applied
                                        if (step === 0) return
                                        var to = Math.max(0, Math.min(list.count - 1, row.index + step))
                                        if (to !== row.index) { row.applied += to - row.index; var f = row.index; list.currentIndex = to; root.controller.moveRow(f, to) }
                                    }
                                }
                            }
                            Rectangle {
                                Layout.preferredWidth: 38; Layout.preferredHeight: 48; color: Theme.surfaceAlt; radius: 3; border.width: 1; border.color: Theme.border
                                Image { anchors.fill: parent; anchors.margins: 1; source: row.thumb; fillMode: Image.PreserveAspectFit; visible: row.thumb !== ""; cache: false }
                                Icon { anchors.centerIn: parent; visible: row.thumb === ""; name: "file-text"; size: 16; color: Theme.textDisabled }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true; spacing: 0
                                Text { Layout.fillWidth: true; text: row.name; elide: Text.ElideMiddle; color: Theme.text; font.pixelSize: Theme.fontSize; font.weight: Font.Medium }
                                Text { Layout.fillWidth: true; elide: Text.ElideRight; font.pixelSize: Theme.fontSmall
                                    text: row.status !== "" ? row.status : (row.pages !== "" ? qsTr("%1 page(s)").arg(row.pages) + "  ·  " + row.size : "")
                                    color: row.problem ? Theme.warning : Theme.textMuted }
                            }
                            FTextField {
                                visible: root.wide && row.editable
                                Layout.preferredWidth: 130; implicitHeight: 28
                                objectName: "merge-range-" + row.index
                                placeholderText: qsTr("All pages")
                                text: row.range
                                Accessible.name: qsTr("Page range")
                                onEditingFinished: if (text !== row.range) root.controller.setRowRange(row.index, text)
                            }
                            FButton { visible: row.needsPassword; text: qsTr("Password…"); outlined: true; implicitHeight: 28; onClicked: root.controller.askPassword(row.index) }
                            FButton { iconName: "x"; text: qsTr("Remove"); showText: false; tip: qsTr("Remove from the list"); implicitHeight: 28; implicitWidth: 28; iconSize: 14
                                objectName: "merge-remove-" + row.index; onClicked: root.controller.removeRow(row.index) }
                        }
                    }
                }
                FEmpty {
                    anchors.centerIn: parent; width: parent.width - 40
                    visible: list.count === 0
                    icon: "files"; text: qsTr("No files yet"); hint: qsTr("Add files, drop them here, or add a folder.")
                }
                DropArea { id: drop; anchors.fill: parent; keys: ["text/uri-list"]; onDropped: (d) => { if (d.hasUrls) root.controller.addUrls(d.urls) } }
            }
            // actions
            ColumnLayout {
                Layout.alignment: Qt.AlignTop; Layout.fillWidth: false; spacing: Theme.s1
                Layout.preferredWidth: root.wide ? 140 : 44
                FButton { objectName: "merge-add"; text: qsTr("Add files…"); iconName: "plus"; showText: root.wide; tip: qsTr("Add files"); Layout.fillWidth: true; outlined: true
                    onClicked: { var f = root.controller.pickFiles(root.imagesOnly ? qsTr("Add pictures") : qsTr("Add files"),
                        root.imagesOnly ? qsTr("Pictures (*.jpg *.jpeg *.png *.webp *.tif *.tiff)") : qsTr("PDF documents and pictures (*.pdf *.jpg *.jpeg *.png *.webp *.tif *.tiff);;PDF documents (*.pdf);;All files (*)")); root.controller.addFiles(f) } }
                FButton { objectName: "merge-add-folder"; text: qsTr("Add folder…"); iconName: "folder-open"; showText: root.wide; tip: qsTr("Add every file of a folder"); Layout.fillWidth: true; outlined: true
                    onClicked: { var d = root.controller.pickFolder(qsTr("Add folder")); if (d !== "") root.controller.addFiles([d]) } }
                FButton { text: qsTr("Move up"); iconName: "arrow-up"; showText: root.wide; tip: qsTr("Move up"); Layout.fillWidth: true; enabled: list.currentIndex > 0 && !root.controller.busy
                    onClicked: { var i = list.currentIndex; root.controller.moveRow(i, i - 1); list.currentIndex = i - 1 } }
                FButton { text: qsTr("Move down"); iconName: "arrow-down"; showText: root.wide; tip: qsTr("Move down"); Layout.fillWidth: true; enabled: list.currentIndex >= 0 && list.currentIndex < list.count - 1
                    onClicked: { var i = list.currentIndex; root.controller.moveRow(i, i + 1); list.currentIndex = i + 1 } }
                FButton { text: qsTr("Sort by name"); iconName: "chevrons-up-down"; showText: root.wide; tip: qsTr("Sort by name"); Layout.fillWidth: true; enabled: list.count > 1; onClicked: root.controller.sortRows(false) }
                FButton { text: qsTr("Sort by date"); iconName: "chevrons-up-down"; showText: root.wide; tip: qsTr("Sort by date"); Layout.fillWidth: true; enabled: list.count > 1; onClicked: root.controller.sortRows(true) }
            }
        }

        // options
        RowLayout {
            Layout.fillWidth: true; spacing: Theme.s5
            visible: !root.imagesOnly
            ColumnLayout {
                spacing: 0
                FCheckBox { objectName: "merge-bookmarks"; text: qsTr("Add a bookmark for each file"); checked: root.controller ? root.controller.bookmarks : true; onToggled: root.controller.bookmarks = checked }
                FCheckBox { objectName: "merge-forms"; text: qsTr("Keep form fields (rename duplicates)"); checked: root.controller ? root.controller.keepForms : true; onToggled: root.controller.keepForms = checked }
                FCheckBox { objectName: "merge-unify"; text: qsTr("Make all pages the size of the first page"); checked: root.controller ? root.controller.unify : false; onToggled: root.controller.unify = checked }
            }
        }
        FSection {
            visible: root.controller && root.controller.showPictureOptions
            title: qsTr("Pictures")
            GridLayout {
                columns: root.wide ? 4 : 2; columnSpacing: Theme.s3; rowSpacing: Theme.s2; Layout.fillWidth: true
                FField { label: qsTr("Page size")
                    FComboBox { Layout.fillWidth: true; model: ["A4", qsTr("Letter"), "A3", "A5", qsTr("Legal"), qsTr("Same as the picture")]; currentIndex: root.controller ? root.controller.pageSize : 1
                        onActivated: root.controller.pageSize = currentIndex } }
                FField { label: qsTr("Orientation")
                    FComboBox { Layout.fillWidth: true; model: [qsTr("Automatic"), qsTr("Portrait"), qsTr("Landscape")]; currentIndex: root.controller ? root.controller.orientation : 0
                        onActivated: root.controller.orientation = currentIndex } }
                FField { label: qsTr("Placement")
                    FComboBox { Layout.fillWidth: true; model: [qsTr("Fit the whole picture"), qsTr("Fill the page (crop)"), qsTr("Original size")]; currentIndex: root.controller ? root.controller.fit : 0
                        onActivated: root.controller.fit = currentIndex } }
                FField { label: qsTr("Margins")
                    FComboBox { Layout.fillWidth: true; model: [qsTr("No margin"), qsTr("Small margin"), qsTr("Normal margin"), qsTr("Large margin")]; currentIndex: root.controller ? root.controller.margin : 2
                        onActivated: root.controller.margin = currentIndex } }
            }
        }
        Text { objectName: "merge-summary"; Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: Theme.fontSmall
            text: root.controller ? root.controller.summary : ""
            color: root.controller && root.controller.problemRows > 0 ? Theme.warning : Theme.textMuted }
    }
}
