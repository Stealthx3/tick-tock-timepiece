// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The tray peek (maintainer decision 39, 2026-11-30; the exception to rule
// 4.20): behind a full-screen app, a tray app set to show in full screen
// that needs attention shows only its icon, at its usual spot in the band,
// above the full-screen app. When its attention ends it fades. The host puts
// this item on an overlay-layer surface the size of the screen, whose input
// region is `rects`. A click on an icon activates its app, as in the band.
//
// PLACEHOLDER LOOK: the icon with an amber dot, as in the band; the fade
// time is the bead's fold back (760 ms at the default half-speed look).

import QtQuick

Item {
    id: peek

    /// The Timepiece item: peekItems, tray, motionScale.
    required property var timepiece
    readonly property int fadeMs: 760 * timepiece.motionScale

    /// Something is showing or still fading.
    readonly property bool active: shown.count > 0
    /// The icons' rectangles, for the surface's input region.
    property var rects: []
    /// The ids showing (tests).
    property var ids: []

    ListModel { id: shown }

    function sync() {
        const want = timepiece.peekItems
        const wanted = {}
        for (const p of want) wanted[p.id] = p
        for (let i = shown.count - 1; i >= 0; --i) {
            const e = shown.get(i)
            if (wanted[e.itemId]) {
                const p = wanted[e.itemId]
                shown.set(i, { leaving: false, icon: p.icon, glyph: p.glyph, rx: p.rect.x, ry: p.rect.y, rw: p.rect.width, rh: p.rect.height })
                delete wanted[e.itemId]
            } else if (!e.leaving) {
                shown.setProperty(i, "leaving", true) // the attention ended: fade
            }
        }
        for (const id in wanted) {
            const p = wanted[id]
            shown.append({ itemId: id, leaving: false, icon: p.icon, glyph: p.glyph, rx: p.rect.x, ry: p.rect.y, rw: p.rect.width, rh: p.rect.height })
        }
        update()
    }
    function remove(id) {
        for (let i = 0; i < shown.count; ++i) {
            if (shown.get(i).itemId === id && shown.get(i).leaving) { shown.remove(i); break }
        }
        update()
    }
    function update() {
        const r = [], s = []
        for (let i = 0; i < shown.count; ++i) {
            const e = shown.get(i)
            r.push(Qt.rect(e.rx, e.ry, e.rw, e.rh))
            if (!e.leaving) s.push(e.itemId)
        }
        rects = r
        ids = s
    }

    Connections {
        target: peek.timepiece
        function onPeekItemsChanged() { peek.sync() }
    }
    Component.onCompleted: sync()

    SystemPalette { id: palette; colorGroup: SystemPalette.Active }

    Repeater {
        model: shown
        delegate: Item {
            id: entry
            required property string itemId
            required property bool leaving
            required property string icon
            required property string glyph
            required property real rx
            required property real ry
            required property real rw
            required property real rh
            objectName: "peek-" + itemId
            x: rx; y: ry; width: rw; height: rh
            opacity: leaving ? 0 : 1
            Behavior on opacity {
                NumberAnimation {
                    duration: peek.fadeMs
                    onRunningChanged: if (!running && entry.leaving) Qt.callLater(peek.remove, entry.itemId)
                }
            }
            onLeavingChanged: if (leaving && peek.fadeMs === 0) Qt.callLater(peek.remove, itemId)

            Rectangle { // PLACEHOLDER backing, so the icon reads over any picture
                anchors.fill: parent
                radius: width / 2
                color: palette.window
                opacity: 0.85
            }
            Image {
                id: image
                anchors.fill: parent
                anchors.margins: 4
                source: entry.icon ? "image://icon/" + entry.icon : ""
                sourceSize: Qt.size(width, height)
                visible: status === Image.Ready
            }
            Text {
                anchors.centerIn: parent
                visible: !image.visible
                text: entry.glyph
                color: palette.text
            }
            Rectangle { // the amber dot: it needs attention (rule 4.12)
                width: 7; height: 7; radius: 3.5
                anchors.right: parent.right
                anchors.top: parent.top
                color: "#f2a516"
            }
            MouseArea {
                anchors.fill: parent
                enabled: !entry.leaving
                onClicked: {
                    const t = peek.timepiece
                    if (t.tray) {
                        const g = mapToGlobal(width / 2, height / 2)
                        t.tray.activate(entry.itemId, Math.round(g.x), Math.round(g.y))
                        t.trayActivated(entry.itemId)
                    }
                }
            }
        }
    }
}
