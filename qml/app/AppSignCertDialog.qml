import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Tools > Sign with a certificate. Props: certs [{id,label}], current (cert id), pageCount, fields [names of empty signature fields],
// pictures [{id,name}], defaults {reason, location, contact, tsaUrl, timestamp, revocation, embed}, canReplace.
// Result: cert, position (0 invisible, 1..4 corners), page (0-based), field, reason, location, contact, picture, output (0 copy, 1 replace),
// timestamp, tsaUrl, revocation, embed, addCert.
FDialog {
    id: root
    objectName: "sign-cert"
    property var certs: []
    property string current: ""
    property int pageCount: 1
    property var fields: []
    property var pictures: []
    property var defaults: ({})
    property bool canReplace: true
    title: qsTr("Sign with a certificate")
    acceptText: qsTr("Sign")
    dialogWidth: 520
    acceptEnabled: addCert || certs.length > 0 && (!timestamp.checked || tsaUrl.text.trim() !== "")
    property bool addCert: false
    result: ({
        cert: certs.length ? certs[cert.currentIndex].id : "",
        position: fieldBox.currentIndex > 0 ? 0 : position.currentIndex,
        page: page.value - 1,
        field: fieldBox.currentIndex > 0 ? fields[fieldBox.currentIndex - 1] : "",
        reason: reason.text, location: place.text, contact: contact.text,
        picture: pictureBox.currentIndex > 0 ? pictures[pictureBox.currentIndex - 1].id : "",
        output: output.currentIndex, timestamp: timestamp.checked, tsaUrl: tsaUrl.text.trim(),
        revocation: revocation.checked, embed: embed.checked, addCert: addCert
    })
    footerExtra: FButton { objectName: "sign-cert-add"; text: qsTr("Add certificate…"); outlined: true; onClicked: { root.addCert = true; root.accept() } }

    // the form scrolls when the window is too short for it
    Flickable {
        id: flick
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(form.implicitHeight, Math.max(160, (root.parent ? root.parent.height : 600) - 340))
        contentWidth: width; contentHeight: form.implicitHeight
        clip: true; boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: flick.contentHeight > flick.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
        ColumnLayout {
            id: form
            width: flick.width - (flick.contentHeight > flick.height + 1 ? 12 : 0); spacing: Theme.s3
            Text {
                Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSize
                text: root.certs.length ? qsTr("This adds a certificate-based digital signature. Anyone can check later that the file was not changed.")
                                        : qsTr("No signing certificate yet. Add a .p12 or .pfx file with “Add certificate…”.")
            }
            FField {
                label: qsTr("Certificate")
                visible: root.certs.length > 0
                FComboBox {
                    id: cert; objectName: "sign-cert-cert"; Layout.fillWidth: true
                    model: root.certs.map(function (c) { return c.label })
                    Component.onCompleted: { for (var i = 0; i < root.certs.length; ++i) if (root.certs[i].id === root.current) currentIndex = i }
                }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: Theme.s3
                FField {
                    label: qsTr("Signature field")
                    FComboBox { id: fieldBox; objectName: "sign-cert-field"; Layout.fillWidth: true
                        model: [qsTr("New field")].concat(root.fields) }
                }
                FField {
                    label: qsTr("Position")
                    enabled: fieldBox.currentIndex === 0
                    FComboBox { id: position; objectName: "sign-cert-position"; Layout.fillWidth: true; currentIndex: 1
                        model: [qsTr("Invisible"), qsTr("Bottom right"), qsTr("Bottom left"), qsTr("Top right"), qsTr("Top left")] }
                }
                FField {
                    label: qsTr("Page")
                    enabled: fieldBox.currentIndex === 0 && position.currentIndex > 0
                    FSpinBox { id: page; objectName: "sign-cert-page"; Layout.fillWidth: true; from: 1; to: Math.max(1, root.pageCount); value: Math.max(1, root.pageCount) }
                }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: Theme.s3
                FField { label: qsTr("Reason"); FTextField { id: reason; objectName: "sign-cert-reason"; Layout.fillWidth: true; text: root.defaults.reason || "" } }
                FField { label: qsTr("Place"); FTextField { id: place; objectName: "sign-cert-place"; Layout.fillWidth: true; text: root.defaults.location || "" } }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: Theme.s3
                FField { label: qsTr("Contact (optional)"); FTextField { id: contact; objectName: "sign-cert-contact"; Layout.fillWidth: true; text: root.defaults.contact || "" } }
                FField {
                    label: qsTr("Picture in the box")
                    visible: root.pictures.length > 0
                    FComboBox { id: pictureBox; objectName: "sign-cert-picture"; Layout.fillWidth: true
                        model: [qsTr("None")].concat(root.pictures.map(function (p) { return p.name })) }
                }
            }
            FButton {
                id: onlineToggle; objectName: "sign-cert-online"
                text: online.visible ? qsTr("Hide online services") : qsTr("Online services (timestamp, revocation)…")
                outlined: true
                onClicked: online.visible = !online.visible
            }
            FSection {
                id: online
                visible: !!root.defaults.timestamp || !!root.defaults.revocation || !!root.defaults.embed
                title: qsTr("Online services (off by default)")
                Text {
                    Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
                    text: qsTr("Each request tells a server something. Folio asks before it contacts a server for the first time.")
                }
                FCheckBox { id: timestamp; objectName: "sign-cert-timestamp"; text: qsTr("Add a trusted timestamp"); checked: !!root.defaults.timestamp }
                FTextField {
                    id: tsaUrl; objectName: "sign-cert-tsa"; Layout.fillWidth: true; enabled: timestamp.checked
                    placeholderText: qsTr("Timestamp authority address (https://…)"); text: root.defaults.tsaUrl || ""
                    invalid: timestamp.checked && text.trim() === ""
                }
                FCheckBox { id: revocation; objectName: "sign-cert-revocation"; text: qsTr("Check that the certificate was not revoked"); checked: !!root.defaults.revocation }
                FCheckBox { id: embed; objectName: "sign-cert-embed"; text: qsTr("Store the validation data in the file (long-term validation)"); checked: !!root.defaults.embed }
            }

        }
    }
    // where the signed file goes stays outside the scrolling form: it is always visible, also in short windows
    FField {
        label: qsTr("Save")
        FComboBox { id: output; objectName: "sign-cert-output"; Layout.fillWidth: true; enabled: root.canReplace
            model: [qsTr("As a copy (name-signed.pdf)"), qsTr("Replace this file (a backup is kept)")] }
    }
}
