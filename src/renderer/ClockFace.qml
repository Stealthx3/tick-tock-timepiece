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
// The colours are Ember's, as the plates draw The Timepiece (pp. 92, 103):
// a dark face, light hands and ticks. PLACEHOLDER LOOK otherwise: plain
// shapes; the faces' drawing belongs to tick-tock-themes (rule 4.9).

import QtQuick
import QtQuick.Shapes

Item {
    id: faceRoot

    property string face: "classic"
    property date now: new Date()
    property bool aiming: false
    property real aimAngle: 0
    property bool pressed: false
    property bool hovered: false
    property color amber: "#f2a516"
    property int handMs: 400

    readonly property bool analog: faceRoot.face === "minimal" || faceRoot.face === "classic" || faceRoot.face === "detailed"
    readonly property real size: Math.min(width, height)
    readonly property real minuteAngle: now.getMinutes() * 6 + now.getSeconds() * 0.1
    readonly property real hourAngle: (now.getHours() % 12) * 30 + now.getMinutes() * 0.5
    function two(n) { return n < 10 ? "0" + n : "" + n }
    readonly property string timeText: two(now.getHours()) + ":" + two(now.getMinutes())

    // Ember (plates pp. 92, 103), until tick-tock-themes exposes the theme.
    QtObject {
        id: ember
        readonly property color base: "#0f1218" // the face
        readonly property color raised: "#1f232b" // the face while pressed
        readonly property color mid: "#5a6170" // ticks and the rim
        readonly property color highlight: "#FFB23F" // the rim while hovered
        readonly property color text: "#e8eaf0"
        readonly property color placeholderText: "#8a909c"
    }

    // The face's plate: a disc, or a capsule for the wide digital faceRoot.
    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: faceRoot.pressed ? ember.raised : ember.base
        border.color: faceRoot.hovered ? ember.highlight : ember.mid
        border.width: faceRoot.hovered ? 2 : 1
    }

    // Classic and detailed: hour ticks; detailed adds minute ticks.
    Repeater {
        model: faceRoot.face === "classic" ? 12 : faceRoot.face === "detailed" ? 60 : 0
        delegate: Rectangle {
            required property int index
            readonly property bool major: faceRoot.face === "classic" || index % 5 === 0
            width: major ? 2 : 1
            height: major ? faceRoot.size * 0.1 : faceRoot.size * 0.05
            x: faceRoot.width / 2 - width / 2
            y: faceRoot.height / 2 - faceRoot.size / 2 + 2
            color: ember.mid
            transform: Rotation {
                origin.x: width / 2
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
            color: ember.text
            x: faceRoot.width / 2 + Math.sin(a) * faceRoot.size * 0.3 - width / 2
            y: faceRoot.height / 2 - Math.cos(a) * faceRoot.size * 0.3 - height / 2
        }
    }
    Text {
        visible: faceRoot.face === "detailed"
        text: faceRoot.now.getDate()
        font.pixelSize: Math.max(6, faceRoot.size * 0.14)
        color: ember.placeholderText
        anchors.horizontalCenter: parent.horizontalCenter
        y: faceRoot.height * 0.62
    }

    // Analog hands. The hour hand hides while the amber hand aims.
    Rectangle {
        visible: faceRoot.analog
        width: 3; height: faceRoot.size * 0.26
        x: faceRoot.width / 2 - width / 2; y: faceRoot.height / 2 - height
        color: ember.text
        opacity: faceRoot.aiming ? 0 : 1
        Behavior on opacity { NumberAnimation { duration: faceRoot.handMs / 2 } }
        transform: Rotation { origin.x: 1.5; origin.y: faceRoot.size * 0.26; angle: faceRoot.hourAngle }
    }
    Rectangle {
        visible: faceRoot.face === "detailed" && !faceRoot.aiming
        width: 1; height: faceRoot.size * 0.4
        x: faceRoot.width / 2; y: faceRoot.height / 2 - height
        color: ember.highlight
        transform: Rotation { origin.x: 0.5; origin.y: faceRoot.size * 0.4; angle: faceRoot.now.getSeconds() * 6 }
    }

    // Digital: the time, and the minutes as an amber arc round the rim.
    Text {
        visible: faceRoot.face === "digital" && !faceRoot.aiming
        anchors.centerIn: parent
        text: faceRoot.timeText
        font.pixelSize: faceRoot.size * 0.26
        color: ember.text
    }
    Shape {
        anchors.fill: parent
        visible: faceRoot.face === "digital" && !faceRoot.pressed
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: faceRoot.amber
            strokeWidth: 2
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

    // Wide digital: time, day and date in the capsule.
    Row {
        visible: faceRoot.face === "wide-digital"
        anchors.centerIn: parent
        spacing: 6
        Text {
            text: faceRoot.timeText
            font.pixelSize: faceRoot.height * 0.34
            color: ember.text
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            text: Qt.formatDate(faceRoot.now, "ddd d MMM")
            font.pixelSize: faceRoot.height * 0.24
            color: ember.placeholderText
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    // The aim hand (analog) or aim pointer (digital): amber, always present
    // (rule 4.3). On the digital faces the minute arc folds into it on press.
    Rectangle {
        objectName: "minuteHand"
        readonly property real len: faceRoot.analog ? faceRoot.size * 0.38 : faceRoot.size * 0.42
        visible: faceRoot.analog || faceRoot.pressed
        width: 2; height: len
        x: faceRoot.width / 2 - width / 2; y: faceRoot.height / 2 - height
        color: faceRoot.amber
        transform: Rotation {
            origin.x: 1; origin.y: faceRoot.size * (faceRoot.analog ? 0.38 : 0.42)
            angle: faceRoot.aiming ? faceRoot.aimAngle : faceRoot.minuteAngle
            Behavior on angle { RotationAnimation { duration: faceRoot.handMs; direction: RotationAnimation.Shortest } }
        }
    }
}
