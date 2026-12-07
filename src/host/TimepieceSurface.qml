// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Timepiece's layer-shell surface (main.cpp sets it up): transparent,
// covering its screen, with The Timepiece drawn where it sits. Configure… in
// the Timepiece pie opens the tray settings in an ordinary window (rule 4.15).
// The time comes from Plasma's own clock (org.kde.plasma.clock, the digital
// clock's), which ticks on the minute (or the second, for the detailed face)
// and follows time zone and system clock changes.

import QtQuick
import org.kde.plasma.clock as PlasmaClock
import org.ticktock.timepiece
import org.ticktock.themes

Window {
    id: win
    color: "transparent"
    ThemePalette { id: surfacePalette }
    flags: Qt.FramelessWindowHint
    visible: false

    property alias controller: tp
    property alias timepiece: view
    property alias traySettings: traySettingsWindow
    property alias peekWindow: peekWindow
    property alias peek: trayPeek

    TimepieceController { id: tp }
    PlasmaClock.Clock {
        id: plasmaClock
        trackSeconds: view.face === "detailed" // the second hand
    }
    Timepiece {
        id: view
        anchors.fill: parent
        controller: tp
        focus: true
        ownTimer: false
        now: plasmaClock.dateTime
        onConfigureRequested: {
            traySettingsWindow.show()
            traySettingsWindow.raise()
            traySettingsWindow.requestActivate()
        }
    }

    // The tray peek (maintainer decision 39): a second layer surface, on the
    // overlay layer above full-screen apps (main.cpp sets it up), mapped only
    // while an icon peeks or fades.
    Window {
        id: peekWindow
        objectName: "trayPeek"
        // Not a transient of the main window: hiding that (behind, after its
        // fade) would take the peek with it.
        transientParent: null
        color: "transparent"
        flags: Qt.FramelessWindowHint
        visible: trayPeek.active
        TrayPeek {
            id: trayPeek
            anchors.fill: parent
            timepiece: view
        }
    }

    // An ordinary window (an xdg toplevel), not a layer surface: it can be
    // moved, raised and closed like any other. Title and size from plate
    // p. 98 (artbook 5.13).
    Window {
        id: traySettingsWindow
        objectName: "traySettings"
        title: "Tray settings"
        transientParent: null
        color: surfacePalette.window // the theme's surface, as TraySettings draws it (TP-24)
        width: 1040
        height: 640
        visible: false
        TraySettings {
            anchors.fill: parent
            timepiece: view
        }
    }
}
