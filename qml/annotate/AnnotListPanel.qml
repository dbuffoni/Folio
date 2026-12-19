import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Sidebar tab: every annotation of the document, filterable by type, author and page.
Item {
    id: root
    objectName: "annot-list"
    property var controller
    property var page
    readonly property bool ready: controller !== null && controller !== undefined

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.s3; anchors.rightMargin: Theme.s3; anchors.bottomMargin: Theme.s3
        spacing: Theme.s2

        FComboBox {
            id: typeBox
            objectName: "annot-filter-type"
            Layout.fillWidth: true; Layout.preferredWidth: 0
            model: root.ready ? [{ key: "", label: qsTr("All types") }].concat(root.controller.types) : []
            textRole: "label"
            currentIndex: {
                if (!root.ready) return 0
                var t = root.controller.types
                for (var i = 0; i < t.length; ++i) if (t[i].key === root.controller.typeFilter) return i + 1
                return 0
            }
            onActivated: (i) => root.controller.typeFilter = model[i].key
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            FComboBox {
                id: authorBox
                objectName: "annot-filter-author"
                Layout.fillWidth: true
                model: root.ready ? [qsTr("All authors")].concat(root.controller.authors) : []
                currentIndex: root.ready ? Math.max(0, root.controller.authors.indexOf(root.controller.authorFilter) + 1) : 0
                onActivated: (i) => root.controller.authorFilter = i === 0 ? "" : model[i]
            }
            RowLayout {
                Layout.fillWidth: true; spacing: Theme.s2
                Text { text: qsTr("Page"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
                FSpinBox {
                    objectName: "annot-filter-page"
                    implicitWidth: 104
                    from: 0; to: root.ready ? root.controller.pageCount : 1
                    value: root.ready ? root.controller.pageFilter : 0
                    textFromValue: function (v) { return v === 0 ? qsTr("Any") : String(v) }
                    valueFromText: function (t) { var n = parseInt(t.replace(/\D/g, "")); return isNaN(n) ? 0 : n }
                    validator: null
                    ToolTip.visible: hovered; ToolTip.delay: 600; ToolTip.text: qsTr("Filter by page")
                    onValueModified: root.controller.pageFilter = value
                }
            }
        }

        ListView {
            id: list
            objectName: "annot-tree"
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            model: root.ready ? root.controller : null
            boundsBehavior: Flickable.StopAtBounds
            spacing: 2
            focus: true
            ScrollBar.vertical: FScrollBar { }
            Keys.onDeletePressed: root.controller.deleteSelected()
            Keys.onPressed: (e) => {
                if (e.key === Qt.Key_A && (e.modifiers & Qt.ControlModifier)) { root.controller.selectAllListed(); e.accepted = true }
            }
            delegate: Rectangle {
                id: row
                required property int index
                required property int page
                required property string type
                required property string icon
                required property string text
                required property string author
                required property bool selected
                required property var swatch
                width: list.width - (list.ScrollBar.vertical.visible ? 10 : 0)
                height: 52
                radius: Theme.radiusSmall
                color: selected ? Theme.accentSoft : ma.containsMouse ? Theme.hover : "transparent"
                border.width: selected ? 1 : 0; border.color: Theme.accent
                Rectangle {
                    id: chip
                    x: Theme.s2; anchors.verticalCenter: parent.verticalCenter
                    width: 28; height: 28; radius: 14
                    color: row.swatch && row.swatch.a !== undefined ? Qt.rgba(row.swatch.r, row.swatch.g, row.swatch.b, 0.22) : Theme.surfaceAlt
                    Icon { anchors.centerIn: parent; name: row.icon; size: 15; color: Theme.text }
                }
                ColumnLayout {
                    anchors { left: chip.right; leftMargin: Theme.s2; right: pageTag.left; rightMargin: Theme.s2; verticalCenter: parent.verticalCenter }
                    spacing: 1
                    Text { text: row.type; color: Theme.text; font.pixelSize: Theme.fontSize; font.weight: Font.Medium; Layout.fillWidth: true; elide: Text.ElideRight }
                    Text {
                        text: row.text !== "" ? row.text : (row.author !== "" ? row.author : "")
                        visible: text !== ""
                        color: Theme.textMuted; font.pixelSize: Theme.fontSmall; Layout.fillWidth: true; elide: Text.ElideRight
                    }
                }
                Text {
                    id: pageTag
                    anchors { right: parent.right; rightMargin: Theme.s2; verticalCenter: parent.verticalCenter }
                    text: qsTr("p. %1").arg(row.page)
                    color: Theme.textMuted; font.pixelSize: Theme.fontSmall
                }
                MouseArea {
                    id: ma
                    anchors.fill: parent
                    hoverEnabled: true
                    onPressed: list.forceActiveFocus()
                    onClicked: (m) => root.controller.select(row.index, (m.modifiers & Qt.ControlModifier) ? 1 : (m.modifiers & Qt.ShiftModifier) ? 2 : 0)
                    onDoubleClicked: root.controller.activate(row.index)
                }
            }
            FEmpty {
                anchors.centerIn: parent
                width: parent.width - 2 * Theme.s4
                visible: root.ready && list.count === 0 && !root.controller.scanning
                icon: "message-square"
                text: root.controller && root.controller.total > 0 ? qsTr("No annotations match the filters") : qsTr("No annotations yet")
                hint: root.controller && root.controller.total > 0 ? "" : qsTr("Pick a tool in the toolbar and draw on the page")
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            Text {
                objectName: "annot-status"
                Layout.fillWidth: true
                text: root.ready ? (root.controller.scanning ? qsTr("Scanning…") : qsTr("%1 of %2").arg(root.controller.shown).arg(root.controller.total)) : ""
                color: Theme.textMuted; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight
            }
            FButton {
                objectName: "annot-delete-selected"
                text: qsTr("Delete selected"); iconName: "trash-2"; outlined: true; danger: true
                enabled: root.ready && root.controller.selectedCount > 0
                tip: qsTr("Delete the selected annotations (Delete)")
                onClicked: root.controller.deleteSelected()
            }
        }
    }
}
