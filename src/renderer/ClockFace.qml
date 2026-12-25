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
// What changes the clock's shape or look (the fold, another face, the press)
// is a number between 0 and 1 here: `fold` and `weights` come from the same
// transition that moves the clock's outline (Timepiece.qml, `pose`), so the
// plate and what is on it agree in every frame.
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
    /// How far it is folded into the bead (1), which keeps only what is
    /// readable at its size.
    property real fold: 0
    readonly property bool compact: fold >= 0.5
    /// The wide face's bead: how long it is, where its thickness is 44.
    property real beadUnits: 78
    /// How much of each face shows, in the order of `faces`: one of them 1,
    /// and two in between while one becomes the other.
    property var weights: faces.map(f => f === face ? 1 : 0)
    readonly property var faces: ["minimal", "classic", "detailed", "digital", "wide-digital"]
    readonly property real minimalShown: weights[0]
    readonly property real classicShown: weights[1]
    readonly property real detailedShown: weights[2]
    readonly property real digitalShown: weights[3]
    /// The digital faces' time in Sora Light, Ember's clock face (artbook
    /// 5.20 pp. 33-34, 56), where installed; else the system font as before.
    /// By its style name: fonts-sora's files carry wrong weights
    /// (tick-tock-themes docs/fonts.md).
    readonly property bool sora: Qt.fontFamilies().indexOf("Sora") >= 0
    readonly property string clockFamily: sora ? "Sora" : Qt.application.font.family
    readonly property string clockStyle: sora ? "Light" : ""
    /// Sora's figures reach further from their middle than the system
    /// font's, past the round plate's margin at the plate's size: a little
    /// smaller keeps their ink inside it (renderer_test textInsideThePlate).
    readonly property real clockFit: sora ? 0.9 : 1
    readonly property real wideShown: weights[4]
    /// The hands belong to all three analog faces: they stay while one
    /// becomes another.
    readonly property real analogShown: later(minimalShown + classicShown + detailedShown)
    /// Out in the first half of a change, in in the second: two faces' texts
    /// never lie over each other.
    function later(w) { return Math.max(0, Math.min(1, 2 * w - 1)) }
    function mix(a, b, t) { return a + (b - a) * t }
    function mixColor(a, b, t) { return Qt.rgba(mix(a.r, b.r, t), mix(a.g, b.g, t), mix(a.b, b.b, t), mix(a.a, b.a, t)) }
    /// While The Timepiece turns a corner, the pills' angle still to go: the
    /// wide face's capsule turns with them, its text staying upright.
    property real plateAngle: 0
    /// How the time is written, 12 or 24 hours, and the language of the
    /// day's name.
    property TimeFormat format: TimeFormat {}
    // The hand's amber: the theme's accentFill (tick-tock-themes#102; TP-24).
    property color amber: themePalette.accentFill
    property int handMs: 400
    /// The hover ring's fade, in and out (motion studies of 2026-12-16: as
    /// the rings of the icons beside it).
    property int ringMs: 240

    readonly property real size: Math.min(width, height)
    /// Line widths follow the face's size (44 px at zoom 1), so a zoomed
    /// clock keeps its proportions (rule 1.15).
    readonly property real unit: size / 44
    readonly property real minuteAngle: now.getMinutes() * 6 + now.getSeconds() * 0.1
    readonly property real hourAngle: (now.getHours() % 12) * 30 + now.getMinutes() * 0.5
    readonly property string timeText: format.digits(now.getHours(), now.getMinutes())
    /// Before or after noon, with 12 hours: small and muted on the digital
    /// faces, and not in their beads (the maintainer, 2026-12-16).
    readonly property string periodText: format.period(now.getHours())
    readonly property string dayText: now.toLocaleDateString(format.locale, "ddd").toUpperCase()

    /// The amber hand's or pointer's direction: the minutes, or the aim. It
    /// swings from one to the other (rule 4.1), and follows a pointer at once.
    property real handAngle: aiming ? aimAngle : minuteAngle
    Behavior on handAngle {
        id: swing
        // Not for a step too small to see: with a second hand the minutes
        // move 0.1 degrees a second, and a swing for each kept the face
        // drawing for nearly half of every second.
        enabled: !faceRoot.aimTracks && Math.abs((swing.targetValue - faceRoot.handAngle + 540) % 360 - 180) > 0.5
        RotationAnimation { duration: faceRoot.handMs; direction: RotationAnimation.Shortest }
    }
    /// The digital faces' minutes folded into the aim pointer (1) while their
    /// pie is open (rule 4.3, plate p. 92), and back.
    property real press: pressed || aiming ? 1 : 0
    Behavior on press { NumberAnimation { duration: faceRoot.handMs; easing.type: Easing.InOutCubic } }
    /// First the arc or the bar draws in to its own end, then the pointer
    /// leaves from there.
    readonly property real drawnIn: Math.min(1, press / 0.5)
    readonly property real lifted: Math.max(0, press / 0.5 - 1)
    /// Where a ray from the centre meets the plate's outline, `inset` inside
    /// it: on the disc, or on the capsule's straight sides and round ends.
    function onOutline(angle, inset) {
        const a = angle * Math.PI / 180, dx = Math.sin(a), dy = -Math.cos(a)
        const r = size / 2 - inset
        const sx = Math.max(0, width - size) / 2, sy = Math.max(0, height - size) / 2
        let t = r
        if (sx > 0 && Math.abs(dy) > 1e-6 && Math.abs(dx / dy) * r <= sx) t = r / Math.abs(dy)
        else if (sy > 0 && Math.abs(dx) > 1e-6 && Math.abs(dy / dx) * r <= sy) t = r / Math.abs(dx)
        else if (sx + sy > 0) {
            const cx = dx < 0 ? -sx : sx, cy = dy < 0 ? -sy : sy, along = dx * cx + dy * cy
            t = along + Math.sqrt(Math.max(0, along * along - (cx * cx + cy * cy - r * r)))
        }
        return Qt.point(width / 2 + dx * t, height / 2 + dy * t)
    }

    /// Text no wider than maxWidth: a smaller size for a string too long at
    /// `size` (a long day name in some languages).
    component FitText: Text {
        id: fit
        property real size: 10
        property real maxWidth: Infinity
        /// A face's own scale for the size: the clock's Sora figures are
        /// wider and rounder than the system font's (clockFit).
        property real fitScale: 1
        /// How wide it is at `size`.
        readonly property real natural: metrics.advanceWidth * size / metrics.font.pixelSize
        renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
        font.pixelSize: Math.max(1, Math.floor(size * fitScale * Math.min(1, maxWidth / Math.max(1, natural * fitScale))))
        TextMetrics { id: metrics; font.family: fit.font.family; font.styleName: fit.font.styleName; font.weight: fit.font.weight; font.pixelSize: 100; text: fit.text }
    }

    /// AM or PM in the region's words. Some languages' are sentences, long
    /// past what a clock can show: those that would need to shrink below
    /// 70 % are left out here, and the screen reader says them.
    /// On the smallest clocks none is readable, as the day on the round one.
    component Period: FitText {
        readonly property bool readable: text !== "" && natural * 0.7 <= maxWidth && faceRoot.size >= 30
        text: faceRoot.periodText
        color: themePalette.placeholderText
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
        border.color: Qt.alpha(themePalette.mid, themePalette.mid.a * (1 - ring.opacity))
        border.width: 1
        // Hovered it lights amber; the digital bead's minutes arc lies where
        // that ring would be, so there the rim lights in the text's colour.
        Rectangle {
            id: ring
            objectName: "hoverRing"
            readonly property bool arcAtRim: faceRoot.compact && faceRoot.digitalShown >= 0.5
            antialiasing: true
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.color: arcAtRim ? themePalette.placeholderText : themePalette.highlight
            border.width: arcAtRim ? 1 : 2
            opacity: faceRoot.hovered ? 1 : 0
            visible: opacity > 0
            Behavior on opacity {
                enabled: faceRoot.ringMs > 0
                NumberAnimation { duration: faceRoot.ringMs }
            }
        }
    }

    // Classic: hour ticks.
    Repeater {
        model: faceRoot.classicShown > 0 ? 12 : 0
        delegate: Tick {
            angle: 30 * index
            width: 2 * faceRoot.unit; height: faceRoot.size * 0.1
            opacity: faceRoot.later(faceRoot.classicShown)
        }
    }
    component Tick: Rectangle {
        id: tick
        required property int index
        property real angle: 0
        antialiasing: true
        x: faceRoot.width / 2 - width / 2
        y: faceRoot.height / 2 - faceRoot.size / 2 + 2
        color: themePalette.mid
        transform: Rotation { origin.x: tick.width / 2; origin.y: faceRoot.size / 2 - 2; angle: tick.angle }
    }
    // Detailed: hour and minute ticks, numerals at 12, 3, 6 and 9, and the
    // date. In the bead 60 ticks and the numerals run together, so it keeps
    // its hour ticks, with the quarters long and light where the numerals were.
    readonly property real detailedFine: later(detailedShown) * later(1 - fold)
    Repeater {
        model: faceRoot.detailedShown > 0 ? 60 : 0
        delegate: Tick {
            readonly property bool hour: index % 5 === 0
            readonly property bool quarter: index % 15 === 0
            angle: 6 * index
            width: (hour ? (quarter ? 2 : faceRoot.mix(2, 1, faceRoot.fold)) : 1) * faceRoot.unit
            height: faceRoot.size * (quarter ? faceRoot.mix(0.1, 0.16, faceRoot.fold) : hour ? faceRoot.mix(0.1, 0.08, faceRoot.fold) : 0.05)
            color: quarter ? faceRoot.mixColor(themePalette.mid, themePalette.text, faceRoot.fold) : themePalette.mid
            opacity: hour ? faceRoot.later(faceRoot.detailedShown) : faceRoot.detailedFine
            visible: opacity > 0
        }
    }
    Repeater {
        model: faceRoot.detailedShown > 0 ? [12, 3, 6, 9] : []
        delegate: Text {
            required property int modelData
            readonly property real a: (modelData % 12) * 30 * Math.PI / 180
            opacity: faceRoot.detailedFine
            visible: opacity > 0
            text: modelData
            font.pixelSize: Math.max(6, faceRoot.size * 0.16)
            color: themePalette.text
            x: faceRoot.width / 2 + Math.sin(a) * faceRoot.size * 0.3 - width / 2
            y: faceRoot.height / 2 - Math.cos(a) * faceRoot.size * 0.3 - height / 2
        }
    }
    Text {
        renderType: Text.QtRendering // distance-field, gray in the host: no colour fringes (TP-13)
        opacity: faceRoot.detailedFine
        visible: opacity > 0
        text: faceRoot.now.getDate()
        font.pixelSize: Math.max(5, faceRoot.size * 0.11)
        color: themePalette.placeholderText
        // Between the centre and the 3 (ct-faces), clear of the 6.
        x: faceRoot.width / 2 + faceRoot.size * 0.13 - width / 2
        anchors.verticalCenter: parent.verticalCenter
    }

    // Analog hands. The hour hand hides while the amber hand aims.
    Item {
        anchors.fill: parent
        opacity: faceRoot.analogShown
        visible: opacity > 0
        Rectangle {
            id: hourHand
            objectName: "hourHand"
            antialiasing: true
            width: 3 * faceRoot.unit; height: faceRoot.size * 0.26
            x: faceRoot.width / 2 - width / 2; y: faceRoot.height / 2 - height
            color: themePalette.text
            opacity: faceRoot.aiming ? 0 : 1
            Behavior on opacity { NumberAnimation { duration: faceRoot.handMs / 2 } }
            transform: Rotation { origin.x: hourHand.width / 2; origin.y: faceRoot.size * 0.26; angle: faceRoot.hourAngle }
        }
    }
    Rectangle {
        id: secondHand
        objectName: "secondHand"
        antialiasing: true
        opacity: faceRoot.later(faceRoot.detailedShown)
        visible: opacity > 0 && !faceRoot.aiming
        width: Math.max(1, faceRoot.unit); height: faceRoot.size * 0.4
        x: faceRoot.width / 2 - width / 2; y: faceRoot.height / 2 - height
        color: themePalette.highlight
        transform: Rotation { origin.x: secondHand.width / 2; origin.y: faceRoot.size * 0.4; angle: faceRoot.now.getSeconds() * 6 }
    }

    // Digital: the time, and the minutes as an amber arc round the rim. In the
    // bead the time alone, larger, with the arc nearer the rim. Smaller than
    // its usual size the arc thins with the face, clear of the digits. The
    // time stays while it aims (plate p. 92).
    readonly property real arcInset: Math.min(3, mix(3, 2.4, fold) * unit)
    readonly property real arcWidth: Math.max(Math.min(2, 2.2 * unit), 1.7 * unit)
    FitText {
        objectName: "digitalTime"
        opacity: faceRoot.later(faceRoot.digitalShown)
        visible: opacity > 0
        anchors.centerIn: parent
        text: faceRoot.timeText
        font.family: faceRoot.clockFamily
        font.styleName: faceRoot.clockStyle
        fitScale: faceRoot.clockFit
        size: faceRoot.size * faceRoot.mix(0.26, 0.3, faceRoot.fold)
        maxWidth: faceRoot.size * faceRoot.mix(0.78, 0.74, faceRoot.fold)
        color: themePalette.text
    }
    FitText {
        objectName: "digitalDay"
        opacity: faceRoot.later(faceRoot.digitalShown) * faceRoot.later(1 - faceRoot.fold)
        visible: opacity > 0 && faceRoot.size >= 30
        anchors.horizontalCenter: parent.horizontalCenter
        y: faceRoot.height / 2 + faceRoot.size * 0.14
        text: faceRoot.dayText + " " + faceRoot.now.getDate()
        size: Math.max(5, faceRoot.size * 0.11)
        maxWidth: faceRoot.size * 0.56
        font.bold: true
        color: themePalette.placeholderText
    }
    // Over the digits, as the day is under them and as large: in the
    // day's own line all of it would shrink past reading.
    Period {
        objectName: "digitalPeriod"
        opacity: faceRoot.later(faceRoot.digitalShown) * faceRoot.later(1 - faceRoot.fold)
        visible: readable && opacity > 0
        anchors.horizontalCenter: parent.horizontalCenter
        y: faceRoot.height / 2 - faceRoot.size * 0.16 - baselineOffset
        size: Math.max(5, faceRoot.size * 0.11)
        maxWidth: faceRoot.size * 0.44
        font.bold: true
    }
    Shape {
        objectName: "minutesArc"
        anchors.fill: parent
        opacity: faceRoot.later(faceRoot.digitalShown)
        visible: opacity > 0 && faceRoot.drawnIn < 1
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            id: arc
            readonly property real sweep: faceRoot.now.getMinutes() * 6
            strokeColor: faceRoot.amber
            strokeWidth: faceRoot.arcWidth
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: faceRoot.width / 2; centerY: faceRoot.height / 2
                radiusX: faceRoot.size / 2 - faceRoot.arcInset; radiusY: radiusX
                startAngle: -90 + arc.sweep * faceRoot.drawnIn
                sweepAngle: arc.sweep * (1 - faceRoot.drawnIn)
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
        readonly property real units: faceRoot.mix(104, faceRoot.beadUnits, faceRoot.fold)
        readonly property real u: Math.min(faceRoot.size / 44, along / units)
        // Half way round a corner the capsule lies the other way.
        readonly property bool tall: (faceRoot.height > faceRoot.width) !== (Math.abs(faceRoot.plateAngle) > 45)
        anchors.centerIn: parent
        width: (tall ? 44 : units) * u; height: (tall ? units : 44) * u
        visible: opacity > 0
        // The text goes from lying to standing while it is out of sight: at 45
        // degrees round a corner, and where the outline is nearly as wide as
        // it is tall (the bead settling onto another edge, another face).
        opacity: faceRoot.later(faceRoot.wideShown)
                 * Math.max(0, Math.min(1, 2 * Math.abs(Math.cos(faceRoot.plateAngle * Math.PI / 90)) - 1))
                 * Math.max(0, Math.min(1, (along / Math.max(1, faceRoot.size) - 1.3) / 0.4))
        readonly property real fold: faceRoot.fold
        /// The room AM or PM takes beside the lying time; none in the bead.
        readonly property real periodWidth: flatPeriod.readable ? (flatPeriod.width + 2 * u) * (1 - fold) : 0
        /// The end of the minutes on the bar, where the aim pointer leaves.
        readonly property point lead: {
            const bar = tall ? tallBar : flatBar
            return Qt.point(x + bar.x + bar.width * faceRoot.now.getMinutes() / 60, y + bar.y + bar.height / 2)
        }

        component Digits: FitText {
            /// The middle of its box's digits, in the capsule's units.
            property real middle: 0
            color: themePalette.text
            font.family: faceRoot.clockFamily
            font.styleName: faceRoot.clockStyle
            fitScale: faceRoot.clockFit
            readonly property real digitHeight: digit.tightBoundingRect.height * font.pixelSize / 100
            y: middle * wideFace.u - baselineOffset + digitHeight / 2
            TextMetrics { id: digit; font.family: faceRoot.clockFamily; font.styleName: faceRoot.clockStyle; font.pixelSize: 100; text: "0" }
        }
        component MinutesBar: Rectangle {
            objectName: "minutesBar"
            antialiasing: true
            height: Math.max(1, 1.5 * wideFace.u); radius: height / 2
            color: themePalette.mid
            Rectangle {
                readonly property real lead: parent.width * faceRoot.now.getMinutes() / 60
                x: lead * faceRoot.drawnIn; width: lead * (1 - faceRoot.drawnIn)
                height: parent.height; radius: height / 2; antialiasing: true; color: faceRoot.amber
            }
        }

        // Lying: the time beside the day and date; in the bead the time
        // alone, larger and in the middle.
        Digits {
            id: flatTime
            objectName: "wideTime"
            visible: !wideFace.tall
            x: faceRoot.mix((wideFace.width - width - wideFace.periodWidth - 6 * wideFace.u - flatDate.width) / 2 + (faceRoot.format.periodFirst ? wideFace.periodWidth : 0),
                            (wideFace.width - width) / 2, wideFace.fold)
            middle: faceRoot.mix(19.8, 20, wideFace.fold)
            text: faceRoot.timeText
            size: faceRoot.mix(15, 22, wideFace.fold) * wideFace.u
            maxWidth: (wideFace.units - 20) * wideFace.u
        }
        // AM or PM beside it on the same line, in what room the day leaves.
        Period {
            id: flatPeriod
            objectName: "widePeriod"
            visible: !wideFace.tall && readable && opacity > 0
            opacity: faceRoot.later(1 - wideFace.fold)
            x: faceRoot.format.periodFirst ? flatTime.x - width - 2 * wideFace.u : flatTime.x + flatTime.width + 2 * wideFace.u
            y: flatTime.y + flatTime.baselineOffset - baselineOffset
            size: 7 * wideFace.u
            maxWidth: 40 * wideFace.u - Math.min(32 * wideFace.u, Math.max(flatDay.natural, flatDayDate.natural))
        }
        Column {
            id: flatDate
            visible: !wideFace.tall && opacity > 0
            opacity: faceRoot.later(1 - wideFace.fold)
            x: flatTime.x + flatTime.width + (faceRoot.format.periodFirst ? 0 : wideFace.periodWidth) + 6 * wideFace.u
            y: 19.36 * wideFace.u - height / 2
            FitText {
                id: flatDay
                objectName: "wideDay"
                anchors.horizontalCenter: parent.horizontalCenter
                text: faceRoot.dayText
                size: 8.8 * wideFace.u
                // Beside the growing time there is less and less room.
                maxWidth: Math.min(32 * wideFace.u, wideFace.width - flatDate.x - 5 * wideFace.u)
                font.bold: true
                color: faceRoot.amber
            }
            FitText {
                id: flatDayDate
                objectName: "wideDate"
                anchors.horizontalCenter: parent.horizontalCenter
                text: faceRoot.now.getDate()
                size: 9.7 * wideFace.u
                color: themePalette.placeholderText
            }
        }
        MinutesBar {
            id: flatBar
            visible: !wideFace.tall
            x: faceRoot.mix(14.56, faceRoot.beadUnits / 2 - 27, wideFace.fold) * wideFace.u; y: faceRoot.mix(33.44, 35, wideFace.fold) * wideFace.u
            width: faceRoot.mix(52, 54, wideFace.fold) * wideFace.u
        }

        // Standing: the hours over the minutes, then the bar, the day and the
        // date; in the bead larger digits and the bar. With 12 hours AM or PM
        // has a line of its own under the minutes, and the rest moves apart
        // for it.
        readonly property real forPeriod: tallPeriod.readable ? 1 : 0
        Digits {
            objectName: "tallHours"
            visible: wideFace.tall
            anchors.horizontalCenter: parent.horizontalCenter
            middle: faceRoot.mix(24 - 2.5 * wideFace.forPeriod, faceRoot.beadUnits / 2 - 17, wideFace.fold)
            text: faceRoot.format.hours(faceRoot.now.getHours())
            size: faceRoot.mix(22, 25, wideFace.fold) * wideFace.u
            maxWidth: 34 * wideFace.u
        }
        Digits {
            objectName: "tallMinutes"
            visible: wideFace.tall
            anchors.horizontalCenter: parent.horizontalCenter
            middle: faceRoot.mix(45 - 4 * wideFace.forPeriod, faceRoot.beadUnits / 2 + 8, wideFace.fold)
            text: faceRoot.format.two(faceRoot.now.getMinutes())
            size: faceRoot.mix(22, 25, wideFace.fold) * wideFace.u
            maxWidth: 34 * wideFace.u
        }
        Period {
            id: tallPeriod
            objectName: "tallPeriod"
            visible: wideFace.tall && readable && opacity > 0
            opacity: faceRoot.later(1 - wideFace.fold)
            anchors.horizontalCenter: parent.horizontalCenter
            y: faceRoot.mix(57.5, faceRoot.beadUnits / 2 + 22, wideFace.fold) * wideFace.u - baselineOffset
            size: 7 * wideFace.u
            maxWidth: 30 * wideFace.u
        }
        MinutesBar {
            id: tallBar
            visible: wideFace.tall
            anchors.horizontalCenter: parent.horizontalCenter
            y: faceRoot.mix(57.5 + 3.5 * wideFace.forPeriod, faceRoot.beadUnits / 2 + 23, wideFace.fold) * wideFace.u
            width: 26 * wideFace.u
        }
        // They move down with the bar as they go.
        Digits {
            objectName: "tallDay"
            visible: wideFace.tall && opacity > 0
            opacity: faceRoot.later(1 - wideFace.fold)
            anchors.horizontalCenter: parent.horizontalCenter
            middle: faceRoot.mix(69 + 2.5 * wideFace.forPeriod, faceRoot.beadUnits / 2 + 32, wideFace.fold)
            text: faceRoot.dayText
            size: 10.5 * wideFace.u
            maxWidth: faceRoot.mix(34, 10, wideFace.fold) * wideFace.u
            font.bold: true
            color: faceRoot.amber
        }
        Digits {
            objectName: "tallDate"
            visible: wideFace.tall && opacity > 0
            opacity: faceRoot.later(1 - wideFace.fold)
            anchors.horizontalCenter: parent.horizontalCenter
            middle: faceRoot.mix(82.5 + 2 * wideFace.forPeriod, faceRoot.beadUnits / 2 + 41, wideFace.fold)
            text: faceRoot.now.getDate()
            size: faceRoot.mix(12, 2, wideFace.fold) * wideFace.u
            maxWidth: 26 * wideFace.u
            color: themePalette.placeholderText
        }
    }

    // The digital faces' aim pointer (plate p. 92): a small amber triangle on
    // the plate's outline, where a line from the centre to the aim crosses it.
    // It leaves from the end of the minutes, on the arc or on the bar, and
    // goes back there.
    Shape {
        id: pointer
        objectName: "aimPointer"
        readonly property real depth: 5 * faceRoot.unit
        readonly property point there: faceRoot.onOutline(faceRoot.handAngle, 2 * faceRoot.unit + depth / 2)
        readonly property real away: faceRoot.wideShown >= 0.5 ? faceRoot.lifted : 1
        x: faceRoot.mix(wideFace.lead.x, there.x, away) - width / 2
        y: faceRoot.mix(wideFace.lead.y, there.y, away) - height / 2
        width: 5 * faceRoot.unit; height: depth
        rotation: faceRoot.handAngle
        scale: Math.max(0.01, faceRoot.lifted)
        opacity: faceRoot.later(faceRoot.digitalShown + faceRoot.wideShown)
        visible: opacity > 0 && faceRoot.lifted > 0
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: faceRoot.amber
            strokeColor: "transparent"
            strokeWidth: -1
            startX: pointer.width / 2; startY: 0
            PathLine { x: pointer.width; y: pointer.height }
            PathLine { x: 0; y: pointer.height }
            PathLine { x: pointer.width / 2; y: 0 }
        }
    }

    // The hands' amber hub (ct-faces).
    Rectangle {
        antialiasing: true
        opacity: faceRoot.analogShown
        visible: opacity > 0
        z: 1
        anchors.centerIn: parent
        width: 5 * faceRoot.unit; height: width; radius: width / 2
        color: faceRoot.amber
    }
    // The analog faces' aim hand: amber, always present (rule 4.3).
    Rectangle {
        id: minuteHand
        objectName: "minuteHand"
        antialiasing: true
        opacity: faceRoot.analogShown
        visible: opacity > 0
        width: 2 * faceRoot.unit; height: faceRoot.size * 0.38
        x: faceRoot.width / 2 - width / 2; y: faceRoot.height / 2 - height
        color: faceRoot.amber
        transform: Rotation { origin.x: minuteHand.width / 2; origin.y: faceRoot.size * 0.38; angle: faceRoot.handAngle }
    }
}
