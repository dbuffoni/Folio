import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Tools > AI settings. Props: baseUrl, model, includeImage. controller: AiSettingsController (test(), testResult, testing, testOk, hasKey, removeKey()).
// Result: baseUrl, model, key (empty = keep the stored one), includeImage.
FDialog {
    id: root
    objectName: "ai-settings"
    property string baseUrl: ""
    property string model: ""
    property bool includeImage: false
    title: qsTr("AI settings")
    acceptText: qsTr("Save")
    dialogWidth: 520
    result: ({ baseUrl: url.text, model: modelField.text, key: key.text, includeImage: image.checked })
    readonly property var c: controller ? controller : none
    QtObject { id: none; property string testResult: ""; property bool testing: false; property bool testOk: false; property bool hasKey: false
        function test(a, b, k) {} function removeKey() {} }
    readonly property bool isLocal: /^https?:\/\/(localhost|127\.0\.0\.1|\[::1\])([:\/]|$)/i.test(url.text.trim())
    readonly property var presets: [
        { name: "OpenAI", url: "https://api.openai.com/v1" },
        { name: "Ollama (this computer)", url: "http://localhost:11434/v1" },
        { name: "LM Studio (this computer)", url: "http://localhost:1234/v1" },
        { name: "llama.cpp server (this computer)", url: "http://localhost:8080/v1" },
        { name: qsTr("Other"), url: "" }
    ]

    Text {
        Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSize
        text: qsTr("Smart Fill asks an AI model which of your profile entries belongs in each field. Only the field labels and the names of your profile entries are sent, not their values. It stays off until you set it up here.")
    }
    FField {
        label: qsTr("Service")
        FComboBox {
            id: preset; objectName: "ai-preset"; Layout.fillWidth: true
            model: root.presets.map(function (p) { return p.name })
            currentIndex: { for (var i = 0; i < root.presets.length - 1; ++i) if (root.presets[i].url === root.baseUrl) return i; return root.presets.length - 1 }
            onActivated: if (root.presets[currentIndex].url !== "") url.text = root.presets[currentIndex].url
        }
    }
    FField { label: qsTr("Address"); FTextField { id: url; objectName: "ai-url"; Layout.fillWidth: true; text: root.baseUrl; placeholderText: "https://api.openai.com/v1" } }
    FField { label: qsTr("Model"); FTextField { id: modelField; objectName: "ai-model"; Layout.fillWidth: true; text: root.model; placeholderText: qsTr("e.g. gpt-4o-mini, llama3.1") } }
    FField {
        label: root.isLocal ? qsTr("Key (not needed for a server on this computer)") : qsTr("Key")
        RowLayout {
            Layout.fillWidth: true; spacing: Theme.s2
            FTextField { id: key; objectName: "ai-key"; Layout.fillWidth: true; echoMode: TextInput.Password
                placeholderText: root.c.hasKey ? qsTr("A key is stored. Type to replace it.") : qsTr("Paste the key here") }
            FButton { objectName: "ai-key-remove"; visible: root.c.hasKey; text: qsTr("Remove"); outlined: true; onClicked: root.c.removeKey() }
        }
        Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
               text: qsTr("The key is kept in your system keyring, never in a file.") }
    }
    Text {
        objectName: "ai-local-badge"
        visible: root.isLocal
        Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.success; font.pixelSize: Theme.fontSmall
        text: qsTr("Local: your data stays on this computer.")
    }
    Text {
        visible: !root.isLocal && url.text.trim() !== "" && url.text.trim().indexOf("https://") !== 0
        Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.danger; font.pixelSize: Theme.fontSmall
        text: qsTr("A server that is not on this computer must use https.")
    }
    FCheckBox { id: image; Layout.fillWidth: true; objectName: "ai-image"; text: qsTr("Send the page image for scans and flat forms (needs a model that reads images)"); checked: root.includeImage }
    RowLayout {
        Layout.fillWidth: true; spacing: Theme.s3
        FButton { objectName: "ai-test"; text: qsTr("Test connection"); outlined: true; enabled: !root.c.testing; onClicked: root.c.test(url.text, modelField.text, key.text) }
        Text {
            objectName: "ai-test-result"
            Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: Theme.fontSmall
            color: root.c.testOk ? Theme.success : (root.c.testing ? Theme.textMuted : Theme.danger)
            text: root.c.testResult
        }
    }
}
