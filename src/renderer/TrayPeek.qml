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
// The look is plate p. 103's (rule 4.20, artbook 5.13; final): the icon on
// a small glass disc of radius 24 px (fill rgba(14,17,24,0.9), rim
// rgba(255,255,255,0.22)) with the amber attention dot (radius 6 px,
// #FFB23F). It fades in over 280 ms, and fades out once attended. The
// values stay here until tick-tock-themes exposes them.

import QtQuick
import org.ticktock.themes

Item {
    id: peek

    /// The Timepiece item: peekItems, tray, motionScale.
    required property var timepiece
    readonly property int fadeMs: 280 * timepiece.motionScale
    // Sized with The Timepiece's band icons, so it matches a zoomed band (TP-24).
    readonly property real discRadius: 24 * timepiece.drawScale
    readonly property real dotRadius: 6 * timepiece.drawScale
    // The active theme's colours (tick-tock-themes' tokens, TP-24).
    ThemePalette { id: themePalette }
    readonly property var themeColors: ActiveTheme.theme.colors

    /// Something is showing or still fading.
    readonly property bool active: shown.count > 0
    /// The discs' rectangles, for the surface's input region.
    property var rects: []
    /// The icons' usual spots in the band (the discs' centres), for the host.
    property var spots: []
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
        const r = [], sp = [], s = []
        for (let i = 0; i < shown.count; ++i) {
            const e = shown.get(i)
            const cx = e.rx + e.rw / 2, cy = e.ry + e.rh / 2
            r.push(Qt.rect(cx - discRadius, cy - discRadius, 2 * discRadius, 2 * discRadius))
            sp.push(Qt.rect(e.rx, e.ry, e.rw, e.rh))
            if (!e.leaving) s.push(e.itemId)
        }
        rects = r
        spots = sp
        ids = s
    }

    Connections {
        target: peek.timepiece
        function onPeekItemsChanged() { peek.sync() }
    }
    Component.onCompleted: sync()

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
            // The disc, centred on the icon's usual spot.
            x: rx + rw / 2 - peek.discRadius; y: ry + rh / 2 - peek.discRadius
            width: 2 * peek.discRadius; height: width
            property bool appeared: false
            Component.onCompleted: appeared = true // fades in
            opacity: leaving || !appeared ? 0 : 1
            Behavior on opacity {
                NumberAnimation {
                    duration: peek.fadeMs
                    onRunningChanged: if (!running && entry.leaving) Qt.callLater(peek.remove, entry.itemId)
                }
            }
            onLeavingChanged: if (leaving && peek.fadeMs === 0) Qt.callLater(peek.remove, itemId)

            Rectangle { // the glass disc
                antialiasing: true
                objectName: "disc"
                anchors.fill: parent
                radius: width / 2
                color: Qt.rgba(themePalette.window.r, themePalette.window.g, themePalette.window.b, 0.9) // the surface, a little see-through
                border.color: peek.themeColors.hubEdge // the rim
                border.width: 1
            }
            Image {
                smooth: true; mipmap: true
                id: image
                anchors.centerIn: parent
                width: 24 * peek.timepiece.drawScale; height: width
                source: entry.icon && !themed.valid ? "image://icon/" + entry.icon : ""
                sourceSize: Qt.size(width, height)
                visible: status === Image.Ready
            }
            ThemeIcon { // as in the band
                id: themed
                anchors.centerIn: parent
                width: image.width; height: width
                name: peek.timepiece.ownPicture(entry.icon) ? "" : entry.icon
                color: peek.themeColors.hubLabel
                visible: valid
            }
            Text {
                renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
                anchors.centerIn: parent
                visible: !image.visible && !themed.visible
                text: entry.glyph
                color: peek.themeColors.hubLabel
            }
            Rectangle { // the amber dot: it needs attention (rule 4.12)
                antialiasing: true
                objectName: "dot"
                width: 2 * peek.dotRadius; height: width; radius: peek.dotRadius
                // On the disc's rim at one o'clock-and-a-half, as drawn.
                x: parent.width / 2 + peek.discRadius * 0.7071 - peek.dotRadius
                y: parent.height / 2 - peek.discRadius * 0.7071 - peek.dotRadius
                color: themePalette.accent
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
