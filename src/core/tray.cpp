// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tray.h"

#include <algorithm>

namespace ticktock::timepiece
{

std::optional<TrayStatus> trayStatusNamed(std::string_view name)
{
    if (name == "Passive") {
        return TrayStatus::Passive;
    }
    if (name == "Active") {
        return TrayStatus::Active;
    }
    if (name == "NeedsAttention") {
        return TrayStatus::NeedsAttention;
    }
    return std::nullopt;
}

std::optional<TrayVisibility> trayVisibilityNamed(std::string_view name)
{
    if (name == "always") {
        return TrayVisibility::Always;
    }
    if (name == "attention") {
        return TrayVisibility::WhenNeedsAttention;
    }
    if (name == "never") {
        return TrayVisibility::Never;
    }
    if (name == "active") {
        return TrayVisibility::WhenActive;
    }
    return std::nullopt;
}

std::string_view nameOf(TrayVisibility v)
{
    switch (v) {
    case TrayVisibility::Always:
        return "always";
    case TrayVisibility::WhenNeedsAttention:
        return "attention";
    case TrayVisibility::Never:
        return "never";
    case TrayVisibility::WhenActive:
        return "active";
    }
    return {};
}

bool trayItemShows(TrayStatus status, TrayVisibility visibility, bool alwaysShown)
{
    if (visibility == TrayVisibility::Never) {
        return false;
    }
    if (alwaysShown || visibility == TrayVisibility::Always) {
        return true;
    }
    if (visibility == TrayVisibility::WhenActive) {
        return status != TrayStatus::Passive;
    }
    return status == TrayStatus::NeedsAttention;
}

TrayVisibility trayVisibilityFromPlasma(const PlasmaTraySettings &plasma, std::string_view id)
{
    const auto listed = [id](const std::vector<std::string> &list) {
        return std::find(list.begin(), list.end(), id) != list.end();
    };
    if (plasma.showAll || listed(plasma.shown)) {
        return TrayVisibility::Always;
    }
    if (listed(plasma.hidden)) {
        return TrayVisibility::WhenNeedsAttention;
    }
    return TrayVisibility::WhenActive;
}

bool trayItemIsApp(std::string_view category)
{
    return category.empty() || category == "ApplicationStatus" || category == "Communications";
}

std::string_view nameOf(TrayDefaultSource source)
{
    switch (source) {
    case TrayDefaultSource::PlasmaShown:
        return "plasma-shown";
    case TrayDefaultSource::PlasmaHidden:
        return "plasma-hidden";
    case TrayDefaultSource::AppShown:
        return "app-shown";
    case TrayDefaultSource::PlasmaRule:
        return "plasma-rule";
    case TrayDefaultSource::ShellDefault:
        return "default";
    }
    return "default";
}

TrayDefault trayDefaultFor(const PlasmaTraySettings *plasma, std::string_view id, std::string_view category)
{
    if (plasma) {
        const TrayVisibility fromPlasma = trayVisibilityFromPlasma(*plasma, id);
        if (fromPlasma == TrayVisibility::Always) {
            return {TrayVisibility::Always, TrayDefaultSource::PlasmaShown};
        }
        if (fromPlasma == TrayVisibility::WhenNeedsAttention) {
            return {TrayVisibility::WhenNeedsAttention, TrayDefaultSource::PlasmaHidden};
        }
    }
    if (trayItemIsApp(category)) {
        return {TrayVisibility::Always, TrayDefaultSource::AppShown};
    }
    if (plasma) {
        return {TrayVisibility::WhenActive, TrayDefaultSource::PlasmaRule};
    }
    return {defaultTrayVisibility, TrayDefaultSource::ShellDefault};
}

namespace
{
constexpr std::string_view dayNames[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
constexpr int minutesPerDay = 24 * 60;

std::string_view trim(std::string_view s)
{
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) {
        s.remove_suffix(1);
    }
    return s;
}

std::optional<int> dayIndex(std::string_view s)
{
    s = trim(s);
    for (int i = 0; i < 7; ++i) {
        if (s == dayNames[i]) {
            return i;
        }
    }
    return std::nullopt;
}

/// "HH:MM", 00:00 to 24:00.
std::optional<int> minuteOf(std::string_view s)
{
    s = trim(s);
    if (s.size() != 5 || s[2] != ':') {
        return std::nullopt;
    }
    for (int i : {0, 1, 3, 4}) {
        if (s[i] < '0' || s[i] > '9') {
            return std::nullopt;
        }
    }
    const int h = (s[0] - '0') * 10 + (s[1] - '0');
    const int m = (s[3] - '0') * 10 + (s[4] - '0');
    if (m > 59 || h > 24 || (h == 24 && m != 0)) {
        return std::nullopt;
    }
    return h * 60 + m;
}

std::string timeText(int minute)
{
    std::string out(5, '0');
    const int h = minute / 60, m = minute % 60;
    out[0] = char('0' + h / 10);
    out[1] = char('0' + h % 10);
    out[2] = ':';
    out[3] = char('0' + m / 10);
    out[4] = char('0' + m % 10);
    return out;
}

/// Whether a range covers `minute` of the day it starts (`sameDay`) or of the
/// day after it (the part past midnight).
bool covers(const TrayScheduleRange &r, int minute, bool sameDay)
{
    if (r.from == r.to) {
        return sameDay;
    }
    if (r.from < r.to) {
        return sameDay && minute >= r.from && minute < r.to;
    }
    return sameDay ? minute >= r.from : minute < r.to;
}
} // namespace

std::optional<TraySchedule> parseTraySchedule(std::string_view text)
{
    TraySchedule out;
    while (!trim(text).empty()) {
        const auto semi = text.find(';');
        const std::string_view part = trim(text.substr(0, semi));
        text = semi == std::string_view::npos ? std::string_view{} : text.substr(semi + 1);
        if (part.empty()) {
            continue;
        }
        const auto space = part.rfind(' ');
        if (space == std::string_view::npos) {
            return std::nullopt;
        }
        const std::string_view days = trim(part.substr(0, space));
        const std::string_view times = trim(part.substr(space + 1));
        const auto dash = times.find('-');
        if (dash == std::string_view::npos) {
            return std::nullopt;
        }
        const auto from = minuteOf(times.substr(0, dash));
        const auto to = minuteOf(times.substr(dash + 1));
        if (!from || !to || *from == minutesPerDay) {
            return std::nullopt;
        }
        TrayScheduleRange r;
        r.from = *from;
        r.to = *to == minutesPerDay ? 0 : *to; // "-24:00" ends at midnight
        std::string_view list = days;
        while (!list.empty()) {
            const auto comma = list.find(',');
            const std::string_view item = trim(list.substr(0, comma));
            list = comma == std::string_view::npos ? std::string_view{} : list.substr(comma + 1);
            if (const auto span = item.find('-'); span != std::string_view::npos) {
                const auto a = dayIndex(item.substr(0, span));
                const auto b = dayIndex(item.substr(span + 1));
                if (!a || !b) {
                    return std::nullopt;
                }
                for (int d = *a;; d = (d + 1) % 7) { // Fri-Mon wraps round the week
                    r.days |= 1u << d;
                    if (d == *b) {
                        break;
                    }
                }
            } else if (const auto d = dayIndex(item)) {
                r.days |= 1u << *d;
            } else {
                return std::nullopt;
            }
        }
        if (r.days != 0) {
            out.push_back(r);
        }
    }
    return out;
}

std::string formatTraySchedule(const TraySchedule &schedule)
{
    std::string out;
    for (const TrayScheduleRange &r : schedule) {
        if ((r.days & 0x7f) == 0) {
            continue;
        }
        if (!out.empty()) {
            out += "; ";
        }
        bool first = true;
        for (int d = 0; d < 7; ++d) {
            if (r.days & (1u << d)) {
                if (!first) {
                    out += ',';
                }
                out += dayNames[d];
                first = false;
            }
        }
        out += ' ';
        out += timeText(r.from);
        out += '-';
        out += timeText(r.to);
    }
    return out;
}

bool trayScheduleActive(const TraySchedule &schedule, int weekday, int minute)
{
    if (weekday < 1 || weekday > 7) {
        return false;
    }
    const int today = weekday - 1;
    const int yesterday = (today + 6) % 7;
    for (const TrayScheduleRange &r : schedule) {
        if ((r.days & (1u << today)) && covers(r, minute, true)) {
            return true;
        }
        if ((r.days & (1u << yesterday)) && r.from > r.to && covers(r, minute, false)) {
            return true;
        }
    }
    return false;
}

TrayVisibility effectiveTrayVisibility(TrayVisibility chosen, const TraySchedule &schedule, int weekday, int minute)
{
    if (schedule.empty() || trayScheduleActive(schedule, weekday, minute)) {
        return chosen;
    }
    return defaultTrayVisibility;
}

bool trayShowsOnScreen(bool everyScreen, const std::vector<std::string> &screens, std::string_view screen)
{
    if (everyScreen) {
        return true;
    }
    for (const std::string &s : screens) {
        if (s == screen) {
            return true;
        }
    }
    return false;
}

std::string_view nameOf(ClockFace f)
{
    switch (f) {
    case ClockFace::Minimal:
        return "minimal";
    case ClockFace::Classic:
        return "classic";
    case ClockFace::Detailed:
        return "detailed";
    case ClockFace::Digital:
        return "digital";
    case ClockFace::WideDigital:
        return "wide-digital";
    }
    return {};
}

std::string_view labelOf(ClockFace f)
{
    switch (f) {
    case ClockFace::Minimal:
        return "Minimal";
    case ClockFace::Classic:
        return "Classic";
    case ClockFace::Detailed:
        return "Detailed";
    case ClockFace::Digital:
        return "Digital";
    case ClockFace::WideDigital:
        return "Wide digital";
    }
    return {};
}

std::optional<ClockFace> faceNamed(std::string_view name)
{
    for (ClockFace f : allFaces) {
        if (nameOf(f) == name) {
            return f;
        }
    }
    return std::nullopt;
}

} // namespace ticktock::timepiece
