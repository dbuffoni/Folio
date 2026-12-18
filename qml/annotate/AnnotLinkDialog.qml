import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

FDialog {
    id: root
    property int pageCount: 1
    property int targetPage: 1
    title: qsTr("Create link")
    acceptText: qsTr("Create")
    dialogWidth: 420
    acceptEnabled: web.checked ? urlField.text.trim() !== "" : true
    result: ({ kind: web.checked ? "url" : "page", uri: urlField.text, page: pageSpin.value })
    onOpened: urlField.forceActiveFocus()

    FRadioButton { id: web; objectName: "annot-link-web"; text: qsTr("Web address"); checked: true }
    FTextField {
        id: urlField
        objectName: "annot-link-url"
        Layout.fillWidth: true
        placeholderText: "https://"
        onTextEdited: web.checked = true
        onAccepted: if (root.acceptEnabled) root.accept()
    }
    FRadioButton { id: pg; objectName: "annot-link-page"; text: qsTr("Page in this document"); checked: false }
    FSpinBox {
        id: pageSpin
        objectName: "annot-link-pagespin"
        from: 1; to: root.pageCount; value: root.targetPage
        onValueModified: pg.checked = true
    }
}
