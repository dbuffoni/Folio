import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Scrollable body for tall dialogs: grows with its content up to the window height.
Flickable {
    id: root
    default property alias content: col.data
    property int reserve: 190                     // title + buttons + margins
    Layout.fillWidth: true
    Layout.preferredHeight: Math.max(160, Math.min(col.implicitHeight, (Window.height > 0 ? Window.height : 600) - reserve))
    contentWidth: width
    contentHeight: col.implicitHeight
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { policy: root.contentHeight > root.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
    ColumnLayout { id: col; width: root.width - (root.contentHeight > root.height + 1 ? 12 : 0); spacing: Theme.s3 }
}
