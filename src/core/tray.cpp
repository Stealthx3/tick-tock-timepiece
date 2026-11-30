// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tray.h"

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
    return status == TrayStatus::NeedsAttention;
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
