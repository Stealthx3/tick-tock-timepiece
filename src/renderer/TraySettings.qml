// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The tray settings (Configure… in the Timepiece pie, rule 4.15): every tray app,
// "(not running)" beside a closed one, and app by app:
//   Shows: Always, When it needs attention, Never (an app with none set
//          shows what Plasma's system tray gives it);
//   When: Always, Per screen, On a schedule (one choice; maintainer decision
//         40), the row opening its screens or its time ranges in place;
//   In full screen: a switch of its own (rule 4.20).
// The host puts it in a window of its own, titled "Tray settings".
//
// It lists the tray apps running now and those with settings kept from
// before, by their stable key (Timepiece.trayKey). It reads and writes the
// Timepiece's trayVisibility, trayFullScreen, trayScreens and traySchedule,
// which the host saves.
//
// The layout and wording are plate p. 98's (artbook 5.13; final): columns
// App, Shows, When, In full screen; time ranges as "09:00 – 17:30" with
// weekday dots, amber when chosen; screens as chips, amber when chosen;
// "+ Add a time range". Colours and sizes stay here until tick-tock-themes
// exposes them. PLACEHOLDER: a new schedule's first range, weekdays 09:00
// to 17:00 (the plate draws 09:00 to 17:30 as an example only).

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import org.ticktock.themes

