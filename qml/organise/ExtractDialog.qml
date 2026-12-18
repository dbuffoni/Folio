import QtQuick
import QtQuick.Layouts
import Folio.Ui

FDialog {
    id: root
    title: qsTr("Extract pages")
    acceptText: qsTr("Extract")
    property int count: 0
    result: ({ toNewTab: tab.checked, remove: remove.checked })
    Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: Theme.fontSize
        text: qsTr("Extract %n selected page(s) into a new document.", "", root.count) }
    FRadioButton { id: tab; objectName: "extract-tab"; text: qsTr("Open in a new tab"); checked: true }
    FRadioButton { id: file; objectName: "extract-file"; text: qsTr("Save as a file…") }
    FCheckBox { id: remove; objectName: "extract-remove"; text: qsTr("Remove the pages from this document") }
}
