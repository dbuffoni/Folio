import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Tools > Certificates. controller: CertController (certs, trusted, keyring, importCert(), removeCert(id), untrust(fp), trustFile()).
FDialog {
    id: root
    objectName: "certs"
    title: qsTr("Certificates")
    acceptText: qsTr("Close")
    showReject: false
    dialogWidth: 560
    // the controller goes away when the dialog closes: keep the bindings quiet meanwhile
    QtObject { id: none; property var certs: []; property var trusted: []; property bool keyring: false
        function importCert() {} function removeCert(i) {} function untrust(f) {} function trustFile() {} }
    readonly property var c: controller ? controller : none

    FSection {
        title: qsTr("Your signing certificates")
        Text {
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
            text: root.c.keyring ? qsTr("Private keys are kept in your system keyring.")
                                 : qsTr("No system keyring was found. Certificates stay in memory until Folio closes; add them again next time.")
        }
        Repeater {
            model: root.c.certs
            delegate: RowLayout {
                required property var modelData
                required property int index
                Layout.fillWidth: true; spacing: Theme.s2
                Icon { name: "key-round"; size: 16; color: Theme.textMuted }
                ColumnLayout {
                    Layout.fillWidth: true; spacing: 0
                    Text { objectName: "cert-name-" + index; Layout.fillWidth: true; text: modelData.name; color: Theme.text; font.pixelSize: Theme.fontSize; elide: Text.ElideRight }
                    Text { Layout.fillWidth: true; text: modelData.detail; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                }
                FButton { objectName: "cert-remove-" + index; text: qsTr("Remove"); outlined: true; onClicked: root.c.removeCert(modelData.id) }
            }
        }
        Text { visible: root.c.certs.length === 0; text: qsTr("None yet."); color: Theme.textMuted; font.pixelSize: Theme.fontSize }
        FButton { objectName: "cert-add"; text: qsTr("Add certificate…"); outlined: true; onClicked: root.c.importCert() }
    }
    FSection {
        title: qsTr("Trusted signers")
        Text {
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
            text: qsTr("Folio does not ship a list of trusted authorities. A signature is shown as valid only when its certificate chain ends in one you trust.")
        }
        Repeater {
            model: root.c.trusted
            delegate: RowLayout {
                required property var modelData
                required property int index
                Layout.fillWidth: true; spacing: Theme.s2
                Icon { name: "shield-check"; size: 16; color: Theme.textMuted }
                ColumnLayout {
                    Layout.fillWidth: true; spacing: 0
                    Text { Layout.fillWidth: true; text: modelData.name; color: Theme.text; font.pixelSize: Theme.fontSize; elide: Text.ElideRight }
                    Text { Layout.fillWidth: true; text: modelData.detail; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                }
                FButton { objectName: "trust-remove-" + index; text: qsTr("Stop trusting"); outlined: true; onClicked: root.c.untrust(modelData.fingerprint) }
            }
        }
        Text { visible: root.c.trusted.length === 0; text: qsTr("None yet."); color: Theme.textMuted; font.pixelSize: Theme.fontSize }
        FButton { objectName: "trust-add"; text: qsTr("Trust a certificate file…"); outlined: true; onClicked: root.c.trustFile() }
    }
}
