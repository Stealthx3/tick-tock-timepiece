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

/// Per app, set from Configure… in the Tray pie (rule 4.15; shell settings
/// list, "Tray app visibility"). Per screen, schedule and full screen come
/// later.
enum class TrayVisibility {
    Always,
    WhenNeedsAttention, ///< The shell settings list's default.
    Never,
};
inline constexpr TrayVisibility defaultTrayVisibility = TrayVisibility::WhenNeedsAttention;
std::optional<TrayVisibility> trayVisibilityNamed(std::string_view name);
std::string_view nameOf(TrayVisibility v);

/// Whether a tray app shows in a band. "Always show" in the Tray pie
/// (`alwaysShown`) wins over its visibility setting, except Never.
/// PLACEHOLDER (open point): how Always show and the Configure… setting
/// combine is not written down; here Always show is the same as Always.
bool trayItemShows(TrayStatus status, TrayVisibility visibility, bool alwaysShown);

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
