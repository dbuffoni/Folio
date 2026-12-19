import QtQuick
import QtQuick.Layouts
import Qt.labs.qmlmodels
import Folio.Ui

// A toolbar from an ActionList. Buttons show icon + label; when the bar is too narrow labels disappear one by
// one (lowest `priority` first, rightmost first on ties); if it still does not fit the rest moves to a "More" menu.
Item {
    id: root
    property var model                      // ActionList
    property int rightReserved: 0
    property bool dense: false
    property bool bare: false               // no own background/border (embedded in the single top bar)
    property int leftPad: Theme.s3
    implicitHeight: Theme.toolbarHeight
    clip: true

    property int cut: 1000000               // first row index that moves into the overflow menu
    property var hideLabels: ({})
    property bool relayoutPending: false
    function relayout() { if (!relayoutPending) { relayoutPending = true; Qt.callLater(doLayout) } }
    function doLayout() {
        relayoutPending = false
        var n = rep.count
        if (n === 0) { cut = 1000000; hideLabels = ({}); return }
        var full = [], compact = [], prio = [], pos = []
        var hidden = ({})
        var avail = root.width - leftPad - Theme.s3 - rightReserved
        for (var i = 0; i < n; ++i) {
            var it = rep.itemAt(i)
            if (!it) { relayoutPending = true; Qt.callLater(doLayout); return }
            full.push(it.fullWidth); compact.push(it.compactWidth); prio.push(it.priority); pos.push(i)
        }
        function total() { var t = 0, shown = 0; for (var j = 0; j < n; ++j) { if (!rep.itemAt(j).wanted) continue; t += (hidden[j] ? compact[j] : full[j]) + 2; shown++ } return t }
        var order = pos.slice().sort(function (a, b) { return prio[a] !== prio[b] ? prio[a] - prio[b] : b - a })
        for (var k = 0; k < order.length && total() > avail; ++k) hidden[order[k]] = true
        var newCut = 1000000
        if (total() > avail) {
            // overflow: keep as many leading items as fit next to the More button
            var t = 0
            newCut = n
            for (var m = 0; m < n; ++m) {
                if (!rep.itemAt(m).wanted) continue
                t += compact[m] + 2
                if (t > avail - 44) { newCut = m; break }
            }
        }
        hideLabels = hidden
        cut = newCut
    }
    onWidthChanged: relayout()
    onModelChanged: relayout()
    Connections { target: root.model; function onCountChanged() { root.relayout() } function onDataChanged() { root.relayout() } }

    Rectangle { visible: !root.bare; anchors.fill: parent; color: Theme.surface }
    Rectangle { visible: !root.bare; anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }

    Row {
        id: row
        x: root.leftPad
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Repeater {
            id: rep
            model: root.model
            delegate: DelegateChooser {
                role: "kind"
                DelegateChoice {
                    roleValue: "separator"
                    delegate: Item {
                        property real fullWidth: 13; property real compactWidth: 13; property int priority: 99
                        property bool wanted: true
                        visible: index < root.cut
                        width: visible ? 13 : 0; height: 24
                        Rectangle { anchors.centerIn: parent; width: 1; height: 20; color: Theme.border }
                    }
                }
                DelegateChoice {
                    roleValue: "custom"
                    delegate: Loader {
                        id: cl
                        property real fullWidth: item ? item.implicitWidth : 0
                        property real compactWidth: fullWidth
                        property int priority: 99
                        property bool wanted: true
                        visible: index < root.cut
                        source: model.url
                        onLoaded: { if ("controller" in item) item.controller = model.controller; root.relayout() }
                        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    }
                }
                DelegateChoice {
                    roleValue: "menu"
                    delegate: ActionButton {
                        id: mb
                        text: model.label; iconName: model.icon; hasMenu: true; enabled: model.enabled
                        priority: model.priority
                        showText: !root.hideLabels[index] && !model.iconOnly
                        tip: model.text
                        visible: index < root.cut && model.itemVisible
                        wanted: model.itemVisible
                        onClicked: dd.popupAt(mb)
                        ActionMenu { id: dd; model: submenu }
                    }
                }
                DelegateChoice {
                    roleValue: "action"
                    delegate: ActionButton {
                        text: model.label; iconName: model.icon; checkable: model.checkable; checked: model.checked
                        enabled: model.enabled; primary: model.primary
                        priority: model.priority
                        showText: !root.hideLabels[index] && !model.iconOnly
                        tip: model.tip
                        visible: index < root.cut && model.itemVisible
                        wanted: model.itemVisible
                        onClicked: model.action.trigger()
                    }
                }
            }
        }
        ActionButton {
            id: more
            visible: root.cut < 1000000
            iconName: "ellipsis"; text: qsTr("More"); showText: false; tip: qsTr("More")
            onClicked: overflow.popupAt(more)
            ActionMenu { id: overflow; model: root.model; fromRow: root.cut }
        }
    }
}
