import QtQuick
import QtQuick.Layouts

// Label above a control: FField { label: qsTr("Name"); FTextField { Layout.fillWidth: true } }
ColumnLayout {
    id: root
    property string label
    default property alias content: inner.data
    spacing: 4
    Layout.fillWidth: true
    Text { visible: root.label !== ""; text: root.label; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; Layout.fillWidth: true; elide: Text.ElideRight }
    ColumnLayout { id: inner; spacing: 0; Layout.fillWidth: true }
}
