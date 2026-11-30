// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Timepiece: the clock button, the core (notification recall, window
// overview) and the status and tray bands, at one of the ten placements, and
// the fans it opens. It fills the surface it is given; where it takes input is
// `inputRegion`, which the host turns into the surface's input region.
//
// PLACEHOLDER LOOK (milestone M4). Plain shapes in the system palette, so the
// behavior can be seen and tested. It is not the default look (dark glass,
// hairline rims, clock ticks along the bands, amber only for live values and
// aim, rule 4.9), which belongs to tick-tock-themes; do not design here. The
// amber of the minute hand is rule 4.1's aim hand; its shade is a placeholder.
//
// Timings are the motion studies' guesses doubled (the half-speed look is the
// default, motion brief "Timing"): dodge slide 300 -> 600 ms; return to the
// default spot 640 -> 1280 ms; fold into the bead 160 -> 320 ms; open the bead
// 300 -> 600 ms; fold back 380 -> 760 ms; sliver 200 -> 400 ms; the minute
// hand swinging back 200 -> 400 ms.

import QtQuick
import org.ticktock.pieengine

Item {
    id: root

    required property TimepieceController controller
    /// Effects speed: 1 is the default half-speed look; 0 turns animation off.
    property real motionScale: 1

    /// The time shown. PLACEHOLDER: a minute-aligned timer of its own until
    /// the host drives it from libclock's AlignedTimer (set ownTimer false).
    property date now: new Date()
    property bool ownTimer: true

    /// Status glyphs to show (rule 4.12: only what is off, in use or needs
    /// attention, plus what people chose to always show). PLACEHOLDER: the
    /// status sources (network, audio, power) come with tick-tock-controls;
    /// until then Volume is shown as if people chose to always show it.
    property var statusItems: [
        { id: "volume", label: "Volume", glyph: "V" }
    ]

    /// The home pie, as a menu document. PLACEHOLDER: the home pie belongs to
    /// tick-tock-home-search; these are the shell settings list's default
    /// slices, in their order, with no actions of their own.
    property string homeMenu: JSON.stringify({
        format: "org.ticktock.menu", version: 1,
        menu: { id: "home", label: "Home", items: [
            { id: "apps", label: "Apps", action: { type: "home.slice", args: { slice: "apps" } } },
            { id: "windows", label: "Windows", action: { type: "home.slice", args: { slice: "windows" } } },
            { id: "context", label: "Context", action: { type: "home.slice", args: { slice: "context" } } },
            { id: "table", label: "Table", action: { type: "home.slice", args: { slice: "table" } } },
            { id: "power", label: "Power actions", action: { type: "home.slice", args: { slice: "power" } } },
            { id: "settings", label: "Settings", action: { type: "home.slice", args: { slice: "settings" } } },
            { id: "music", label: "Music", action: { type: "home.slice", args: { slice: "music" } } },
            { id: "favorites", label: "Favorites", action: { type: "home.slice", args: { slice: "favorites" } } }
        ] }
    })

    /// The status pie (rule 4.13): eight statuses, left to right as drawn
    /// along the bottom edge. Live values are PLACEHOLDERS ("…") until the
    /// controls (the dial for Volume and Brightness, flip slices for Do not
    /// disturb and Night light, power profiles for Battery) come from
    /// tick-tock-controls.
    readonly property var statusSlices: [
        { id: "wifi", label: "Wi-Fi" },
        { id: "bluetooth", label: "Bluetooth" },
        { id: "brightness", label: "Brightness" },
        { id: "volume", label: "Volume" },
        { id: "dnd", label: "Do not disturb" },
        { id: "nightlight", label: "Night light" },
        { id: "battery", label: "Battery" },
        { id: "trayapps", label: "Tray apps" }
    ]
    readonly property string statusMenu: JSON.stringify({
        format: "org.ticktock.menu", version: 1,
        menu: { id: "status", label: "Status", items: statusSlices.map(s => ({
            id: s.id, label: s.label, description: "…",
            action: { type: "status.open", args: { status: s.id } } })) }
    })

    /// Which of its pies is open: "", "home" or "status".
    property string openPie: ""
    readonly property alias pie: pie
    readonly property bool pieOpen: pie.open
    /// Where The Timepiece takes pointer input: everything while one of its
    /// pies is open (targets reach the screen edge, rule 1.12).
    readonly property rect inputRegion: pie.open ? Qt.rect(0, 0, width, height) : controller.inputRegion

    signal activated(string pieName, var path, string actionType, var args)

    /// The recall button (rule 4.7): its count and what clicking it does
    /// belong to tick-tock-notifications. The host feeds `recallCount` (how
    /// many notifications wait, rule 6.3) and passes the clicks on: a click
    /// brings the recall list (rule 6.6), a right-click the history pie (6.7).
    property int recallCount: 0
    signal recallClicked()
    signal recallMenuRequested()

    // PLACEHOLDER sizes; no document sets them.
    readonly property real clockSize: 44
    readonly property real pillThickness: 32
    readonly property real buttonSize: 32
    readonly property real iconSize: 28
    readonly property real bandPadding: 6

    readonly property int slideMs: 600 * motionScale
    readonly property int returnMs: 1280 * motionScale
    readonly property int beadMs: 320 * motionScale
    readonly property int beadOpenMs: 600 * motionScale
    readonly property int sliverMs: 400 * motionScale
    readonly property int handMs: 400 * motionScale

    SystemPalette { id: palette; colorGroup: SystemPalette.Active }
    readonly property color amber: "#f2a516" // PLACEHOLDER shade (rule 4.1: the amber aim hand)

    // ---- Layout along the edge (rule 4.8) --------------------------------
    // Centered: [band][recall][clock][overview][band], the icons split evenly
    // across both sides, at most one apart, the extra one before the clock.
    // Aligned: [clock][recall][overview][band] from the corner end, mirrored
    // at the right or bottom end. PLACEHOLDER: the core's two buttons sit one
    // each side of the clock when centered (open point).
    readonly property var icons: statusItems
    readonly property bool centered: controller.centeredLayout
    readonly property int splitAt: centered ? Math.ceil(icons.length / 2) : 0
    readonly property var beforeIcons: icons.slice(0, splitAt)
    readonly property var afterIcons: icons.slice(splitAt)
    function bandLength(n) { return n > 0 ? n * iconSize + 2 * bandPadding : 0 }
    readonly property var segments: {
        const s = centered
            ? [{ name: "before", len: bandLength(beforeIcons.length) },
               { name: "recall", len: buttonSize },
               { name: "clock", len: clockSize },
               { name: "overview", len: buttonSize },
               { name: "after", len: bandLength(afterIcons.length) }]
            : [{ name: "clock", len: clockSize },
               { name: "recall", len: buttonSize },
               { name: "overview", len: buttonSize },
               { name: "after", len: bandLength(afterIcons.length) }]
        return controller.orderDirection < 0 ? s.reverse() : s
    }
    readonly property real totalLength: segments.reduce((sum, x) => sum + x.len, 0)

    Binding { target: root.controller; property: "extentLength"; value: root.totalLength }
    Binding { target: root.controller; property: "extentThickness"; value: root.clockSize }
    Binding { target: root.controller; property: "clockLength"; value: root.clockSize }
    // Centered, the clock sits in the middle of the edge (rule 4.8).
    Binding { target: root.controller; property: "clockOffset"; value: root.bandLength(Math.ceil(root.icons.length / 2)) + root.buttonSize + root.clockSize / 2 }
    Binding { target: root.controller; property: "pillThickness"; value: root.pillThickness }
    Binding { target: root.controller; property: "screen"; value: Qt.rect(0, 0, root.width, root.height) }

    readonly property rect fp: controller.footprint
    readonly property bool vertical: controller.vertical
    readonly property string presence: controller.presence
    readonly property bool folded: presence === "bead" || presence === "behind" || (presence === "sliver" && !controller.revealed)
    readonly property bool shown: !folded

    // A segment's rectangle in this item's coordinates, `thick` across.
    function segmentRect(name, thick) {
        let off = 0, len = 0
        for (const s of segments) {
            if (s.name === name) { len = s.len; break }
            off += s.len
        }
        if (presence === "open-bead" || presence === "placed" || (presence === "sliver" && controller.revealed)) {
            const start = vertical ? fp.y : fp.x
            const cross = vertical ? fp.x + fp.width / 2 : fp.y + fp.height / 2
            return vertical ? Qt.rect(cross - thick / 2, start + off, thick, len)
                            : Qt.rect(start + off, cross - thick / 2, len, thick)
        }
        // Folded: everything gathers into the clock's spot (rule 4.18).
        const c = controller.clock
        return Qt.rect(c.x - thick / 2, c.y - thick / 2, vertical ? thick : 0, vertical ? 0 : thick)
    }
    function segmentLength(name) {
        for (const s of segments) if (s.name === name) return s.len
        return 0
    }

    readonly property rect clockRect: {
        const r = segmentRect("clock", clockSize)
        return folded ? Qt.rect(controller.clock.x - clockSize / 2, controller.clock.y - clockSize / 2, clockSize, clockSize)
                      : Qt.rect(r.x, r.y, clockSize, clockSize)
    }
    readonly property rect beforeBandRect: segmentLength("before") > 0 && shown ? segmentRect("before", pillThickness) : Qt.rect(0, 0, 0, 0)
    readonly property rect afterBandRect: segmentLength("after") > 0 && shown ? segmentRect("after", pillThickness) : Qt.rect(0, 0, 0, 0)
    /// The recall button, where notifications dock (for the host and tick-tock-notifications).
    readonly property rect recallRect: shown ? segmentRect("recall", buttonSize) : Qt.rect(0, 0, 0, 0)
    /// The first band holding a status glyph (for tests and the host).
    readonly property rect statusBandRect: beforeIcons.length > 0 ? beforeBandRect : afterBandRect
    function along(r) { return vertical ? r.y + r.height / 2 : r.x + r.width / 2 }

    // Move durations: back home is slower than a dodge (motion studies).
    readonly property int moveMs: controller.reason === "default free" ? returnMs : slideMs

    // ---- Opening fans (rules 4.2, 4.13) -----------------------------------
    function openFan(kind, held) {
        const r = kind === "home" ? clockRect : (kind === "status" ? statusBandRect : clockRect)
        const f = controller.fanAt(along(r))
        const json = kind === "home" ? homeMenu : statusMenu
        // The clock (or the band) takes the hub's place: a dead zone that
        // covers it, so a click on it opens the fan and leaves it open.
        const dead = kind === "home"
            ? clockSize / 2 + (clockSize - pillThickness) / 2 + 2
            : Math.max(pillThickness, (vertical ? r.height : r.width) / 2) + 4
        openPie = kind
        controller.held = true
        let ok
        if (typeof pie.summonFanJson === "function") {
            ok = pie.summonFanJson(json, f.x, f.y, f.corner ? PieController.CornerFan : PieController.EdgeFan,
                                   f.spanStart, true, dead, PieController.NodeChain, kind === "home", held)
        } else {
            // FALLBACK while tick-tock-pie-engine's anchored fan is in review:
            // an edge fan with a hub, placed by the engine's edge rule.
            ok = pie.summonJson(json, f.x, f.y, PieController.NodeChain, kind === "home", held)
        }
        if (!ok) {
            console.warn("Timepiece: the", kind, "pie was refused:", pie.lastError)
            openPie = ""
            controller.held = false
        }
        return ok
    }
    function closePie() { if (pie.open) pie.dismiss() }

    PieController {
        id: pie
        screen: Qt.rect(0, 0, root.width, root.height)
        onClosed: { root.openPie = ""; root.controller.held = false }
        onActivated: (path, actionType, args) => root.activated(root.openPie, path, actionType, args)
    }

    // The fan sits under The Timepiece: the clock and the core cover its base (rule 4.2).
    PieView {
        anchors.fill: parent
        controller: pie
        motionScale: root.motionScale
        z: 0
    }

    // ---- The Timepiece itself ---------------------------------------------
    Item {
        id: body
        anchors.fill: parent
        z: 1
        opacity: root.presence === "behind" ? 0 : 1

        // The pills run unbroken behind the face (rule 4.6).
        Rectangle {
            readonly property rect r: root.vertical
                ? Qt.rect(root.fp.x + (root.fp.width - root.pillThickness) / 2, root.fp.y, root.pillThickness, root.fp.height)
                : Qt.rect(root.fp.x, root.fp.y + (root.fp.height - root.pillThickness) / 2, root.fp.width, root.pillThickness)
            x: root.shown ? r.x : root.controller.clock.x
            y: root.shown ? r.y : root.controller.clock.y
            width: root.shown ? r.width : 0
            height: root.shown ? r.height : 0
            radius: root.pillThickness / 2
            color: palette.window
            border.color: palette.mid
            opacity: root.shown ? 0.92 : 0
            Behavior on x { NumberAnimation { duration: root.moveMs; easing.type: Easing.InOutCubic } }
            Behavior on y { NumberAnimation { duration: root.moveMs; easing.type: Easing.InOutCubic } }
            Behavior on width { NumberAnimation { duration: root.beadMs } }
            Behavior on height { NumberAnimation { duration: root.beadMs } }
            Behavior on opacity { NumberAnimation { duration: root.beadMs } }
        }

        // Bands: status glyphs and tray icons (rule 4.7). PLACEHOLDER glyphs.
        Repeater {
            model: [{ key: "before", icons: root.beforeIcons }, { key: "after", icons: root.afterIcons }]
            delegate: Item {
                id: band
                required property var modelData
                readonly property rect r: modelData.key === "before" ? root.beforeBandRect : root.afterBandRect
                objectName: "band-" + modelData.key
                visible: modelData.icons.length > 0
                x: r.x; y: r.y; width: r.width; height: r.height
                opacity: root.shown ? 1 : 0
                Behavior on x { NumberAnimation { duration: root.moveMs; easing.type: Easing.InOutCubic } }
                Behavior on y { NumberAnimation { duration: root.moveMs; easing.type: Easing.InOutCubic } }
                Behavior on opacity { NumberAnimation { duration: root.beadMs } }
                Grid {
                    anchors.centerIn: parent
                    columns: root.vertical ? 1 : band.modelData.icons.length
                    Repeater {
                        model: band.modelData.icons
                        delegate: Item {
                            required property var modelData
                            width: root.iconSize; height: root.iconSize
                            Text {
                                anchors.centerIn: parent
                                text: parent.modelData.glyph
                                color: palette.windowText
                                font.pixelSize: 14
                            }
                        }
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    enabled: root.shown
                    // Clicking the status band, or right-clicking it, opens the status pie (rule 4.13).
                    onPressed: (mouse) => { root.controller.noteActivity(); root.openFan("status", mouse.button === Qt.LeftButton) }
                    onPositionChanged: (mouse) => { if (pie.open) { const p = mapToItem(root, mouse.x, mouse.y); pie.pointerMoved(p.x, p.y) } }
                    onReleased: (mouse) => { if (pie.open && mouse.button === Qt.LeftButton) { const p = mapToItem(root, mouse.x, mouse.y); pie.pointerReleased(p.x, p.y) } }
                }
            }
        }

        // The core: notification recall and window overview (rule 4.7).
        // PLACEHOLDER look; the overview button belongs to tick-tock-windows.
        Repeater {
            model: ["recall", "overview"]
            delegate: Item {
                id: coreButton
                required property string modelData
                readonly property bool isRecall: modelData === "recall"
                readonly property rect r: root.segmentRect(modelData, root.buttonSize)
                objectName: "core-" + modelData
                x: r.x; y: r.y; width: root.buttonSize; height: root.buttonSize
                opacity: root.shown ? 1 : 0
                Behavior on x { NumberAnimation { duration: root.moveMs; easing.type: Easing.InOutCubic } }
                Behavior on y { NumberAnimation { duration: root.moveMs; easing.type: Easing.InOutCubic } }
                Behavior on opacity { NumberAnimation { duration: root.beadMs } }
                // While notifications wait, the recall button wears an amber
                // ring and its amber count (rule 6.3).
                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: "transparent"
                    border.color: root.amber
                    border.width: 2
                    visible: coreButton.isRecall && root.recallCount > 0
                }
                Text {
                    anchors.centerIn: parent
                    text: coreButton.isRecall ? (root.recallCount > 0 ? root.recallCount : "R") : "O"
                    color: coreButton.isRecall && root.recallCount > 0 ? root.amber : palette.windowText
                    font.pixelSize: 13
                    font.bold: coreButton.isRecall && root.recallCount > 0
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: coreButton.isRecall && root.shown
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (mouse) => {
                        root.controller.noteActivity()
                        if (mouse.button === Qt.RightButton)
                            root.recallMenuRequested()
                        else
                            root.recallClicked()
                    }
                }
            }
        }

        // The clock: the pie button (rules 4.1, 4.6). PLACEHOLDER face: two
        // hands (the default face is not named yet, shell settings list).
        Item {
            id: clock
            objectName: "clock"
            readonly property bool aiming: root.openPie === "home" && pie.aimedIndex >= 0
            readonly property real aimAngle: {
                if (!aiming || pie.levels.length === 0) return 0
                const lv = pie.levels[pie.levels.length - 1]
                return lv.slices[pie.aimedIndex].center
            }
            x: root.clockRect.x; y: root.clockRect.y
            width: root.clockSize; height: root.clockSize
            Behavior on x { NumberAnimation { duration: root.moveMs; easing.type: Easing.InOutCubic } }
            Behavior on y { NumberAnimation { duration: root.moveMs; easing.type: Easing.InOutCubic } }
            // The bead stays faint until hovered (rule 4.18). PLACEHOLDER opacity.
            opacity: root.presence === "behind" || (root.presence === "sliver" && !root.controller.revealed) ? 0
                   : root.presence === "bead" ? (beadHover.hovered ? 1 : 0.4) : 1
            Behavior on opacity { NumberAnimation { duration: root.beadMs } }

            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: palette.base
                border.color: clockArea.containsMouse ? palette.highlight : palette.mid
                border.width: clockArea.containsMouse ? 2 : 1
            }
            // Hour hand: hidden while the amber hand aims (plate p. 84).
            Rectangle {
                width: 3; height: root.clockSize * 0.26
                x: parent.width / 2 - width / 2; y: parent.height / 2 - height
                color: palette.text
                opacity: clock.aiming ? 0 : 1
                Behavior on opacity { NumberAnimation { duration: root.handMs / 2 } }
                transform: Rotation { origin.x: 1.5; origin.y: root.clockSize * 0.26; angle: (root.now.getHours() % 12) * 30 + root.now.getMinutes() * 0.5 }
            }
            // The amber minute hand is the pie's aim hand (rule 4.1).
            Rectangle {
                objectName: "minuteHand"
                width: 2; height: root.clockSize * 0.38
                x: parent.width / 2 - width / 2; y: parent.height / 2 - height
                color: root.amber
                transform: Rotation {
                    origin.x: 1; origin.y: root.clockSize * 0.38
                    angle: clock.aiming ? clock.aimAngle : root.now.getMinutes() * 6
                    Behavior on angle { RotationAnimation { duration: root.handMs; direction: RotationAnimation.Shortest } }
                }
            }

            HoverHandler { id: beadHover; enabled: root.presence === "bead" }
            MouseArea {
                id: clockArea
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                enabled: root.presence !== "behind" && !(root.presence === "sliver" && !root.controller.revealed)
                onPressed: (mouse) => {
                    root.controller.noteActivity()
                    if (root.presence === "bead") {
                        root.controller.openBead() // rule 4.18
                        return
                    }
                    if (mouse.button === Qt.LeftButton) {
                        root.openFan("home", true) // rule 4.2: press, drag and release chooses
                    } else {
                        // PLACEHOLDER: the Tray pie (rule 4.15) is not built yet.
                        console.info("Timepiece: the Tray pie is not built yet")
                    }
                }
                onPositionChanged: (mouse) => { if (pie.open) { const p = mapToItem(root, mouse.x, mouse.y); pie.pointerMoved(p.x, p.y) } }
                onReleased: (mouse) => { if (pie.open && mouse.button === Qt.LeftButton) { const p = mapToItem(root, mouse.x, mouse.y); pie.pointerReleased(p.x, p.y) } }
            }
        }

        // The sliver: a thin line on its edge, amber at the clock (rule 4.19).
        Rectangle {
            id: sliver
            objectName: "sliver"
            readonly property bool on: root.presence === "sliver" && !root.controller.revealed
            x: root.fp.x; y: root.fp.y; width: root.fp.width; height: root.fp.height
            visible: on
            color: palette.mid
            Rectangle {
                color: root.amber
                readonly property real at: root.vertical ? root.controller.clock.y - root.fp.y : root.controller.clock.x - root.fp.x
                x: root.vertical ? 0 : at - root.clockSize / 2
                y: root.vertical ? at - root.clockSize / 2 : 0
                width: root.vertical ? parent.width : root.clockSize
                height: root.vertical ? root.clockSize : parent.height
            }
            // A push into the edge brings it back (plate p. 96).
            HoverHandler { onHoveredChanged: if (hovered) root.controller.setSliverRevealed(true) }
        }

        // Activity on an opened bead, and the pointer leaving a revealed sliver.
        HoverHandler {
            id: bodyHover
            target: null
            enabled: root.shown
            // Only over The Timepiece itself: the surface is the whole screen.
            property bool over: hovered && point.position.x >= root.fp.x && point.position.x < root.fp.x + root.fp.width
                                && point.position.y >= root.fp.y && point.position.y < root.fp.y + root.fp.height
            onPointChanged: if (over) root.controller.noteActivity()
            onHoveredChanged: {
                if (!hovered && root.presence === "sliver" && root.controller.revealed && !pie.open)
                    root.controller.setSliverRevealed(false)
            }
        }
    }

    // While a pie is open, the whole surface takes the pointer and hands it to
    // the engine. PLACEHOLDER: pointer input goes straight to the engine's
    // pointer intents until it is routed through tick-tock-input's
    // PieInputArea (the matrix rows).
    MouseArea {
        id: catcher
        anchors.fill: parent
        z: 2
        enabled: pie.open
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        function onTimepiece(x, y, r) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height }
        onPositionChanged: (mouse) => pie.pointerMoved(mouse.x, mouse.y)
        onPressed: (mouse) => {
            if (mouse.button === Qt.RightButton) { pie.back(); return }
            // PLACEHOLDER (open point): a click on the clock or the band whose
            // pie is open closes it, like a Start button; a click on the other
            // one switches to its pie.
            const onClock = onTimepiece(mouse.x, mouse.y, root.clockRect)
            const onBand = onTimepiece(mouse.x, mouse.y, root.statusBandRect)
            if (onClock || onBand) {
                const kind = onClock ? "home" : "status"
                const same = kind === root.openPie
                pie.dismiss()
                if (!same) root.openFan(kind, true)
                return
            }
            pie.pointerPressed(mouse.x, mouse.y)
        }
        onReleased: (mouse) => { if (mouse.button === Qt.LeftButton && pie.open) pie.pointerReleased(mouse.x, mouse.y) }
    }

    Keys.onEscapePressed: pie.back()

    Timer {
        running: root.ownTimer
        repeat: true
        interval: 1000
        triggeredOnStart: true
        onTriggered: {
            root.now = new Date()
            interval = 60000 - (Date.now() % 60000) + 20 // the next minute
        }
    }
}
