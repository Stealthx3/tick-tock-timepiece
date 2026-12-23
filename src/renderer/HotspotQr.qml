// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The hotspot's QR code (HotspotCard.qml), through KDE's Prison. A file of
// its own so the card still loads where Prison is not installed.

import QtQuick
import org.kde.prison as Prison

Prison.Barcode {
    property alias content: code.content
    id: code
    barcodeType: Prison.Barcode.QRCode
    anchors.fill: parent
}
