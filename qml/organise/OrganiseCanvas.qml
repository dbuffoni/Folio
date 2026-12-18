import QtQuick
import QtQuick.Controls
import Folio.Ui

// The Organise page: a virtualised thumbnail grid with multi-selection, rubber band, drag & drop reordering,
// keyboard navigation and a context menu. The controller (C++ OrganiseGrid) owns the model and every document operation.
FocusScope {
    id: root
    objectName: "organise-canvas"
    property var controller
    property var page

    readonly property int pad: 10
    readonly property int margin: 14
    readonly property int labelH: 26
    readonly property int count: controller ? controller.pageCount : 0
    readonly property int thumb: controller ? controller.thumbSize : 150
    readonly property real aspect: controller ? controller.boxAspect : 1.414
    readonly property int cellW: thumb + 2 * pad
    readonly property int boxH: Math.round(thumb * aspect)
    readonly property int cellH: boxH + labelH + 2 * pad
    readonly property int cols: Math.max(1, Math.floor((width - 2 * margin) / cellW))
    readonly property int leftOff: margin + Math.max(0, Math.floor((width - 2 * margin - cols * cellW) / 2))
    property int hoverPage: -1
    property int dropIndex: -1
    property string dragState: "none"       // none | pending | items | rubber
    readonly property bool dragging: dragState === "items"
    property int lastCellH: cellH
    property int lastCols: cols
    property point cursor: Qt.point(0, 0)   // canvas coordinates while dragging

    // ---- geometry (canvas coordinates in, page indices out) ----
    function pageAt(x, y) {
        var cx = x - gv.x, cy = y + gv.contentY
        if (cx < 0 || cy < 0) return -1
        var col = Math.floor(cx / cellW), row = Math.floor(cy / cellH)
        if (col >= cols) return -1
        var i = row * cols + col
        return i < count ? i : -1
    }
    function insertionIndexAt(x, y) {
        if (count === 0) return 0
        var cy = y + gv.contentY
        var row = Math.max(0, Math.min(Math.floor((count - 1) / cols), Math.floor(Math.max(0, cy) / cellH)))
        var xin = x - gv.x
        var col = Math.max(0, Math.min(cols - 1, Math.floor(Math.max(0, xin) / cellW)))
        var i = row * cols + col
        if (i >= count) return count
        var right = xin - col * cellW > cellW / 2
        return Math.min(count, i + (right ? 1 : 0))
    }
    function cellRect(i) {            // canvas coordinates
        return Qt.rect(gv.x + (i % cols) * cellW, Math.floor(i / cols) * cellH - gv.contentY, cellW, cellH)
    }
    function thumbCenter(i) {         // centre of the picture of page i, canvas coordinates
        var r = cellRect(i)
        return Qt.point(r.x + pad + thumb / 2, r.y + pad + boxH / 2)
    }
    function clampY(y) {
        var lo = gv.originY - gv.topMargin
        var hi = Math.max(lo, gv.originY + gv.contentHeight + gv.bottomMargin - gv.height)
        return Math.max(lo, Math.min(hi, y))
    }
    function scrollTo(page) {
        if (page < 0 || page >= count) return
        var top = Math.floor(page / cols) * cellH, bottom = top + cellH
        if (top - 4 < gv.contentY) gv.contentY = clampY(top - 4)
        else if (bottom + 4 > gv.contentY + gv.height) gv.contentY = clampY(bottom + 4 - gv.height)
    }
    function wantedSide() { return Math.ceil(Math.max(thumb, boxH) * Screen.devicePixelRatio / 32) * 32 }

    Rectangle { anchors.fill: parent; color: Theme.canvas }

    GridView {
        id: gv
        objectName: "organise-grid"
        x: root.leftOff
        width: root.cols * root.cellW
        height: parent.height
        topMargin: root.margin; bottomMargin: root.margin
        cellWidth: root.cellW; cellHeight: root.cellH
        interactive: false
        clip: true
        reuseItems: true
        cacheBuffer: root.cellH * 2
        model: root.controller
        boundsBehavior: Flickable.StopAtBounds
        delegate: OrganiseCell {
            canvas: root
            width: root.cellW; height: root.cellH
        }
        ScrollBar.vertical: ScrollBar {
            id: vbar
            parent: root
            anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.right: parent.right
            policy: gv.contentHeight + 2 * root.margin > gv.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            implicitWidth: 10
            contentItem: Rectangle { implicitWidth: 6; radius: 3; color: vbar.pressed ? Theme.textMuted : Theme.borderStrong; opacity: vbar.active || vbar.hovered ? 1 : 0.6 }
            background: Item { }
        }
    }

    // drop marker (reordering or files dragged in)
    Rectangle {
        id: marker
        visible: root.dropIndex >= 0 && (root.dragging || dropArea.containsDrag)
        width: 4; radius: 2; color: Theme.accent
        height: root.boxH
        property rect cr: root.dropIndex >= root.count && root.count > 0 ? root.cellRect(root.count - 1) : root.cellRect(Math.max(0, root.dropIndex))
        x: root.dropIndex >= root.count ? cr.x + cr.width - 3 : cr.x - 2
        y: cr.y + root.pad
        z: 5
    }
    // rubber band
    Rectangle {
        id: rubber
        visible: root.dragState === "rubber" && width > 2 && height > 2
        color: Theme.accentSoft; border.width: 1; border.color: Theme.accent
        z: 5
    }
    // drag ghost
    Item {
        id: ghost
        visible: root.dragging
        x: root.cursor.x; y: root.cursor.y
        z: 20
        opacity: 0.85
        Repeater {
            model: root.controller ? Math.min(3, root.controller.selectionCount) : 0
            delegate: Rectangle {
                required property int index
                x: -22 + (2 - index) * 7; y: -30 + (2 - index) * 7
                width: 44; height: 58; radius: 3
                color: Theme.surface; border.width: 1; border.color: Theme.borderStrong
                z: -index
            }
        }
        Rectangle {
            visible: root.controller && root.controller.selectionCount > 1
            x: 14; y: -44; width: Math.max(22, badgeText.implicitWidth + 12); height: 22; radius: 11; color: Theme.accent
            Text { id: badgeText; anchors.centerIn: parent; text: root.controller ? root.controller.selectionCount : ""; color: Theme.accentText; font.pixelSize: Theme.fontSmall; font.weight: Font.DemiBold }
        }
    }

    // ---- pointer ----
    property real pressX: 0
    property real pressY: 0
    property int pressPage: -1
    property point rubberOrigin: Qt.point(0, 0)      // content coordinates
    property real mouseY: 0

    function updateRubber() {
        var ox = rubberOrigin.x, oy = rubberOrigin.y
        var cxn = cursor.x - gv.x, cyn = cursor.y + gv.contentY
        var x0 = Math.min(ox, cxn), x1 = Math.max(ox, cxn), y0 = Math.min(oy, cyn), y1 = Math.max(oy, cyn)
        rubber.x = x0 + gv.x; rubber.y = y0 - gv.contentY; rubber.width = x1 - x0; rubber.height = y1 - y0
        var pages = []
        var r0 = Math.max(0, Math.floor(y0 / cellH)), r1 = Math.floor(y1 / cellH)
        for (var row = r0; row <= r1; ++row) for (var col = 0; col < cols; ++col) {
            var i = row * cols + col
            if (i >= count) break
            var tx = col * cellW + pad, ty = row * cellH + pad
            if (tx < x1 && tx + thumb > x0 && ty < y1 && ty + boxH > y0) pages.push(i)
        }
        controller.rubberSelect(pages)
    }
    Timer {
        id: autoScroll
        interval: 30; repeat: true
        running: (root.dragState === "items" || root.dragState === "rubber") && (root.cursor.y < 36 || root.cursor.y > root.height - 36)
        onTriggered: {
            var y = root.cursor.y, h = root.height
            var dy = y < 36 ? -(36 - y) / 2 - 6 : (y - (h - 36)) / 2 + 6
            gv.contentY = root.clampY(gv.contentY + dy)
            if (root.dragState === "items") root.dropIndex = root.insertionIndexAt(root.cursor.x, root.cursor.y)
            else root.updateRubber()
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: true
        preventStealing: true
        onPressed: (m) => {
            root.forceActiveFocus()
            if (!root.controller) return
            root.controller.inputEvent("mouse")
            root.cursor = Qt.point(m.x, m.y)
            var p = root.pageAt(m.x, m.y)
            if (m.button === Qt.RightButton) { root.controller.showContextMenu(p, m.x, m.y); return }
            root.pressX = m.x; root.pressY = m.y; root.pressPage = p
            if (p >= 0) {
                root.controller.press(p, m.modifiers)
                root.dragState = "pending"
            } else {
                root.controller.startRubber((m.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) !== 0)
                root.rubberOrigin = Qt.point(m.x - gv.x, m.y + gv.contentY)
                root.dragState = "rubber"
                root.updateRubber()
            }
        }
        onPositionChanged: (m) => {
            root.cursor = Qt.point(m.x, m.y)
            if (!pressed) { root.hoverPage = root.pageAt(m.x, m.y); return }
            if (!root.controller) return
            root.controller.inputEvent("mouse")
            if (root.dragState === "pending" && Math.abs(m.x - root.pressX) + Math.abs(m.y - root.pressY) >= Qt.styleHints.startDragDistance) {
                if (!root.controller.isSelected(root.pressPage)) root.controller.press(root.pressPage, 0)
                root.dragState = "items"
            }
            if (root.dragState === "items") root.dropIndex = root.insertionIndexAt(m.x, m.y)
            else if (root.dragState === "rubber") root.updateRubber()
        }
        onExited: root.hoverPage = -1
        onReleased: (m) => {
            if (m.button !== Qt.LeftButton || !root.controller) return
            root.controller.inputEvent("mouse")
            var st = root.dragState
            root.dragState = "none"
            if (st === "items") {
                var to = root.insertionIndexAt(m.x, m.y)
                root.dropIndex = -1
                root.controller.moveSelection(to)
            } else if (st === "pending") {
                root.controller.clickRelease(root.pressPage, m.modifiers)
            }
            root.dropIndex = -1
        }
        onCanceled: { root.dragState = "none"; root.dropIndex = -1 }
        onDoubleClicked: (m) => { var p = root.pageAt(m.x, m.y); if (p >= 0 && root.controller) root.controller.activate(p) }
        onWheel: (w) => {
            if (!root.controller) return
            if (w.modifiers & Qt.ControlModifier) {
                root.controller.thumbSize = root.controller.thumbSize + (w.angleDelta.y > 0 ? 20 : -20)
            } else {
                var dy = w.pixelDelta.y !== 0 ? -w.pixelDelta.y : -w.angleDelta.y * 0.6
                gv.contentY = root.clampY(gv.contentY + dy)
                root.controller.inputEvent("scroll")
            }
            w.accepted = true
        }
    }

    DropArea {
        id: dropArea
        anchors.fill: parent
        keys: ["text/uri-list"]
        onPositionChanged: (d) => root.dropIndex = root.insertionIndexAt(d.x, d.y)
        onEntered: (d) => root.dropIndex = root.insertionIndexAt(d.x, d.y)
        onExited: if (!root.dragging) root.dropIndex = -1
        onDropped: (d) => {
            var at = root.insertionIndexAt(d.x, d.y)
            root.dropIndex = -1
            if (d.hasUrls && root.controller) root.controller.dropFiles(d.urls, at)
        }
    }

    // ---- keyboard ----
    function ownKey(e) {
        var ctrl = (e.modifiers & Qt.ControlModifier) !== 0, alt = (e.modifiers & Qt.AltModifier) !== 0
        if (ctrl && (e.key === Qt.Key_A || e.key === Qt.Key_D)) return true
        if (!ctrl && !alt && (e.key === Qt.Key_R || e.key === Qt.Key_Delete || e.key === Qt.Key_Backspace || e.key === Qt.Key_Escape)) return true
        if (alt && !ctrl && (e.key === Qt.Key_Left || e.key === Qt.Key_Right || e.key === Qt.Key_Up || e.key === Qt.Key_Down)) return true
        return false
    }
    Keys.onShortcutOverride: (e) => { if (ownKey(e)) e.accepted = true }
    Keys.onPressed: (e) => {
        var c = root.controller
        if (!c || root.count === 0) return
        var ctrl = (e.modifiers & Qt.ControlModifier) !== 0, alt = (e.modifiers & Qt.AltModifier) !== 0, shift = (e.modifiers & Qt.ShiftModifier) !== 0
        c.inputEvent("key")
        e.accepted = true
        if (alt && !ctrl) {
            var d = 0
            if (e.key === Qt.Key_Left) d = -1; else if (e.key === Qt.Key_Right) d = 1
            else if (e.key === Qt.Key_Up) d = -cols; else if (e.key === Qt.Key_Down) d = cols
            if (d !== 0) { c.moveSelectionBy(d); return }
        }
        var cur = c.current, target = -1
        switch (e.key) {
        case Qt.Key_Left: target = cur - 1; break
        case Qt.Key_Right: target = cur + 1; break
        case Qt.Key_Up: target = cur - cols; break
        case Qt.Key_Down: target = cur + cols; break
        case Qt.Key_Home: target = 0; break
        case Qt.Key_End: target = count - 1; break
        case Qt.Key_PageUp: target = cur - cols * Math.max(1, Math.floor(height / cellH)); break
        case Qt.Key_PageDown: target = cur + cols * Math.max(1, Math.floor(height / cellH)); break
        }
        if (target !== -1 || e.key === Qt.Key_Left || e.key === Qt.Key_Up) {
            c.moveCurrent(target, shift, ctrl && !shift)
            return
        }
        if (e.key === Qt.Key_Right || e.key === Qt.Key_Down || e.key === Qt.Key_End || e.key === Qt.Key_PageDown) return
        if (ctrl && e.key === Qt.Key_A) c.selectAll()
        else if (e.key === Qt.Key_Escape) c.selectNone()
        else if (e.key === Qt.Key_Space) c.toggleCurrent()
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) c.activate(c.current)
        else if (e.key === Qt.Key_Delete || e.key === Qt.Key_Backspace) c.deleteSelection()
        else if (ctrl && e.key === Qt.Key_D) c.duplicateSelection()
        else if (!ctrl && !alt && e.key === Qt.Key_R) c.rotateSelection(shift ? -90 : 90)
        else if (e.key === Qt.Key_Menu) { var r = cellRect(c.current); c.showContextMenu(-1, r.x + r.width / 2, r.y + r.height / 2) }
        else e.accepted = false
    }

    ActionMenu {
        id: ctxMenu
        objectName: "organise-context-menu"
        model: root.controller ? root.controller.contextMenu : null
        onClosed: root.forceActiveFocus()
    }

    Connections {
        target: root.controller
        ignoreUnknownSignals: true
        function onContextMenuRequested(x, y) { ctxMenu.popupXY(x, y, root) }
        function onScrollToRequested(page) { Qt.callLater(root.scrollTo, page) }
        function onFocusRequested() { root.forceActiveFocus() }
        function onThumbSizeChanged() {
            // keep the row at the top of the viewport
            var topItem = Math.floor(Math.max(0, gv.contentY) / root.lastCellH) * root.lastCols
            Qt.callLater(function () { gv.contentY = root.clampY(Math.floor(topItem / root.cols) * root.cellH - (gv.contentY < 0 ? root.margin : 0)); root.lastCellH = root.cellH; root.lastCols = root.cols })
        }
        function onModelAboutToBeReset() { root.savedY = gv.contentY }
        function onModelReset() { gv.contentY = root.clampY(root.savedY) }
    }
    property real savedY: 0
    onColsChanged: { lastCols = cols }
    Component.onCompleted: { forceActiveFocus(); if (controller) scrollTo(page ? page.view.currentPage : 0) }
}
