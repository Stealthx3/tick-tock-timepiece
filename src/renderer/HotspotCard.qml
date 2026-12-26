// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Hotspot details (the maintainer, 2026-12-22, missing tools 7): the
// hotspot's name and whole password, readable, and a QR code a phone scans
// to join (WIFI:T:WPA;S:<name>;P:<password>;;). The host puts it in a window
// of its own, as Tray settings. Shown only while the hotspot is on: it
// empties when it goes off. The password is never logged. The QR code
// comes from KDE's Prison (HotspotQr.qml), loaded only where it is
// installed. PLACEHOLDER layout and wording: no plate draws it.

import QtQuick
import QtQuick.Layouts
import org.ticktock.themes

Rectangle {
    id: card
    /// The Timepiece, for its network (Timepiece.network).
    required property Item timepiece
    readonly property var network: timepiece ? timepiece.network : null
    readonly property bool up: !!network && !!network.hotspot
    readonly property string name: up ? network.hotspotName : ""
    readonly property string password: up ? network.hotspotPassword : ""
    /// Escaped as the Wi-Fi QR format asks: \ ; , : " with a backslash.
    function escaped(text) { return text.replace(/([\\;,:"])/g, "\\$1") }
    readonly property string qrText: up ? "WIFI:T:WPA;S:" + escaped(name) + ";P:" + escaped(password) + ";;" : ""
    signal closeRequested()
    onUpChanged: if (!up) closeRequested()

    color: palette.window
    SystemPalette { id: palette }

    ColumnLayout {
        anchors.centerIn: parent
        spacing: 12
        Text {
            objectName: "hotspotName"
            Layout.alignment: Qt.AlignHCenter
            text: card.name
            color: palette.windowText
            font.pixelSize: 22
            font.bold: true
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            text: card.up ? "Password" : "The hotspot is off"
            color: palette.placeholderText
            font.pixelSize: 13
        }
        Text {
            objectName: "hotspotPassword"
            Layout.alignment: Qt.AlignHCenter
            text: card.password
            color: palette.windowText
            // Plasma's fixed-width font (Ember: IBM Plex Mono; the
            // maintainer, 2026-12-26), so every character reads apart.
            font.family: SystemFonts.fixed.family
            font.pixelSize: 18
            textFormat: Text.PlainText
        }
        Loader {
            objectName: "hotspotQr"
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 220
            Layout.preferredHeight: 220
            active: card.up
            source: Qt.resolvedUrl("HotspotQr.qml")
            onLoaded: item.content = Qt.binding(() => card.qrText)
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            text: card.up ? "Scan with a phone's camera to join" : ""
            color: palette.placeholderText
            font.pixelSize: 12
        }
    }
}
