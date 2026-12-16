// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// How The Timepiece writes the time: 12 or 24 hours, as Plasma does (the
// maintainer, 2026-12-16). The faces, the length of the wide bead, the screen
// reader's text and the tray apps' schedules all ask here, so they agree.
//
// 24 hours: "09:05". 12 hours: "9:05", with no leading zero, and the region's
// own words for before and after noon ("AM", "a.m.", "오전").

import QtQml

QtObject {
    /// The region's locale (the host gives Plasma's; else the process's own).
    property var locale: Qt.locale()
    /// "region": as the region writes the time; "12" or "24": as the user
    /// chose it in Plasma's digital clock.
    property string choice: "region"

    readonly property string regionFormat: locale.timeFormat(Locale.ShortFormat)
    /// Plasma's digital clock tells the two apart by this same test.
    readonly property bool twelveHour: choice === "12" || (choice !== "24" && /ap/i.test(regionFormat))
    /// Some languages say it before the time ("오전 9:05").
    readonly property bool periodFirst: /^\s*ap/i.test(regionFormat)

    function two(n) { return n < 10 ? "0" + n : "" + n }
    /// The hour (0 to 23) as it is written.
    function hours(h) { return twelveHour ? "" + (h % 12 === 0 ? 12 : h % 12) : two(h) }
    /// The digits alone, as the faces show them.
    function digits(h, m) { return hours(h) + ":" + two(m) }
    /// The word for before or after noon; none with 24 hours.
    function period(h) { return !twelveHour ? "" : h < 12 ? locale.amText : locale.pmText }
    /// All of it, where it is read as text.
    function text(h, m) {
        const word = period(h)
        return word === "" ? digits(h, m) : periodFirst ? word + " " + digits(h, m) : digits(h, m) + " " + word
    }

    /// A stored time ("HH:MM", the tray apps' schedules) as it is written.
    function fromStored(stored) {
        const t = /^(\d\d):(\d\d)$/.exec(stored)
        return t ? text(+t[1], +t[2]) : stored
    }
    /// The other way, for what was typed: "9:05 PM", "9 pm", "21:05" and
    /// "2105" all do, in the region's words or in English. "24:00" is
    /// midnight. "" when it is no time.
    function toStored(typed) {
        const plain = s => s.toLowerCase().replace(/[\s.]/g, "")
        let rest = typed.trim(), half = -1
        const words = [[locale.amText, 0], [locale.pmText, 1], ["am", 0], ["pm", 1]]
        const digit = rest.search(/\d/), end = rest.search(/\d\D*$/)
        if (digit < 0) return ""
        const word = plain(rest.slice(0, digit) + rest.slice(end + 1))
        if (word !== "") {
            const found = words.find(w => plain(w[0]) === word)
            if (!found) return ""
            half = found[1]
        }
        const t = /^(\d{1,2})(?::?(\d\d))?$/.exec(rest.slice(digit, end + 1))
        if (!t) return ""
        let h = +t[1]
        if (half < 0 && h === 24 && t[2] === "00") h = 0
        const m = t[2] === undefined ? 0 : +t[2]
        if (m > 59 || h > 23 || (half >= 0 && (h < 1 || h > 12)) || (half < 0 && t[2] === undefined)) return ""
        if (half >= 0) h = h % 12 + 12 * half
        return two(h) + ":" + two(m)
    }
}
