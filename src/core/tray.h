// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Which tray apps and status glyphs show in The Timepiece's bands (rules 4.7,
// 4.12, 4.15), and the clock faces (rule 4.3). Data only: the host reads the
// StatusNotifierItems, the renderer draws.

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ticktock::timepiece
{

/// A StatusNotifierItem's Status property.
enum class TrayStatus {
    Passive, ///< Nothing to say.
    Active,
    NeedsAttention, ///< Shown with an amber dot (rule 4.12).
};
std::optional<TrayStatus> trayStatusNamed(std::string_view name);

/// Per app, set from Configure… in the Timepiece pie (rule 4.15; shell settings
/// list, "Tray app visibility"). When it applies is narrowed by a schedule
/// (TraySchedule) and where by the screens (trayShowsOnScreen), maintainer
/// decision 40.
enum class TrayVisibility {
    Always,
    WhenNeedsAttention, ///< The shell settings list's default.
    Never,
    /// Plasma's own rule for a tray item it has no setting for: shown while
    /// its status is Active or NeedsAttention, not while Passive. The
    /// default of a system item (not an app) under Plasma's system tray
    /// (trayDefaultFor); not offered in Configure….
    WhenActive,
};
inline constexpr TrayVisibility defaultTrayVisibility = TrayVisibility::WhenNeedsAttention;
std::optional<TrayVisibility> trayVisibilityNamed(std::string_view name);
std::string_view nameOf(TrayVisibility v);

/// Whether a tray app shows in a band. "Always show" in the Timepiece pie
/// (`alwaysShown`) wins over its visibility setting, except Never.
/// PLACEHOLDER (open point): how Always show and the Configure… setting
/// combine is not written down; here Always show is the same as Always.
bool trayItemShows(TrayStatus status, TrayVisibility visibility, bool alwaysShown);

/// Plasma's system tray settings: the [General] group of the containment
/// whose plugin is org.kde.plasma.private.systemtray, in
/// plasma-org.kde.plasma.desktop-appletsrc. Items are named by their
/// StatusNotifierItem Id, as Plasma matches them.
struct PlasmaTraySettings {
    bool showAll = false; ///< showAllItems
    std::vector<std::string> shown; ///< shownItems
    std::vector<std::string> hidden; ///< hiddenItems
};

/// The visibility a tray app with no Tick-Tock setting takes from Plasma's
/// system tray (the maintainer, 2026-12-12), by its Id: Always when Plasma
/// shows every item or lists it as shown, When it needs attention when it
/// lists it as hidden, else Plasma's own rule (WhenActive). Shown wins over
/// hidden, as in Plasma. Without Plasma's settings the caller keeps
/// defaultTrayVisibility.
TrayVisibility trayVisibilityFromPlasma(const PlasmaTraySettings &plasma, std::string_view id);

/// Whether a tray item is an app, by its StatusNotifierItem Category: an
/// ApplicationStatus or Communications item, or one with no Category (the
/// specification's default). SystemServices and Hardware items are not.
bool trayItemIsApp(std::string_view category);

/// Where the visibility of a tray item with no Tick-Tock setting comes from.
enum class TrayDefaultSource {
    PlasmaShown, ///< Plasma's tray shows it (shownItems, or showAllItems).
    PlasmaHidden, ///< Plasma's tray hides it (hiddenItems).
    AppShown, ///< An app Plasma's tray names in neither list, or no Plasma tray.
    PlasmaRule, ///< A system item Plasma's tray names in neither list.
    ShellDefault, ///< A system item, no Plasma tray: the shell settings list's default.
};
std::string_view nameOf(TrayDefaultSource source);

struct TrayDefault {
    TrayVisibility visibility;
    TrayDefaultSource source;
};

/// The visibility a tray item with no Tick-Tock setting takes (the
/// maintainer, 2026-12-12 and 2026-12-13). Plasma's system tray first, by
/// the item's Id: shown (or show all) is Always, hidden is When it needs
/// attention. Otherwise an app (trayItemIsApp) shows Always, "all non-system
/// tray apps"; a system item keeps Plasma's own rule (WhenActive) under
/// Plasma's tray, else defaultTrayVisibility. `plasma` is null without
/// Plasma's tray.
TrayDefault trayDefaultFor(const PlasmaTraySettings *plasma, std::string_view id, std::string_view category);

// ---- When and where (maintainer decision 40, 2026-11-30) -------------------
//
// "On a schedule": one or more time ranges with weekdays during which the
// chosen visibility applies; outside them the default (When it needs
// attention) does. "Per screen": the screens on which the app's icon may
// show or peek; every screen when none is set.

/// One range of a schedule: on these weekdays, from `from` up to (not
/// including) `to`, in minutes after midnight. A range whose `to` is not
/// after `from` runs past midnight into the next day, and is listed under
/// the day it starts; `from` equal to `to` is the whole day.
struct TrayScheduleRange {
    /// Bit 0 Monday to bit 6 Sunday (ISO weekdays 1 to 7).
    unsigned days = 0;
    int from = 0;
    int to = 0;
    bool operator==(const TrayScheduleRange &) const = default;
};
using TraySchedule = std::vector<TrayScheduleRange>;

/// The stored form (ticktock-timepiecerc, `Schedule=`), ranges separated by
/// "; ", each "<days> HH:MM-HH:MM" with days as a comma-separated list of
/// Mon Tue Wed Thu Fri Sat Sun or spans such as Mon-Fri:
///   "Mon-Fri 09:00-17:00; Sat,Sun 10:00-12:00"
/// Returns nothing when the text does not parse; an empty text is an empty
/// schedule. A range with no days is dropped.
std::optional<TraySchedule> parseTraySchedule(std::string_view text);
/// Writes a schedule in the stored form, days as a plain list ("Mon,Tue").
std::string formatTraySchedule(const TraySchedule &schedule);
/// Whether `minute` (after midnight) on `weekday` (ISO, 1 Monday to 7
/// Sunday) is inside a range, counting ranges that began the day before and
/// run past midnight. An empty schedule is never active.
bool trayScheduleActive(const TraySchedule &schedule, int weekday, int minute);
/// The visibility in effect: the chosen one with no schedule or inside one
/// of its ranges, the default outside them.
TrayVisibility effectiveTrayVisibility(TrayVisibility chosen, const TraySchedule &schedule, int weekday, int minute);

/// Whether an app set to `screens` may show or peek on `screen` (a screen's
/// connector name, such as "DP-1"). `everyScreen`: no per-screen setting.
bool trayShowsOnScreen(bool everyScreen, const std::vector<std::string> &screens, std::string_view screen);

/// The five faces (rule 4.3, plate p. 85).
enum class ClockFace { Minimal, Classic, Detailed, Digital, WideDigital };
inline constexpr ClockFace allFaces[] = {ClockFace::Minimal, ClockFace::Classic, ClockFace::Detailed, ClockFace::Digital, ClockFace::WideDigital};
/// PLACEHOLDER (open point, plan section 10): the default face is not named;
/// the classic face is the one the plates draw.
inline constexpr ClockFace defaultFace = ClockFace::Classic;
std::string_view nameOf(ClockFace f);
std::string_view labelOf(ClockFace f);
std::optional<ClockFace> faceNamed(std::string_view name);

} // namespace ticktock::timepiece
