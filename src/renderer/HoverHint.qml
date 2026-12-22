// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A hint plate on The Timepiece's screen side of what the pointer rests on:
// above it on the bottom edge, below on the top, beside it on a side edge,
// kept within `bounds` both ways and sized with The Timepiece (TP-14). It
// comes after its wait and fades in and out as the hover rings do (motion
// studies of 2026-12-16). A press puts it away at once, with no fade (the
// maintainer, 2026-12-17, round 33), until the pointer comes back.
// First the clock's (ct-states), then the status icons' and the core
// buttons' (the maintainer, 2026-12-18).

import QtQuick
import org.ticktock.themes

Rectangle {
    id: hint
    /// The Timepiece item: controller.edge, drawScale, hoverMs.
    required property var timepiece
    /// Whether it should show: the pointer is over its target.
    property bool over: false
    /// What it says.
    property alias text: words.text
    /// What it is about, and where it may go, in the parent's coordinates.
    property rect target
    property rect bounds
    /// The wait before it shows. PLACEHOLDER (the clock's).
    property int delayMs: 600
    /// A press on its target: gone at once, until the pointer comes back.
    function dismiss() { clicked = true }

    ThemePalette { id: themePalette }
    property bool due: false
    onOverChanged: if (!over) due = false
    Timer {
        interval: hint.delayMs
        running: hint.over && !hint.due && !hint.timepiece.arriving
        onTriggered: hint.due = true
    }
    property real shownT: over && due ? 1 : 0
    Behavior on shownT {
        enabled: hint.timepiece.hoverMs > 0
        NumberAnimation { duration: hint.timepiece.hoverMs }
    }
    property bool clicked: false
    onDueChanged: if (due) clicked = false
    opacity: clicked ? 0 : shownT
    visible: opacity > 0

    readonly property string edge: timepiece.controller.edge
    readonly property real gap: 8 * timepiece.drawScale
    readonly property real wantX: edge === "left" ? target.x + target.width + gap : edge === "right" ? target.x - width - gap
                                                  : target.x + (target.width - width) / 2
    readonly property real wantY: edge === "top" ? target.y + target.height + gap : edge === "bottom" ? target.y - height - gap
                                                 : target.y + (target.height - height) / 2
    width: words.implicitWidth + 16 * timepiece.drawScale; height: words.implicitHeight + 8 * timepiece.drawScale
    radius: height / 2
    color: themePalette.window
    border.color: themePalette.mid
    antialiasing: true
    x: Math.max(bounds.x + 4, Math.min(bounds.x + bounds.width - width - 4, wantX))
    y: Math.max(bounds.y + 4, Math.min(bounds.y + bounds.height - height - 4, wantY))
    Text {
        id: words
        objectName: "hintText"
        renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
        anchors.centerIn: parent
        color: themePalette.text
        font.pixelSize: Math.round(12 * hint.timepiece.drawScale)
    }
}
