import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Tools > Protect with password: the copy is encrypted with AES-256. Result: user (password to open), owner (optional).
FDialog {
    id: root
    objectName: "sec-password"
    title: qsTr("Protect with a password")
    acceptText: qsTr("Save copy…")
    dialogWidth: 440
    readonly property bool mismatch: again.text !== "" && again.text !== user.text
    acceptEnabled: user.text !== "" && user.text === again.text
    result: ({ user: user.text, owner: owner.text })
    onOpened: user.forceActiveFocus()

    FField { label: qsTr("Password to open"); FTextField { id: user; objectName: "pw-user"; Layout.fillWidth: true; echoMode: TextInput.Password } }
    FField {
        label: qsTr("Repeat password")
        FTextField { id: again; objectName: "pw-again"; Layout.fillWidth: true; echoMode: TextInput.Password; invalid: root.mismatch }
    }
    Text { visible: root.mismatch; text: qsTr("The passwords do not match."); color: Theme.danger; font.pixelSize: Theme.fontSmall }
    FField { label: qsTr("Owner password (optional)"); FTextField { id: owner; objectName: "pw-owner"; Layout.fillWidth: true; echoMode: TextInput.Password } }
    Text { text: qsTr("The copy is encrypted with AES-256."); color: Theme.textMuted; font.pixelSize: Theme.fontSmall; Layout.fillWidth: true; wrapMode: Text.Wrap }
}
