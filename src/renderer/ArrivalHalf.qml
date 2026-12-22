// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// One half of the locked Timepiece's band on its way home from the lock
// screen's bottom corner (the maintainer, 2026-12-20; review plate "From lock
// screen to desktop"). It sets out as the lock screen draws it, its ticks along
// the bottom and what it shows there on it, takes the band's own place and
// thickness, and gives way to the band, whose ticks and icons come in under it.

import QtQuick
import org.ticktock.themes

Rectangle {
    id: half
    /// The Timepiece item: arrivalHalfRect, arrivalLook, bandIcon.
    required property var timepiece
    /// The left one; the top one on a side edge.
    required property bool low
    readonly property rect r: timepiece.arrivalHalfRect(low)
    /// The lock screen's length for a half 48 high, as it is drawn now.
    readonly property real u: height / 48
    /// What the lock screen shows on it fades before it is home.
    readonly property real lockLook: 1 - timepiece.arrivalMorph

    objectName: low ? "arrivalHalf-left" : "arrivalHalf-right"
    visible: timepiece.arrivalMoves
    x: r.x; y: r.y; width: r.width; height: r.height
    radius: Math.min(width, height) / 2
    antialiasing: true
    opacity: 1 - (timepiece.folded ? timepiece.arrivalMorph : timepiece.arrivalLook)
    color: themePalette.window
    border.color: timepiece.withAlpha(themePalette.text, 0.14)
    border.width: timepiece.devicePixel

    ThemePalette { id: themePalette }

    Item {
        // Only as long as the half lies as on the lock screen: standing up on a
        // side edge it has no room for a row.
        anchors.fill: parent
        opacity: half.lockLook * Math.max(0, Math.min(1, (half.width / Math.max(1, half.height) - 1.5) * 2))
        visible: opacity > 0
        Repeater {
            model: Math.max(0, Math.floor((half.width / half.u - 48) / 12) + 1)
            Rectangle {
                required property int index
                width: half.timepiece.devicePixel
                height: (index % 5 ? 5 : 9) * half.u
                x: (20 + 12 * index) * half.u
                y: half.height - height - 2 * half.u
                color: half.timepiece.withAlpha(themePalette.text, 0.28)
            }
        }
        Row {
            x: 30 * half.u
            height: parent.height - 6 * half.u
            spacing: (half.low ? 20 : 14) * half.u
            Repeater {
                model: half.low ? half.timepiece.arrivalGlyphs : half.timepiece.arrivalBattery !== "" ? [half.timepiece.batteryGlyph(half.timepiece.power)] : []
                ThemeIcon {
                    required property string modelData
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    width: 22 * half.u; height: width
                    name: modelData
                    color: themePalette.windowText
                }
            }
            Text {
                renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
                visible: !half.low && text !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: half.timepiece.arrivalBattery
                color: half.timepiece.withAlpha(themePalette.text, 0.58)
                font.pixelSize: Math.max(1, Math.round(16 * half.u))
            }
        }
    }
}
