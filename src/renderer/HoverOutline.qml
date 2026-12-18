// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The amber outline that lights round something in The Timepiece's bands or
// core under the pointer: first the tray apps' icons (motion study "A tray
// app's pie"), then the status icons and the core's two buttons (the
// maintainer, 2026-12-18). It fills its parent and fades in and out over the
// hover time.

import QtQuick

Rectangle {
    /// The Timepiece item: attentionAmber, drawScale, hoverMs.
    required property var timepiece
    /// Whether the pointer is over it.
    property bool lit: false
    objectName: "hoverOutline"
    antialiasing: true
    anchors.fill: parent
    radius: width / 2
    color: "transparent"
    border.color: timepiece.attentionAmber
    border.width: 1.5 * timepiece.drawScale
    opacity: lit ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: timepiece.hoverMs } }
}
