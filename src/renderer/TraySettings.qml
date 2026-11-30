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
// Timepiece's trayVisibility and trayFullScreen, which the host saves.
//
// PLACEHOLDER LOOK: plain Qt Quick Controls in the system style; no plate
// draws this window. PLACEHOLDERS (open point): "per screen" (one Timepiece,
// on the primary screen, open point 15) and "on a schedule" (no schedule
// format is designed) show dimmed.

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
        const kept = Object.keys(timepiece.trayVisibility).concat(Object.keys(timepiece.trayFullScreen)).sort()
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
                    CheckBox { text: "Per screen"; enabled: false } // PLACEHOLDER (open point)
                    CheckBox { text: "On a schedule"; enabled: false } // PLACEHOLDER (open point)
                }
            }
        }
    }
}
