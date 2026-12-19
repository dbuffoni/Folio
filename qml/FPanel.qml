import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Scrolling column used as the root of sidebar / inspector panels. Children are laid out vertically with margins.
Flickable {
    id: root
    property var controller
    property var page
    default property alias content: col.data
    contentWidth: width
    contentHeight: col.implicitHeight + 2 * Theme.s4
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: FScrollBar { }
    ColumnLayout {
        id: col
        x: Theme.s4; y: Theme.s3
        width: root.width - 2 * Theme.s4
        spacing: Theme.s4
    }
}
