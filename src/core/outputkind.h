// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace ticktock::timepiece
{
/// Whether an audio output is worn on the head, from what PipeWire says of
/// its node: the form factor ("headphone", "headset", Bluetooth's
/// "hands-free"), the icon its driver names ("audio-headphones-analog"), or,
/// on a laptop's jack, ALSA's name for it ("…HiFi__Headphones__sink"). Never
/// its label, which is in the person's language.
inline bool isHeadphones(std::string_view formFactor, std::string_view iconName, std::string_view nodeName)
{
    const auto has = [](std::string_view text, std::string_view word) {
        return std::search(text.begin(), text.end(), word.begin(), word.end(), [](char a, char b) {
                   return std::tolower(static_cast<unsigned char>(a)) == b;
               }) != text.end();
    };
    return has(formFactor, "headphone") || has(formFactor, "headset") || has(formFactor, "hands-free") || has(iconName, "headphone")
        || has(iconName, "headset") || has(nodeName, "headphone") || has(nodeName, "headset");
}
} // namespace ticktock::timepiece
