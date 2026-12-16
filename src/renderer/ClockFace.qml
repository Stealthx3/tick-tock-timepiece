// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The five clock faces (rule 4.3, plate p. 85): minimal (two bare hands),
// classic (hour ticks), detailed (minute ticks, numerals, a second hand and
// the date), digital (the minutes as an amber arc that folds into the aim
// pointer on press) and wide digital (time, day and date in a capsule). Every
// face keeps the amber hand or pointer that aims the pie (rule 4.1); while it
// aims, the hour hand hides (plate p. 84).
//
// The wide digital face lies along its edge: a row on the top and bottom
// edges, upright text stacked in a tall capsule on the side edges. Folded into
// the bead (compact) each face keeps its own look, reduced to what is readable
// at 75 % (the maintainer, 2026-12-16).
//
// The colours are the active theme's (tick-tock-themes' ThemePalette; Ember
// draws a dark face, light hands and ticks, plates pp. 92, 103). PLACEHOLDER
// LOOK otherwise: plain shapes; the faces' drawing belongs to tick-tock-themes
// (rule 4.9).

import QtQuick
import QtQuick.Shapes
import org.ticktock.themes

Item {
    id: faceRoot

    property string face: "classic"
    property date now: new Date()
    property bool aiming: false
    property real aimAngle: 0
    /// The aim follows the pointer: the hand turns with it at once, with no
    /// swing (the swing is for the aim's start and for keys).
    property bool aimTracks: false
    property bool pressed: false
    property bool hovered: false
    /// Folded into the bead: only what is readable at its size.
    property bool compact: false
    /// The wide face's bead: how long it is, where its thickness is 44.
    property real beadUnits: 78
    /// While The Timepiece turns a corner, the pills' angle still to go: the
    /// wide face's capsule turns with them, its text staying upright.
    property real plateAngle: 0
    /// The language of the day's name.
    property var locale: Qt.locale()
    // The hand's amber: the theme's accentFill (tick-tock-themes#102; TP-24).
    property color amber: themePalette.accentFill
    property int handMs: 400

    readonly property bool analog: faceRoot.face === "minimal" || faceRoot.face === "classic" || faceRoot.face === "detailed"
    readonly property real size: Math.min(width, height)
    /// Line widths follow the face's size (44 px at zoom 1), so a zoomed
    /// clock keeps its proportions (rule 1.15).
    readonly property real unit: size / 44
    readonly property real minuteAngle: now.getMinutes() * 6 + now.getSeconds() * 0.1
    readonly property real hourAngle: (now.getHours() % 12) * 30 + now.getMinutes() * 0.5
    function two(n) { return n < 10 ? "0" + n : "" + n }
    readonly property string timeText: two(now.getHours()) + ":" + two(now.getMinutes())
    readonly property string dayText: now.toLocaleDateString(locale, "ddd").toUpperCase()
    readonly property bool wide: face === "wide-digital"

    /// Text no wider than maxWidth: a smaller size for a string too long at
    /// `size` (a long day name in some languages).
    component FitText: Text {
        id: fit
        property real size: 10
        property real maxWidth: Infinity
        renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
        font.pixelSize: Math.max(1, Math.floor(size * Math.min(1, maxWidth / Math.max(1, metrics.advanceWidth * size / metrics.font.pixelSize))))
        TextMetrics { id: metrics; font.family: fit.font.family; font.bold: fit.font.bold; font.pixelSize: 100; text: fit.text }
    }

    // The active theme's colours (tick-tock-themes' ThemePalette).
    // The face is the theme's surface (window, as the plates draw it),
    // pressed its fill (button).
    ThemePalette { id: themePalette }

    // The face's plate: a disc, or a capsule along the edge for the wide
    // digital face.
    Rectangle {
        objectName: "plate"
        antialiasing: true
        anchors.fill: parent
        radius: faceRoot.size / 2
        rotation: faceRoot.plateAngle
        // The plates draw the face in the surface's colour (#0e1118), not the
        // hub's (base, #151a23 in Ember).
        color: faceRoot.pressed ? themePalette.button : themePalette.window
        // Hovered it lights amber; the digital bead's minutes arc lies where
        // that ring would be, so there the rim lights in the text's colour.
        readonly property bool arcAtRim: faceRoot.compact && faceRoot.face === "digital"
        border.color: !faceRoot.hovered ? themePalette.mid : arcAtRim ? themePalette.placeholderText : themePalette.highlight
        border.width: faceRoot.hovered && !arcAtRim ? 2 : 1
    }

    // Classic and detailed: hour ticks; detailed adds minute ticks. In the
    // bead 60 ticks and the numerals run together, so detailed keeps its hour
    // ticks, with the quarters long and light where its numerals were.
    Repeater {
        model: faceRoot.face === "classic" ? 12 : faceRoot.face === "detailed" ? (faceRoot.compact ? 12 : 60) : 0
        delegate: Rectangle {
            id: tick
            required property int index
            readonly property bool quarter: faceRoot.face === "detailed" && faceRoot.compact && index % 3 === 0
            readonly property bool major: faceRoot.face === "classic" || quarter || (!faceRoot.compact && index % 5 === 0)
            antialiasing: true
            width: (major ? 2 : 1) * faceRoot.unit
            height: faceRoot.size * (quarter ? 0.16 : major ? 0.1 : faceRoot.compact ? 0.08 : 0.05)
            x: faceRoot.width / 2 - width / 2
            y: faceRoot.height / 2 - faceRoot.size / 2 + 2
            color: quarter ? themePalette.text : themePalette.mid
            transform: Rotation {
                origin.x: tick.width / 2
                origin.y: faceRoot.size / 2 - 2
                angle: (faceRoot.face === "classic" || faceRoot.compact ? 30 : 6) * index
            }
        }
    }
    // Detailed: numerals at 12, 3, 6 and 9, and the date.
    Repeater {
        model: faceRoot.face === "detailed" && !faceRoot.compact ? [12, 3, 6, 9] : []
        delegate: Text {
            required property int modelData
            readonly property real a: (modelData % 12) * 30 * Math.PI / 180
            text: modelData
            font.pixelSize: Math.max(6, faceRoot.size * 0.16)
            color: themePalette.text
            x: faceRoot.width / 2 + Math.sin(a) * faceRoot.size * 0.3 - width / 2
            y: faceRoot.height / 2 - Math.cos(a) * faceRoot.size * 0.3 - height / 2
        }
    }
    Text {
        renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
        visible: faceRoot.face === "detailed" && !faceRoot.compact
        text: faceRoot.now.getDate()
        font.pixelSize: Math.max(5, faceRoot.size * 0.11)
        color: themePalette.placeholderText
        // Between the centre and the 3 (ct-faces), clear of the 6.
        x: faceRoot.width * 0.63 - width / 2
        anchors.verticalCenter: parent.verticalCenter
    }

    // Analog hands. The hour hand hides while the amber hand aims.
    Rectangle {
        id: hourHand
        objectName: "hourHand"
        antialiasing: true
        visible: faceRoot.analog
        width: 3 * faceRoot.unit; height: faceRoot.size * 0.26
        x: faceRoot.width / 2 - width / 2; y: faceRoot.height / 2 - height
        color: themePalette.text
        opacity: faceRoot.aiming ? 0 : 1
        Behavior on opacity { NumberAnimation { duration: faceRoot.handMs / 2 } }
        transform: Rotation { origin.x: hourHand.width / 2; origin.y: faceRoot.size * 0.26; angle: faceRoot.hourAngle }
    }
    Rectangle {
        id: secondHand
        objectName: "secondHand"
        antialiasing: true
        visible: faceRoot.face === "detailed" && !faceRoot.aiming
        width: Math.max(1, faceRoot.unit); height: faceRoot.size * 0.4
        x: faceRoot.width / 2 - width / 2; y: faceRoot.height / 2 - height
        color: themePalette.highlight
        transform: Rotation { origin.x: secondHand.width / 2; origin.y: faceRoot.size * 0.4; angle: faceRoot.now.getSeconds() * 6 }
    }

    // Digital: the time, and the minutes as an amber arc round the rim. In the
    // bead the time alone, larger, with the arc nearer the rim. Smaller than
    // its usual size the arc thins with the face, clear of the digits.
    readonly property real arcInset: Math.min(3, (compact ? 2.4 : 3) * unit)
    readonly property real arcWidth: Math.max(Math.min(2, 2.2 * unit), 1.7 * unit)
    FitText {
        objectName: "digitalTime"
        visible: faceRoot.face === "digital" && !faceRoot.aiming
        anchors.centerIn: parent
        text: faceRoot.timeText
        size: faceRoot.size * (faceRoot.compact ? 0.3 : 0.26)
        maxWidth: faceRoot.size * (faceRoot.compact ? 0.74 : 0.78)
        color: themePalette.text
    }
    FitText {
        objectName: "digitalDay"
        visible: faceRoot.face === "digital" && !faceRoot.aiming && !faceRoot.compact && faceRoot.size >= 40
        anchors.horizontalCenter: parent.horizontalCenter
        y: faceRoot.height * 0.64
        text: faceRoot.dayText + " " + faceRoot.now.getDate()
        size: Math.max(5, faceRoot.size * 0.11)
        maxWidth: faceRoot.size * 0.56
        font.bold: true
        color: themePalette.placeholderText
    }
    Shape {
        anchors.fill: parent
        visible: faceRoot.face === "digital" && !faceRoot.pressed && !faceRoot.aiming
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: faceRoot.amber
            strokeWidth: faceRoot.arcWidth
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: faceRoot.width / 2; centerY: faceRoot.height / 2
                radiusX: faceRoot.size / 2 - faceRoot.arcInset; radiusY: radiusX
                startAngle: -90
                sweepAngle: faceRoot.now.getMinutes() * 6
            }
        }
    }

    // Wide digital (ct-faces): the time, the day in amber over the date, and
    // the minutes as an amber bar under the time; in the bead the time and the
    // bar. On a side edge the hours stand over the minutes, with the bar, the
    // day and the date under them (PLACEHOLDER layout: no plate shows it).
    // Laid out in the capsule's own units, 44 across and 104 long (the bead as
    // long as its time needs, beadUnits), so it fits at any size.
    Item {
        id: wideFace
        objectName: "wideFace"
        readonly property real along: Math.max(faceRoot.width, faceRoot.height)
        readonly property real units: faceRoot.compact ? faceRoot.beadUnits : 104
        readonly property real u: Math.min(faceRoot.size / 44, along / units)
        // Half way round a corner the capsule lies the other way.
        readonly property bool tall: (faceRoot.height > faceRoot.width) !== (Math.abs(faceRoot.plateAngle) > 45)
        anchors.centerIn: parent
        width: (tall ? 44 : units) * u; height: (tall ? units : 44) * u
        visible: faceRoot.wide && opacity > 0
        // The text goes from lying to standing while it is out of sight: at 45
        // degrees round a corner, and where the bead settling onto another
        // edge is as wide as it is tall.
        opacity: Math.max(0, Math.min(1, 2 * Math.abs(Math.cos(faceRoot.plateAngle * Math.PI / 90)) - 1))
                 * Math.max(0, Math.min(1, (along / Math.max(1, faceRoot.size) - 1.3) / 0.4))

        component Digits: FitText {
            /// The middle of its box's digits, in the capsule's units.
            property real middle: 0
            color: themePalette.text
            readonly property real digitHeight: digit.tightBoundingRect.height * font.pixelSize / 100
            y: middle * wideFace.u - baselineOffset + digitHeight / 2
            TextMetrics { id: digit; font.pixelSize: 100; text: "0" }
        }
        component MinutesBar: Rectangle {
            objectName: "minutesBar"
            antialiasing: true
            height: Math.max(1, 1.5 * wideFace.u); radius: height / 2
            color: themePalette.mid
            Rectangle { width: parent.width * faceRoot.now.getMinutes() / 60; height: parent.height; radius: height / 2; antialiasing: true; color: faceRoot.amber }
        }

        // Lying: the time beside the day and date.
        Row {
            visible: !wideFace.tall && !faceRoot.compact
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -2.64 * wideFace.u
            spacing: 6 * wideFace.u
            FitText {
                objectName: "wideTime"
                text: faceRoot.timeText
                size: 15 * wideFace.u
                color: themePalette.text
                anchors.verticalCenter: parent.verticalCenter
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                FitText {
                    objectName: "wideDay"
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: faceRoot.dayText
                    size: 8.8 * wideFace.u
                    maxWidth: 32 * wideFace.u
                    font.bold: true
                    color: faceRoot.amber
                }
                FitText {
                    objectName: "wideDate"
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: faceRoot.now.getDate()
                    size: 9.7 * wideFace.u
                    color: themePalette.placeholderText
                }
            }
        }
        MinutesBar {
            visible: !wideFace.tall
            x: (faceRoot.compact ? wideFace.units / 2 - 27 : 14.56) * wideFace.u; y: (faceRoot.compact ? 35 : 33.44) * wideFace.u
            width: (faceRoot.compact ? 54 : 52) * wideFace.u
        }
        // Lying, in the bead: the time alone, larger.
        Digits {
            objectName: "wideBeadTime"
            visible: !wideFace.tall && faceRoot.compact
            anchors.horizontalCenter: parent.horizontalCenter
            middle: 20
            text: faceRoot.timeText
            size: 22 * wideFace.u
            maxWidth: (wideFace.units - 20) * wideFace.u
        }

        // Standing: the hours over the minutes, then the bar, the day and the
        // date; in the bead larger digits and the bar.
        Digits {
            objectName: "tallHours"
            visible: wideFace.tall
            anchors.horizontalCenter: parent.horizontalCenter
            middle: faceRoot.compact ? wideFace.units / 2 - 17 : 24
            text: faceRoot.two(faceRoot.now.getHours())
            size: (faceRoot.compact ? 25 : 22) * wideFace.u
            maxWidth: 34 * wideFace.u
        }
        Digits {
            objectName: "tallMinutes"
            visible: wideFace.tall
            anchors.horizontalCenter: parent.horizontalCenter
            middle: faceRoot.compact ? wideFace.units / 2 + 8 : 45
            text: faceRoot.two(faceRoot.now.getMinutes())
            size: (faceRoot.compact ? 25 : 22) * wideFace.u
            maxWidth: 34 * wideFace.u
        }
        MinutesBar {
            visible: wideFace.tall
            anchors.horizontalCenter: parent.horizontalCenter
            y: (faceRoot.compact ? wideFace.units / 2 + 23 : 57.5) * wideFace.u
            width: 26 * wideFace.u
        }
        Digits {
            objectName: "tallDay"
            visible: wideFace.tall && !faceRoot.compact
            anchors.horizontalCenter: parent.horizontalCenter
            middle: 69
            text: faceRoot.dayText
            size: 10.5 * wideFace.u
            maxWidth: 34 * wideFace.u
            font.bold: true
            color: faceRoot.amber
        }
        Digits {
            objectName: "tallDate"
            visible: wideFace.tall && !faceRoot.compact
            anchors.horizontalCenter: parent.horizontalCenter
            middle: 82.5
            text: faceRoot.now.getDate()
            size: 12 * wideFace.u
            maxWidth: 26 * wideFace.u
            color: themePalette.placeholderText
        }
    }

    // The hands' amber hub (ct-faces).
    Rectangle {
        antialiasing: true
        visible: faceRoot.analog
        z: 1
        anchors.centerIn: parent
        width: 5 * faceRoot.unit; height: width; radius: width / 2
        color: faceRoot.amber
    }
    // The aim hand (analog) or aim pointer (digital): amber, always present
    // (rule 4.3). On the digital faces the minute arc folds into it on press.
    Rectangle {
        id: minuteHand
        objectName: "minuteHand"
        antialiasing: true
        readonly property real len: faceRoot.analog ? faceRoot.size * 0.38 : faceRoot.size * 0.42
        visible: faceRoot.analog || faceRoot.pressed || faceRoot.aiming
        width: 2 * faceRoot.unit; height: len
        x: faceRoot.width / 2 - width / 2; y: faceRoot.height / 2 - height
        color: faceRoot.amber
        transform: Rotation {
            origin.x: minuteHand.width / 2; origin.y: faceRoot.size * (faceRoot.analog ? 0.38 : 0.42)
            angle: faceRoot.aiming ? faceRoot.aimAngle : faceRoot.minuteAngle
            Behavior on angle {
                enabled: !faceRoot.aimTracks
                RotationAnimation { duration: faceRoot.handMs; direction: RotationAnimation.Shortest }
            }
        }
    }
}
