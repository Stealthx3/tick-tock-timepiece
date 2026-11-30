// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Timepiece's layer-shell surface (main.cpp sets it up): transparent,
// covering its screen, with The Timepiece drawn where it sits. Configure… in
// the Tray pie opens the tray settings in an ordinary window (rule 4.15).

import QtQuick
import org.ticktock.timepiece

Window {
    id: win
    color: "transparent"
    flags: Qt.FramelessWindowHint
    visible: false

    property alias controller: tp
    property alias timepiece: view
    property alias traySettings: traySettingsWindow

    TimepieceController { id: tp }
    Timepiece {
        id: view
        anchors.fill: parent
        controller: tp
        focus: true
        onConfigureRequested: {
            traySettingsWindow.show()
            traySettingsWindow.raise()
            traySettingsWindow.requestActivate()
        }
    }

    // An ordinary window (an xdg toplevel), not a layer surface: it can be
    // moved, raised and closed like any other. PLACEHOLDER title and size.
    Window {
        id: traySettingsWindow
        objectName: "traySettings"
        title: "Tray settings"
        transientParent: null
        width: 560
        height: 420
        visible: false
        TraySettings {
            anchors.fill: parent
            timepiece: view
        }
    }
}
