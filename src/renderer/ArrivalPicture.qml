// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The person's picture on its way from the lock screen to the clock (the
// maintainer, 2026-12-20; review plate "From lock screen to desktop"): round, in
// its amber ring, with the lock screen's ring of ticks round it, all lit. The
// ticks close in under it on the way, and where the clock is it turns into it.
// Without a picture, the plate's head and shoulders. Numbers are parts of the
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
                    color: themePalette.accentFill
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
            border.color: themePalette.accentFill
            border.width: picture.d * 5 / 160
        }
        Image {
            id: own
            objectName: "arrivalOwnPicture"
            anchors.centerIn: parent
            width: picture.d - 2 * plate.border.width + 1; height: width // half a pixel under the ring
            source: picture.timepiece.arrivalPicture
            cache: false // a person's picture: not kept once it has arrived
            smooth: true; mipmap: true
            visible: status === Image.Ready
        }
        Shape {
            objectName: "arrivalFigure"
            anchors.centerIn: parent
            visible: !own.visible
            width: 2; height: 2 // in units of the picture's radius, from its middle
            scale: picture.d / 2
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                fillColor: picture.timepiece.withAlpha(themePalette.text, 0.6); strokeColor: "transparent"; strokeWidth: -1
                PathAngleArc { centerX: 1; centerY: 0.825; radiusX: 0.31; radiusY: 0.31; startAngle: 0; sweepAngle: 360 }
            }
            ShapePath {
                // The shoulders, cut off by the ring's inner edge.
                fillColor: picture.timepiece.withAlpha(themePalette.text, 0.6); strokeColor: "transparent"; strokeWidth: -1
                startX: 0.405; startY: 1.68
                PathArc { x: 1.595; y: 1.68; radiusX: 0.595; radiusY: 0.41 }
                PathLine { x: 1.59; y: 1.735 }
                PathArc { x: 0.41; y: 1.735; radiusX: 0.942; radiusY: 0.942 }
            }
        }
    }
}
