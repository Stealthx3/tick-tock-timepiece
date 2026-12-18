// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Getting out of the way (rules 4.4, 4.17 to 4.20; plates pp. 94 to 97): from
// the windows on The Timepiece's screen, decide whether it sits at a
// placement, dodges to another one, folds into the bead, folds into the
// sliver, or stays behind a fullscreen app. The host reports the windows (the
// plasma window-management protocol, through libtaskmanager) and which of them
// play media (MPRIS); the renderer animates the result. Time comes in from
// outside, so every rule can be tested without waiting.

#pragma once

#include "placement.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ticktock::timepiece
{

/// One window as the host sees it, in the same coordinates as the screen.
/// Only windows on the current virtual desktop and activity are reported.
struct WindowInfo {
    std::string id; ///< For logs and tests.
    Rect geometry; ///< The frame, as the window-management protocol reports it.
    bool minimized = false;
    bool maximized = false; ///< Fully maximized (both directions).
    bool fullscreen = false;
    bool playingMedia = false; ///< Its app has an MPRIS player that is playing.
    int stacking = 0; ///< Higher is nearer the top.
};

enum class Presence {
    Placed, ///< At a placement: the default, or one it dodged to (rule 4.17).
    Bead, ///< Folded into its clock: no placement is free (rule 4.18).
    OpenBead, ///< The bead was clicked: opened where the bead sits, in the layout of its zone, until it folds back (rule 4.18).
    Sliver, ///< A thin line on its edge over a maximized window playing media (rule 4.19).
    Behind, ///< Wholly behind a fullscreen app (rule 4.20).
};

std::string_view nameOf(Presence p);

/// What The Timepiece should look like now.
struct OutOfWayState {
    Presence presence = Presence::Placed;
    /// Placed: where it sits. Bead, OpenBead, Sliver and Behind: the placement
    /// it folded from, whose edge and clock spot it keeps.
    Placement placement = Placement::BottomCenter;
    /// Placed at a placement other than the default.
    bool dodged = false;
    /// Sliver only: brought back by a push into the edge (rule 4.19, plate p. 96).
    bool revealed = false;
    /// The room it takes when shown in full (Placed, OpenBead, a revealed
    /// Sliver); the clock's spot when a bead; the thin line when a sliver;
    /// empty when behind.
    Rect footprint;
    /// The clock's center.
    Point clock;
    /// The layout: centered (the clock in the middle, icons split evenly) or
    /// aligned to the corner (the clock at the corner end, rule 4.8).
    bool centeredLayout = true;
    /// In a real corner: at a placement aligned to a corner (rule 4.8), and
    /// an opened bead only when it sits at that placement's own spot, at the
    /// corner end of its edge. Its fans are quarter fans only then (rule 4.2;
    /// the maintainer, 2026-12-18: "only in a real corner").
    bool corner = false;
    /// Why, for logs and tests: "default free", "dodged", "no room",
    /// "bead opened", "fullscreen", "borderless fullscreen", "maximized media".
    std::string reason;

    bool operator==(const OutOfWayState &) const = default;
};

class OutOfWay
{
public:
    struct Config {
        Placement defaultPlacement = Placement::BottomCenter; ///< Shell settings: bottom center (rules 4.8, 4.15).
        TieBreak tieBreak = defaultTieBreak;
        double margin = defaultMargin;
        /// Rule 4.18 (artbook 5.12): an opened bead with no free placement
        /// folds back after 6 seconds left alone; fixed, not a setting.
        double rebeadDelayMs = 6000;
        /// Rule 4.17 (artbook 5.12): an overlap of this much or less, across
        /// or along, does not cover.
        double coverSlack = 8;
        /// PLACEHOLDER: thickness of the sliver line; no document sets it.
        double sliverThickness = 3;
    };

    OutOfWay();
    explicit OutOfWay(Config config);

    void setScreen(const Rect &screen);
    /// What The Timepiece is made of, all at once (Parts).
    void setParts(const Parts &parts);
    /// The same size in every layout, `clockLength` of it the clock's.
    void setExtent(const Extent &extent, double clockLength);
    /// A new default placement (dragged there, or Move in the Timepiece pie): it
    /// goes there if it is free.
    void setDefaultPlacement(Placement p);
    void setWindows(std::vector<WindowInfo> windows);

    /// A pie opened from The Timepiece is open: hold still until it closes,
    /// so nothing moves under the pointer. PLACEHOLDER: no document says what
    /// happens when a window needs the spot while one of its pies is open.
    void setHeld(bool held);
    bool isHeld() const
    {
        return m_held;
    }

    /// A click on the bead: open The Timepiece where the bead sits, laid out
    /// as at the placement of the bead's zone (state().placement): aligned
    /// near an end of its edge, centered near the middle (the maintainer,
    /// 2026-12-18).
    void openBead(double nowMs);
    /// The bead dragged and dropped at `to` (rule 4.18: "click, hold and drag
    /// moves the bead to any edge"): it settles onto the nearest edge at that
    /// point along it, and stays there until the default placement is free.
    /// Opened, it runs along that edge (from the placement on that edge
    /// nearest to it). Does nothing unless it is the bead.
    void moveBead(Point to);
    /// Anything done on an opened bead starts the wait again (motion studies, beadopen).
    void activity(double nowMs);
    /// A push into the edge (or a swipe in from it) brings a sliver back;
    /// false when the pointer leaves (plate p. 96).
    void setSliverRevealed(bool revealed);
    /// Time passes: an opened bead left alone folds back.
    void advance(double nowMs);

    const OutOfWayState &state() const
    {
        return m_state;
    }
    /// When an opened bead folds back, if nothing happens before. None while
    /// held: it does not fold under an open pie, and letting go counts as
    /// activity, which sets a new deadline (TP-04: a past deadline kept while
    /// held had the controller's timer firing every millisecond).
    std::optional<double> rebeadDeadline() const
    {
        return m_held ? std::nullopt : m_rebeadAt;
    }
    const Config &config() const
    {
        return m_config;
    }
    /// True when The Timepiece at `p` would cover none of the visible windows.
    bool isFree(Placement p) const;

    /// Called whenever state() changes.
    std::function<void()> changed;

private:
    void evaluate();
    void place(Presence presence, Placement p, std::string reason);
    std::vector<const WindowInfo *> visibleWindows() const;
    Rect footprintAt(Placement p) const;
    Point clockAt(Placement p) const;

    Config m_config;
    Rect m_screen{0, 0, 1920, 1080};
    Parts m_parts = Parts::of({320, 44}, 44);
    std::vector<WindowInfo> m_windows;
    bool m_held = false;
    bool m_revealed = false;
    bool m_beadOpened = false;
    std::optional<double> m_rebeadAt;
    std::optional<Point> m_beadSpot; ///< Where a dragged bead was left.
    Placement m_current = Placement::BottomCenter;
    OutOfWayState m_state;
};

} // namespace ticktock::timepiece
