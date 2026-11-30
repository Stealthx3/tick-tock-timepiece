// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The tray settings (Configure… in the Tray pie, rule 4.15): every tray app,
// and app by app whether it shows always, only when it needs attention or
// never, and when: per screen, on a schedule or in full screen. The host puts
// it in a window of its own.
//
// It lists the tray apps running now and those with settings kept from
// before, by their stable key (Timepiece.trayKey). It reads and writes the
// Timepiece's trayVisibility, trayFullScreen, trayScreens and traySchedule,
// which the host saves (maintainer decision 40 for the last two).
//
// PLACEHOLDER LOOK: plain Qt Quick Controls in the system style; no plate
// draws this window, and the wording is a placeholder (open point 41).

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: settings

    /// The Timepiece item whose settings these are.
    required property var timepiece

    readonly property var visibilities: [
        { value: "always", label: "Always" },
        { value: "attention", label: "When it needs attention" },
        { value: "never", label: "Never" }
    ]

    /// { key, label, running } for every tray app, running ones first.
    readonly property var apps: {
        const out = []
        const seen = {}
        for (const t of timepiece.trayItems) {
            const key = timepiece.trayKey(t)
            if (seen[key]) continue
            seen[key] = true
            out.push({ key: key, label: t.title || key, running: true })
        }
        const kept = Object.keys(timepiece.trayVisibility).concat(Object.keys(timepiece.trayFullScreen),
                     Object.keys(timepiece.trayScreens), Object.keys(timepiece.traySchedule)).sort()
        for (const key of kept) {
            if (seen[key]) continue
            seen[key] = true
            out.push({ key: key, label: key, running: false })
        }
        return out
    }

    function visibilityOf(key) { return timepiece.trayVisibility[key] || "attention" }
    function setVisibility(key, value) {
        const m = Object.assign({}, timepiece.trayVisibility)
        if (value === "attention") delete m[key] // the default (shell settings list)
        else m[key] = value
        timepiece.trayVisibility = m
    }
    function fullScreenOf(key) { return !!timepiece.trayFullScreen[key] }
    function setFullScreen(key, on) {
        const m = Object.assign({}, timepiece.trayFullScreen)
        if (on) m[key] = true
        else delete m[key]
        timepiece.trayFullScreen = m
    }

    // ---- Per screen (decision 40) ----
    /// Connected screens, then screens kept in a setting but not connected now.
    function screenNamesFor(key) {
        const names = Qt.application.screens.map(sc => sc.name)
        for (const n of (timepiece.trayScreens[key] || []))
            if (names.indexOf(n) < 0) names.push(n)
        return names
    }
    function perScreenOf(key) { return timepiece.trayScreens[key] !== undefined }
    function setPerScreen(key, on) {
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
    readonly property var dayLabels: ["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"] // PLACEHOLDER wording
    /// PLACEHOLDER: the range a new schedule starts with.
    readonly property var newRange: ({ days: [1, 2, 3, 4, 5], from: "09:00", to: "17:00" })
    function scheduleOf(key) { return timepiece.traySchedule[key] !== undefined }
    function rangesOf(key) { return timepiece.controller.trayScheduleRanges(timepiece.traySchedule[key] || "") }
    function setRanges(key, ranges) {
        const m = Object.assign({}, timepiece.traySchedule)
        m[key] = timepiece.controller.trayScheduleText(ranges)
        timepiece.traySchedule = m
    }
    function setSchedule(key, on) {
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
        setRanges(key, ranges)
    }
    function removeRange(key, index) {
        const ranges = rangesOf(key)
        ranges.splice(index, 1)
        if (ranges.length === 0) setSchedule(key, false)
        else setRanges(key, ranges)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        Label {
            text: "Tray apps" // PLACEHOLDER wording
            font.bold: true
        }
        Label {
            visible: settings.apps.length === 0
            text: "No tray apps" // PLACEHOLDER wording
            opacity: 0.6
        }
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 6
            model: settings.apps
            delegate: GridLayout {
                id: row
                required property var modelData
                objectName: "app-" + modelData.key
                width: ListView.view.width
                columns: 2
                Label {
                    Layout.columnSpan: 2
                    text: row.modelData.label + (row.modelData.running ? "" : "  (not running)")
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Label { text: "Shows" }
                ComboBox {
                    objectName: "visibility"
                    model: settings.visibilities
                    textRole: "label"
                    valueRole: "value"
                    currentIndex: settings.visibilities.findIndex(v => v.value === settings.visibilityOf(row.modelData.key))
                    onActivated: (index) => settings.setVisibility(row.modelData.key, settings.visibilities[index].value)
                }
                Label { text: "When" }
                RowLayout {
                    CheckBox {
                        objectName: "fullScreen"
                        text: "In full screen"
                        checked: settings.fullScreenOf(row.modelData.key)
                        onToggled: settings.setFullScreen(row.modelData.key, checked)
                    }
                    CheckBox {
                        objectName: "perScreen"
                        text: "Per screen"
                        checked: settings.perScreenOf(row.modelData.key)
                        onToggled: settings.setPerScreen(row.modelData.key, checked)
                    }
                    CheckBox {
                        objectName: "onSchedule"
                        text: "On a schedule"
                        checked: settings.scheduleOf(row.modelData.key)
                        onToggled: settings.setSchedule(row.modelData.key, checked)
                    }
                }
                // Per screen: the screens its icon may show or peek on.
                Label { text: "Screens"; visible: screens.visible }
                Flow {
                    id: screens
                    objectName: "screens"
                    visible: settings.perScreenOf(row.modelData.key)
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater {
                        model: screens.visible ? settings.screenNamesFor(row.modelData.key) : []
                        delegate: CheckBox {
                            required property string modelData
                            objectName: "screen-" + modelData
                            text: modelData
                            checked: settings.screenChosen(row.modelData.key, modelData)
                            onToggled: settings.setScreenChosen(row.modelData.key, modelData, checked)
                        }
                    }
                }
                // On a schedule: when the visibility above applies; outside
                // these ranges it is When it needs attention.
                Label { text: "Schedule"; visible: schedule.visible; Layout.alignment: Qt.AlignTop }
                ColumnLayout {
                    id: schedule
                    objectName: "schedule"
                    visible: settings.scheduleOf(row.modelData.key)
                    Layout.fillWidth: true
                    Repeater {
                        model: schedule.visible ? settings.rangesOf(row.modelData.key) : []
                        delegate: Flow {
                            id: range
                            required property var modelData
                            required property int index
                            objectName: "range-" + index
                            Layout.fillWidth: true
                            spacing: 4
                            Repeater {
                                model: 7
                                delegate: CheckBox {
                                    required property int index
                                    objectName: "day-" + (index + 1)
                                    text: settings.dayLabels[index]
                                    checked: range.modelData.days.indexOf(index + 1) >= 0
                                    onToggled: settings.editRange(row.modelData.key, range.index,
                                        { days: checked ? range.modelData.days.concat([index + 1])
                                                        : range.modelData.days.filter(d => d !== index + 1) })
                                }
                            }
                            TextField {
                                objectName: "from"
                                text: range.modelData.from
                                inputMask: "99:99"
                                implicitWidth: 64
                                onEditingFinished: if (text !== range.modelData.from) settings.editRange(row.modelData.key, range.index, { from: text })
                            }
                            Label { text: "to" } // PLACEHOLDER wording
                            TextField {
                                objectName: "to"
                                text: range.modelData.to
                                inputMask: "99:99"
                                implicitWidth: 64
                                onEditingFinished: if (text !== range.modelData.to) settings.editRange(row.modelData.key, range.index, { to: text })
                            }
                            Button {
                                objectName: "removeRange"
                                text: "Remove" // PLACEHOLDER wording
                                onClicked: settings.removeRange(row.modelData.key, range.index)
                            }
                        }
                    }
                    Button {
                        objectName: "addRange"
                        text: "Add a time" // PLACEHOLDER wording
                        onClicked: settings.editRange(row.modelData.key, settings.rangesOf(row.modelData.key).length, {})
                    }
                }
            }
        }
    }
}
