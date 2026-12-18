import QtQuick
import Folio.Ui

// Instantiates the dialogs C++ asks for (MainWindow::execDialog) and the progress dialog.
Item {
    id: root
    Connections {
        target: shell
        function onDialogRequested(id, url, props, controller) {
            var comp = Qt.createComponent(url)
            if (comp.status !== Component.Ready) { console.warn("dialog:", url, comp.errorString()); shell.finishDialog(id, false, ({})); return }
            var p = props
            p.dialogId = id
            if (controller) p.controller = controller
            var d = comp.createObject(root.parent, p)
            if (!d) { shell.finishDialog(id, false, ({})); return }
            d.closed.connect(function () { d.destroy(200) })
            d.open()
        }
    }
    ProgressDialog { id: progress; task: shell.progress; visible: shell.progress !== null && shell.progress !== undefined }
}
