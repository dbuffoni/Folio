import QtQuick
import QtQuick.Controls

ComboBox {
    id: root
    implicitHeight: Theme.controlHeight
    implicitWidth: 160
    font.pixelSize: Theme.fontSize
    delegate: ItemDelegate {
        width: root.width; height: 32
        highlighted: root.highlightedIndex === index
        contentItem: Text { text: root.textAt(index); color: Theme.text; font: root.font; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
        background: Rectangle { radius: Theme.radiusSmall; color: highlighted ? Theme.hover : "transparent"; anchors.fill: parent; anchors.margins: 2 }
    }
    indicator: Icon { x: root.width - width - 10; y: (root.height - height) / 2; name: "chevron-down"; size: 14; color: Theme.textMuted }
    contentItem: Text {
        leftPadding: 10; rightPadding: 30
        text: root.displayText; font: root.font; color: root.enabled ? Theme.text : Theme.textDisabled
        verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
    }
    background: Rectangle {
        radius: Theme.radiusSmall; color: Theme.surface
        border.width: 1; border.color: root.activeFocus || root.popup.visible ? Theme.accent : Theme.border
    }
    popup: Popup {
        y: root.height + 4; width: root.width; padding: 4
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 320)
        contentItem: ListView { clip: true; implicitHeight: contentHeight; model: root.popup.visible ? root.delegateModel : null; currentIndex: root.highlightedIndex; ScrollBar.vertical: FScrollBar { } }
        background: Rectangle { radius: Theme.radius; color: Theme.surface; border.width: 1; border.color: Theme.border }
    }
}