Pane {
    id: settings

    /// The Timepiece item whose settings these are.
    required property var timepiece

    // Plate p. 98's colours (Ember).
    // The active theme's colours (tick-tock-themes' ThemePalette).
    ThemePalette { id: themePalette }
    readonly property color amber: themePalette.highlight
    readonly property color panel: themePalette.window
    readonly property color raised: themePalette.button
    readonly property color line: Qt.rgba(themePalette.text.r, themePalette.text.g, themePalette.text.b, 0.10)
    readonly property color ink: themePalette.text
    readonly property color dim: themePalette.placeholderText

    padding: 0
    background: Rectangle { color: settings.panel }
    palette.window: panel
    palette.windowText: ink
    palette.base: raised
    palette.alternateBase: raised
    palette.text: ink
    palette.button: raised
    palette.buttonText: ink
    palette.highlight: amber
    palette.highlightedText: themePalette.highlightedText
    palette.mid: line
    palette.placeholderText: dim

    readonly property var visibilities: [
        { value: "always", label: "Always" },
        { value: "attention", label: "When it needs attention" },
        { value: "never", label: "Never" }
    ]
    readonly property var whens: [
        { value: "always", label: "Always" },
        { value: "screens", label: "Per screen" },
        { value: "schedule", label: "On a schedule" }
    ]

    /// { key, label, icon, running, status } for the status glyphs backed
    /// by hardware ("status:<id>", the maintainer, 2026-12-13), then every
    /// tray app, running ones first.
    readonly property var apps: {
        const out = []
        const seen = {}
        for (const s of timepiece.statusItems) {
            if (timepiece.hardwareGlyphs[s.id] === undefined) continue
            const key = "status:" + s.id
            seen[key] = true
            out.push({ key: key, label: s.label, icon: timepiece.bandIcon({ kind: "status", id: s.id }), running: true, status: true })
        }
        for (const t of timepiece.trayItems) {
            const key = timepiece.trayKey(t)
            if (seen[key]) continue
            seen[key] = true
            out.push({ key: key, label: t.title || key, icon: t.icon || "", running: true })
        }
        const kept = Object.keys(timepiece.trayVisibility).concat(Object.keys(timepiece.trayFullScreen),
                     Object.keys(timepiece.trayScreens), Object.keys(timepiece.traySchedule)).sort()
        for (const key of kept) {
            if (seen[key] || key.startsWith("status:")) continue
            seen[key] = true
            out.push({ key: key, label: key, icon: "", running: false })
        }
        return out
    }

    /// An app with no setting of its own shows what it inherits
    /// (Timepiece.trayDefault); the box says what applies and why, and
    /// picks no choice until one is made (inheritedLabel).
    function visibilityOf(key) {
        if (key.startsWith("status:")) return timepiece.trayVisibility[key] || timepiece.statusDefault(key.slice(7)).visibility
        return timepiece.trayVisibility[key] || timepiece.trayDefaultVisibility(key)
    }
    function hasOwnVisibility(key) { return timepiece.trayVisibility[key] !== undefined }
    /// The wording for an inherited visibility (the maintainer, 2026-12-13).
    function inheritedLabel(key) {
        if (key.startsWith("status:")) {
            switch (timepiece.statusDefault(key.slice(7)).source) {
            case "hardware": return "Shown (hardware present)"
            case "no-hardware": return "Hidden (no hardware)"
            case "plasma-hidden": return "Hidden (Plasma's tray)"
            default: return "When it needs attention (default)"
            }
        }
        switch (timepiece.trayDefault(key).source) {
        case "plasma-shown": return "Shown (Plasma's tray)"
        case "plasma-hidden": return "Hidden (Plasma's tray)"
        case "app-shown": return "Shown (default)"
        case "plasma-rule": return "While active (Plasma's tray)"
        default: return "When it needs attention (default)"
        }
    }
    function setVisibility(key, value) {
        // A choice is kept, so it no longer follows the default.
        const m = Object.assign({}, timepiece.trayVisibility)
        m[key] = value
        timepiece.trayVisibility = m
    }
    function fullScreenOf(key) { return !!timepiece.trayFullScreen[key] }
    function setFullScreen(key, on) {
        const m = Object.assign({}, timepiece.trayFullScreen)
        if (on) m[key] = true
        else delete m[key]
        timepiece.trayFullScreen = m
    }

    // ---- When: one of Always, Per screen, On a schedule ----
    function whenOf(key) { return scheduleOf(key) ? "schedule" : perScreenOf(key) ? "screens" : "always" }
    function setWhen(key, value) {
        if (value === whenOf(key)) return
        setPerScreen(key, value === "screens")
        setSchedule(key, value === "schedule")
    }

    // ---- Per screen (decision 40) ----
    /// Connected screens, then screens kept in a setting but not connected now.
    function screenNamesFor(key) {
        const names = Qt.application.screens.map(sc => sc.name)
        for (const n of (timepiece.trayScreens[key] || []))
            if (names.indexOf(n) < 0) names.push(n)
        return names
    }
    /// "Screen 1 · DELL U2720Q" (plate p. 98): its number and model, or its
    /// connector name when it has no model or is not connected.
    function screenLabel(name) {
        const list = Qt.application.screens
        for (let i = 0; i < list.length; ++i) {
            if (list[i].name === name) return "Screen " + (i + 1) + " · " + (list[i].model || name)
        }
        return name
    }
    function perScreenOf(key) { return timepiece.trayScreens[key] !== undefined }
    function setPerScreen(key, on) {
        if (on === perScreenOf(key)) return
        const m = Object.assign({}, timepiece.trayScreens)
        if (on) m[key] = Qt.application.screens.map(sc => sc.name) // starts as every connected screen
        else delete m[key]
        timepiece.trayScreens = m
    }
    function screenChosen(key, name) { return (timepiece.trayScreens[key] || []).indexOf(name) >= 0 }
    function setScreenChosen(key, name, on) {
        const m = Object.assign({}, timepiece.trayScreens)
        const list = (m[key] || []).filter(n => n !== name)
        if (on) list.push(name)
        m[key] = list
        timepiece.trayScreens = m
    }

    // ---- On a schedule (decision 40) ----
    /// The weekday dots' letters, Monday first (plate p. 98).
    /// One end of a time range, written as the clock writes the time (the
    /// maintainer, 2026-12-16) and stored as "HH:MM".
    component TimeField: TextField {
        id: field
        property string stored: ""
        signal chosen(string time)
        readonly property TimeFormat format: settings.timepiece.timeFormat
        // A real time only (TP-25), judged once it is typed: a mask with a
        // check at every key refused a new time typed over the old one.
        text: format.fromStored(stored)
        color: settings.ink
        background: null
        horizontalAlignment: Text.AlignHCenter
        // Its own, not the style's: Breeze's cut the first digit off.
        leftPadding: 8; rightPadding: 8
        implicitWidth: Math.max(52, Math.ceil(contentWidth) + leftPadding + rightPadding + 2)
        onEditingFinished: {
            const time = format.toStored(text)
            if (time !== "" && time !== stored) chosen(time)
            else text = Qt.binding(() => format.fromStored(stored)) // no time, or the same one in other words
        }
    }
    /// A box with a list of choices (plate p. 98), drawn whole here: Plasma's
    /// control styles draw the text in the box's background, or in their own
    /// colours, so a background of our own left it empty or unreadable.
    component ChoiceBox: ComboBox {
        id: box
        property bool narrows: false // amber: it narrows when the icon shows
        implicitHeight: 32
        textRole: "label"
        valueRole: "value"
        leftPadding: 13; rightPadding: 34; topPadding: 0; bottomPadding: 0
        contentItem: Label {
            objectName: "chosen"
            text: box.displayText
            color: settings.ink
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }
        indicator: Shape {
            x: box.width - width - 10
            y: (box.height - height) / 2
            width: 10; height: 6
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: settings.ink; strokeWidth: 1.5; fillColor: "transparent"
                capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
                startX: 0; startY: 0
                PathLine { x: 5; y: 5 }
                PathLine { x: 10; y: 0 }
            }
        }
        background: Rectangle {
            antialiasing: true
            radius: 6
            color: box.narrows ? Qt.rgba(settings.amber.r, settings.amber.g, settings.amber.b, 0.12) : settings.raised
            border.color: box.narrows || box.visualFocus ? settings.amber : settings.line
        }
    }
    readonly property var dayLetters: ["M", "T", "W", "T", "F", "S", "S"]
    /// PLACEHOLDER: the range a new schedule starts with.
    readonly property var newRange: ({ days: [1, 2, 3, 4, 5], from: "09:00", to: "17:00" })
    function scheduleOf(key) { return timepiece.traySchedule[key] !== undefined }
    /// The ranges as plain JavaScript objects. On Qt 6.8 the controller's
    /// QVariantList comes as a sequence whose elements are copies, so an edit
    /// to ranges[i] would be lost; copied out, they can be changed in place.
    function rangesOf(key) {
        return Array.from(timepiece.controller.trayScheduleRanges(timepiece.traySchedule[key] || ""),
                          r => ({ days: Array.from(r.days), from: r.from, to: r.to }))
    }
    function setRanges(key, ranges) {
        const m = Object.assign({}, timepiece.traySchedule)
        m[key] = timepiece.controller.trayScheduleText(ranges)
        timepiece.traySchedule = m
    }
    function setSchedule(key, on) {
        if (on === scheduleOf(key)) return
        if (on) {
            setRanges(key, [newRange])
        } else {
            const m = Object.assign({}, timepiece.traySchedule)
            delete m[key]
            timepiece.traySchedule = m
        }
    }
    function editRange(key, index, change) {
        const ranges = rangesOf(key)
        if (index >= ranges.length) ranges.push(Object.assign({}, newRange))
        Object.assign(ranges[index], change)
        // A range left with no weekdays goes (the dots are its only control).
        if (ranges[index].days.length === 0) ranges.splice(index, 1)
        if (ranges.length === 0) setSchedule(key, false)
        else setRanges(key, ranges)
    }

    /// Takes a range out (tests; a range also goes when its last day is
    /// taken off, as the plate has no remove button).
    function removeRange(key, index) {
        const ranges = rangesOf(key)
        ranges.splice(index, 1)
        if (ranges.length === 0) setSchedule(key, false)
        else setRanges(key, ranges)
    }

    // Column widths, in the plate's proportions for a 1040 px window (App
    // takes the rest).
    readonly property int showsWidth: 240
    readonly property int whenWidth: 240
    readonly property int fullWidth: 112

    // Esc closes the window, as in any dialog (LW-37).
    Shortcut {
        sequences: [StandardKey.Cancel]
        onActivated: if (settings.Window.window) settings.Window.window.close()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 6

        // The column heads.
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16; Layout.rightMargin: 16
            spacing: 24
            Repeater {
                model: [{ t: "APP", w: -1 }, { t: "SHOWS", w: settings.showsWidth }, { t: "WHEN", w: settings.whenWidth },
                        { t: "IN FULL SCREEN", w: settings.fullWidth }]
                delegate: Label {
                    required property var modelData
                    text: modelData.t
                    color: settings.dim
                    font.pixelSize: 11; font.letterSpacing: 1.5; font.weight: Font.DemiBold
                    Layout.fillWidth: modelData.w < 0
                    Layout.preferredWidth: modelData.w < 0 ? -1 : modelData.w
                    horizontalAlignment: modelData.w === settings.fullWidth ? Text.AlignRight : Text.AlignLeft
                }
            }
        }
        Label {
            visible: settings.apps.length === 0
            text: "No tray apps" // PLACEHOLDER wording (the plate has no empty state)
            color: settings.dim
            Layout.leftMargin: 16
        }
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 8
            model: settings.apps
            delegate: Rectangle {
                antialiasing: true
                id: row
                required property var modelData
                readonly property string key: modelData.key
                readonly property string when: settings.whenOf(key)
                objectName: "app-" + key
                width: ListView.view.width
                height: body.implicitHeight + 24
                radius: 10
                // A row with its screens or ranges open stands out (plate p. 98).
                color: when !== "always" ? settings.raised : "transparent"

                ColumnLayout {
                    id: body
                    anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                    anchors.margins: 12; anchors.leftMargin: 16; anchors.rightMargin: 16
                    spacing: 12
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 24
                        // App: its icon on a small tile, its name, "(not running)".
                        // It takes what the other columns leave, the same in
                        // every row, so the columns line up.
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.minimumWidth: 0
                            clip: true
                            spacing: 14
                            Rectangle {
                                antialiasing: true
                                width: 36; height: 36; radius: 8
                                color: settings.raised
                                border.color: settings.line
                                Image {
                                    id: appIcon
                                    anchors.centerIn: parent
                                    width: 20; height: 20
                                    sourceSize: Qt.size(20, 20)
                                    source: row.modelData.icon ? "image://icon/" + row.modelData.icon : ""
                                    visible: status === Image.Ready
                                }
                                Label {
                                    anchors.centerIn: parent
                                    visible: !appIcon.visible
                                    text: row.modelData.label.charAt(0)
                                    color: settings.dim
                                }
                            }
                            Label {
                                text: row.modelData.label
                                color: row.modelData.running ? settings.ink : settings.dim
                                font.pixelSize: 17; font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                                Layout.maximumWidth: implicitWidth
                                // Whole unless the column is very narrow (LW-37).
                                Layout.minimumWidth: Math.min(implicitWidth, 200)
                            }
                            Label {
                                // Takes the slack, so the name keeps its width.
                                text: row.modelData.running ? "" : "(not running)"
                                color: settings.dim
                                font.pixelSize: 14
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                            }
                        }
                        ChoiceBox {
                            objectName: "visibility"
                            Accessible.name: row.modelData.label + ": Shows" // TP-16
                            Layout.preferredWidth: settings.showsWidth
                            model: settings.visibilities
                            // No setting of its own: no choice picked, and
                            // the box says what it inherits.
                            currentIndex: settings.hasOwnVisibility(row.key)
                                          ? settings.visibilities.findIndex(v => v.value === settings.visibilityOf(row.key)) : -1
                            displayText: currentIndex < 0 ? settings.inheritedLabel(row.key) : currentText
                            onActivated: (index) => settings.setVisibility(row.key, settings.visibilities[index].value)
                        }
                        ChoiceBox {
                            objectName: "when"
                            // A status glyph has no schedule or screens: kept
                            // in place, out of sight, so the columns line up.
                            enabled: !row.modelData.status
                            opacity: row.modelData.status ? 0 : 1
                            Accessible.name: row.modelData.label + ": When"
                            Layout.preferredWidth: settings.whenWidth
                            model: settings.whens
                            currentIndex: settings.whens.findIndex(v => v.value === row.when)
                            onActivated: (index) => settings.setWhen(row.key, settings.whens[index].value)
                            // Amber while it narrows when (plate p. 98).
                            narrows: row.when !== "always"
                        }
                        Item {
                            Layout.preferredWidth: settings.fullWidth
                            implicitHeight: full.implicitHeight
                            Switch {
                                id: full
                                objectName: "fullScreen"
                                enabled: !row.modelData.status
                                opacity: row.modelData.status ? 0 : 1
                                Accessible.name: row.modelData.label + ": In full screen"
                                anchors.right: parent.right
                                checked: settings.fullScreenOf(row.key)
                                onToggled: settings.setFullScreen(row.key, checked)
                            }
                        }
                    }

                    // Per screen: its screens as chips, under When.
                    ColumnLayout {
                        id: screens
                        objectName: "screens"
                        visible: row.when === "screens"
                        Layout.alignment: Qt.AlignRight
                        Layout.preferredWidth: settings.whenWidth + 24 + settings.fullWidth
                        spacing: 8
                        Label { text: "Screens"; color: settings.dim; font.pixelSize: 13 }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 12
                            Repeater {
                                model: screens.visible ? settings.screenNamesFor(row.key) : []
                                delegate: AbstractButton {
                                    id: chip
                                    required property string modelData
                                    readonly property bool chosen: settings.screenChosen(row.key, modelData)
                                    objectName: "screen-" + modelData
                                    text: settings.screenLabel(modelData) // its name for screen readers (TP-16)
                                    checkable: true
                                    checked: chosen
                                    padding: 10; leftPadding: 20; rightPadding: 20
                                    contentItem: Label {
                                        text: settings.screenLabel(chip.modelData)
                                        color: chip.chosen ? settings.amber : settings.ink
                                        font.pixelSize: 13; font.weight: Font.DemiBold
                                    }
                                    background: Rectangle {
                                        antialiasing: true
                                        radius: height / 2
                                        color: chip.chosen ? Qt.rgba(settings.amber.r, settings.amber.g, settings.amber.b, 0.12) : settings.raised
                                        border.color: chip.chosen ? settings.amber : settings.line
                                    }
                                    onToggled: settings.setScreenChosen(row.key, modelData, checked)
                                }
                            }
                        }
                    }

                    // On a schedule: its time ranges with weekday dots, under When.
                    ColumnLayout {
                        id: schedule
                        objectName: "schedule"
                        visible: row.when === "schedule"
                        Layout.alignment: Qt.AlignRight
                        Layout.preferredWidth: settings.whenWidth + 24 + settings.fullWidth
                        spacing: 8
                        Label { text: "Time ranges"; color: settings.dim; font.pixelSize: 13 }
                        Repeater {
                            model: schedule.visible ? settings.rangesOf(row.key) : []
                            delegate: RowLayout {
                                id: range
                                required property var modelData
                                required property int index
                                objectName: "range-" + index
                                spacing: 22
                                // The time pill: "09:00 – 17:30", each end editable.
                                Rectangle {
                                    antialiasing: true
                                    implicitWidth: times.implicitWidth + 24
                                    implicitHeight: 40
                                    radius: 6
                                    color: settings.raised
                                    border.color: settings.line
                                    RowLayout {
                                        id: times
                                        anchors.centerIn: parent
                                        spacing: 2
                                        TimeField {
                                            objectName: "from"
                                            Accessible.name: "From"
                                            stored: range.modelData.from
                                            onChosen: (time) => settings.editRange(row.key, range.index, { from: time })
                                        }
                                        Label { text: "–"; color: settings.ink }
                                        TimeField {
                                            objectName: "to"
                                            Accessible.name: "To"
                                            stored: range.modelData.to
                                            onChosen: (time) => settings.editRange(row.key, range.index, { to: time })
                                        }
                                    }
                                }
                                // The weekday dots, amber when chosen.
                                Row {
                                    spacing: 7
                                    Repeater {
                                        model: 7
                                        delegate: AbstractButton {
                                            id: dot
                                            required property int index
                                            readonly property bool chosen: range.modelData.days.indexOf(index + 1) >= 0
                                            objectName: "day-" + (index + 1)
                                            // The whole weekday for screen readers:
                                            // the letters repeat (T, S) (TP-16).
                                            text: Qt.locale().dayName((index + 1) % 7)
                                            Accessible.checkable: true
                                            Accessible.checked: chosen
                                            width: 28; height: 28
                                            onClicked: settings.editRange(row.key, range.index,
                                                { days: chosen ? range.modelData.days.filter(d => d !== index + 1)
                                                               : range.modelData.days.concat([index + 1]) })
                                            contentItem: Label {
                                                text: settings.dayLetters[dot.index]
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                                color: dot.chosen ? themePalette.highlightedText : settings.dim
                                                font.pixelSize: 12; font.weight: Font.Bold
                                            }
                                            background: Rectangle {
                                                antialiasing: true
                                                radius: width / 2
                                                color: dot.chosen ? settings.amber : settings.raised
                                                border.color: dot.chosen ? settings.amber : settings.line
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        AbstractButton {
                            objectName: "addRange"
                            text: "+ Add a time range"
                            padding: 2
                            contentItem: Label {
                                text: "+ Add a time range"
                                color: settings.amber
                                font.pixelSize: 14; font.weight: Font.DemiBold
                            }
                            background: null
                            onClicked: settings.editRange(row.key, settings.rangesOf(row.key).length, {})
                        }
                    }
                }
            }
        }
    }
}
