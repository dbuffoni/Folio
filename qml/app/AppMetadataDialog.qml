import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Tools > Document properties: editable title, author, subject, keywords, creator, producer.
FDialog {
    id: root
    objectName: "sec-metadata"
    property string docTitle
    property string author
    property string subject
    property string keywords
    property string creator
    property string producer
    title: qsTr("Document properties")
    acceptText: qsTr("Save")
    dialogWidth: 480
    result: ({ docTitle: fTitle.text, author: fAuthor.text, subject: fSubject.text, keywords: fKeywords.text, creator: fCreator.text, producer: fProducer.text })
    onOpened: fTitle.forceActiveFocus()

    FField { label: qsTr("Title"); FTextField { id: fTitle; objectName: "meta-title"; Layout.fillWidth: true; text: root.docTitle } }
    FField { label: qsTr("Author"); FTextField { id: fAuthor; objectName: "meta-author"; Layout.fillWidth: true; text: root.author } }
    FField { label: qsTr("Subject"); FTextField { id: fSubject; objectName: "meta-subject"; Layout.fillWidth: true; text: root.subject } }
    FField { label: qsTr("Keywords"); FTextField { id: fKeywords; objectName: "meta-keywords"; Layout.fillWidth: true; text: root.keywords } }
    RowLayout {
        Layout.fillWidth: true; spacing: Theme.s3
        FField { label: qsTr("Creator"); FTextField { id: fCreator; objectName: "meta-creator"; Layout.fillWidth: true; text: root.creator } }
        FField { label: qsTr("Producer"); FTextField { id: fProducer; objectName: "meta-producer"; Layout.fillWidth: true; text: root.producer } }
    }
}
