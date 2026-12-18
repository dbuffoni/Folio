import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Tools > Remove hidden data. Props: items [{flag, text, checked}], any. Result: flags (bit set of the ticked items).
FDialog {
    id: root
    objectName: "sec-hidden"
    property var items: []
    property bool any: items.length > 0
    property var flagsChecked: ({})
    title: qsTr("Remove hidden data")
    acceptText: qsTr("Remove")
    rejectText: any ? qsTr("Cancel") : qsTr("Close")
    dangerAccept: true
    dialogWidth: 480
    acceptEnabled: any && flagsOf() !== 0
    result: ({ flags: flagsOf() })
    function flagsOf() { var f = 0; for (var i = 0; i < items.length; ++i) if (flagsChecked[items[i].flag] === undefined ? items[i].checked : flagsChecked[items[i].flag]) f |= items[i].flag; return f }

    Text {
        Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: Theme.fontSize
        text: root.any ? qsTr("This document contains the following hidden data. Tick what to remove.") : qsTr("No hidden data was found.")
    }
    Repeater {
        model: root.items
        delegate: FCheckBox {
            required property var modelData
            objectName: "hidden-" + modelData.flag
            Layout.fillWidth: true
            text: modelData.text
            checked: modelData.checked
            onToggled: { var m = Object.assign({}, root.flagsChecked); m[modelData.flag] = checked; root.flagsChecked = m }
        }
    }
}
