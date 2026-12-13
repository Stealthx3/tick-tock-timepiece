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

    // The active theme's colours (tick-tock-themes' ThemePalette).
    // The face is the theme's surface (window, as the plates draw it),
    // pressed its fill (button).
    ThemePalette { id: themePalette }

    // The face's plate: a disc, or a capsule for the wide digital faceRoot.
    Rectangle {
        antialiasing: true
        anchors.fill: parent
        radius: height / 2
        // The plates draw the face in the surface's colour (#0e1118), not the
        // hub's (base, #151a23 in Ember).
        color: faceRoot.pressed ? themePalette.button : themePalette.window
        border.color: faceRoot.hovered ? themePalette.highlight : themePalette.mid
        border.width: faceRoot.hovered ? 2 : 1
    }

    // Classic and detailed: hour ticks; detailed adds minute ticks.
    Repeater {
        model: faceRoot.face === "classic" ? 12 : faceRoot.face === "detailed" ? 60 : 0
        delegate: Rectangle {
            id: tick
            required property int index
            readonly property bool major: faceRoot.face === "classic" || index % 5 === 0
            antialiasing: true
            width: (major ? 2 : 1) * faceRoot.unit
            height: major ? faceRoot.size * 0.1 : faceRoot.size * 0.05
            x: faceRoot.width / 2 - width / 2
            y: faceRoot.height / 2 - faceRoot.size / 2 + 2
            color: themePalette.mid
            transform: Rotation {
                origin.x: tick.width / 2
                origin.y: faceRoot.size / 2 - 2
                angle: (faceRoot.face === "classic" ? 30 : 6) * index
            }
        }
    }
    // Detailed: numerals at 12, 3, 6 and 9, and the date.
    Repeater {
        model: faceRoot.face === "detailed" ? [12, 3, 6, 9] : []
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
        visible: faceRoot.face === "detailed"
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

    // Digital: the time, and the minutes as an amber arc round the rim.
    Text {
        renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
        visible: faceRoot.face === "digital" && !faceRoot.aiming
        anchors.centerIn: parent
        text: faceRoot.timeText
        font.pixelSize: faceRoot.size * 0.26
        color: themePalette.text
    }
    Text {
        renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
        visible: faceRoot.face === "digital" && !faceRoot.aiming && faceRoot.size >= 40
        anchors.horizontalCenter: parent.horizontalCenter
        y: faceRoot.height * 0.64
        text: Qt.formatDate(faceRoot.now, "ddd d").toUpperCase()
        font.pixelSize: Math.max(5, faceRoot.size * 0.11)
        font.bold: true
        color: themePalette.placeholderText
    }
    Shape {
        anchors.fill: parent
        visible: faceRoot.face === "digital" && !faceRoot.pressed
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: faceRoot.amber
            strokeWidth: Math.max(2, 1.7 * faceRoot.unit)
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: faceRoot.width / 2; centerY: faceRoot.height / 2
                radiusX: faceRoot.size / 2 - 3; radiusY: faceRoot.size / 2 - 3
                startAngle: -90
                sweepAngle: faceRoot.now.getMinutes() * 6
            }
        }
    }

    // Wide digital (ct-faces): the time, the day in amber over the date, and
    // the minutes as an amber bar under them.
    Rectangle {
        antialiasing: true
        visible: faceRoot.face === "wide-digital"
        x: faceRoot.width * 0.14; y: faceRoot.height * 0.76
        width: faceRoot.width * 0.5; height: Math.max(1, 1.5 * faceRoot.unit); radius: height / 2
        color: themePalette.mid
        Rectangle { width: parent.width * faceRoot.now.getMinutes() / 60; height: parent.height; radius: height / 2; antialiasing: true; color: faceRoot.amber }
    }
    Row {
        visible: faceRoot.face === "wide-digital"
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -faceRoot.height * 0.06
        spacing: 6
        Text {
            renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
            text: faceRoot.timeText
            font.pixelSize: faceRoot.height * 0.34
            color: themePalette.text
            anchors.verticalCenter: parent.verticalCenter
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            Text {
                renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
                anchors.horizontalCenter: parent.horizontalCenter
                text: Qt.formatDate(faceRoot.now, "ddd").toUpperCase()
                font.pixelSize: faceRoot.height * 0.2
                font.bold: true
                color: faceRoot.amber
            }
            Text {
                renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
                anchors.horizontalCenter: parent.horizontalCenter
                text: faceRoot.now.getDate()
                font.pixelSize: faceRoot.height * 0.22
                color: themePalette.placeholderText
            }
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
        visible: faceRoot.analog || faceRoot.pressed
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
