// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Timepiece's layer-shell surface (main.cpp sets it up): transparent,
// covering its screen, with The Timepiece drawn where it sits.

import QtQuick
import org.ticktock.timepiece

Window {
    id: win
    color: "transparent"
    flags: Qt.FramelessWindowHint
    visible: false

    property alias controller: tp
    property alias timepiece: view

    TimepieceController { id: tp }
    Timepiece {
        id: view
        anchors.fill: parent
        controller: tp
        focus: true
    }
}
