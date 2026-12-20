// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The person's picture on its way from the lock screen to the clock (the
// maintainer, 2026-12-20; review plate "From lock screen to desktop"): round, in
// its amber ring, with the lock screen's ring of ticks round it, all lit. The
// ticks close in under it on the way, and where the clock is it turns into it.
// Without a picture, the login screen's person. Numbers are parts of the
// picture's diameter, as the lock screen draws it (a picture 160 across).

import QtQuick
import QtQuick.Shapes
import org.ticktock.themes

Item {
    id: picture
    /// The Timepiece item: arrivalDisc, arrivalClose, arrivalMorph, arrivalPicture.
    required property var timepiece
    readonly property rect disc: timepiece.arrivalDisc
    readonly property real d: Math.min(width, height)
    readonly property real close: timepiece.arrivalClose

    objectName: "arrivalPicture"
    visible: timepiece.arrivalMoves
    x: disc.x; y: disc.y; width: disc.width; height: disc.height

    ThemePalette { id: themePalette }

    Item {
        objectName: "arrivalTicks"
        anchors.centerIn: parent
        visible: opacity > 0
        opacity: 1 - picture.close
        // From a quarter outside the picture to just inside its edge.
        readonly property real outer: picture.d * (0.625 - 0.135 * picture.close)
        Repeater {
            id: ticks
            model: 60
            Item {
                id: tick
                required property int index
                readonly property bool major: index % 5 === 0
                rotation: 6 * index
                Rectangle {
                    antialiasing: true
                    width: picture.d * (tick.major ? 2.6 : 1.8) / 160; height: picture.d * (tick.major ? 14 : 9) / 160
                    radius: width / 2
                    x: -width / 2; y: -tick.parent.outer
                    color: themePalette.accent
                }
            }
        }
    }
    Item {
        anchors.fill: parent
        opacity: 1 - picture.timepiece.arrivalMorph
        Rectangle {
            id: plate
            objectName: "arrivalDisc"
            anchors.fill: parent
            antialiasing: true
            radius: picture.d / 2
            color: themePalette.raised
            border.color: themePalette.accent
            border.width: picture.d * 5 / 160
        }
        Image {
            id: own
            objectName: "arrivalOwnPicture"
            anchors.centerIn: parent
            // Not moved to a whole pixel: half a pixel off is a dark sliver
            // inside the ring on one side, which the lock screen has not.
            anchors.alignWhenCentered: false
            width: picture.d - 2 * plate.border.width + 1; height: width // half a pixel under the ring
            source: picture.timepiece.arrivalPicture
            cache: false // a person's picture: not kept once it has arrived
            smooth: true; mipmap: true
            visible: status === Image.Ready
        }
        Shape {
            // The login screen's glyph for a person without a picture
            // (tick-tock-themes, startup/login/icons/person.svg), as large as
            // there: 70 of the picture's 160, a drawing 24 across.
            objectName: "arrivalFigure"
            anchors.centerIn: parent
            anchors.alignWhenCentered: false
            visible: !own.visible
            width: 24; height: 24
            scale: picture.d * 70 / 160 / 24
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                fillColor: "transparent"; strokeColor: themePalette.text; strokeWidth: 2
                capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
                PathSvg { path: "M16 8A4 4 0 1 1 8 8A4 4 0 1 1 16 8M4 20.5C5.5 16.5 8.5 14.5 12 14.5S18.5 16.5 20 20.5" }
            }
        }
    }
}
