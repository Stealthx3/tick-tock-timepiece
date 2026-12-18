// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "outofway.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace ticktock::timepiece
{

std::string_view nameOf(Presence p)
{
    switch (p) {
    case Presence::Placed:
        return "placed";
    case Presence::Bead:
        return "bead";
    case Presence::OpenBead:
        return "open-bead";
    case Presence::Sliver:
        return "sliver";
    case Presence::Behind:
        return "behind";
    }
    return {};
}

OutOfWay::OutOfWay()
    : OutOfWay(Config{})
{
}

OutOfWay::OutOfWay(Config config)
    : m_config(config)
    , m_current(config.defaultPlacement)
{
    m_state.placement = m_current;
    evaluate();
}

void OutOfWay::setScreen(const Rect &screen)
{
    m_screen = screen;
    evaluate();
}

void OutOfWay::setParts(const Parts &parts)
{
    if (parts != m_parts) {
        m_parts = parts;
        evaluate();
    }
}

void OutOfWay::setExtent(const Extent &extent, double clockLength)
{
    setParts(Parts::of(extent, clockLength));
}

void OutOfWay::setDefaultPlacement(Placement p)
{
    m_config.defaultPlacement = p;
    m_current = p;
    m_beadOpened = false;
    m_rebeadAt.reset();
    evaluate();
}

void OutOfWay::setWindows(std::vector<WindowInfo> windows)
{
    m_windows = std::move(windows);
    evaluate();
}

void OutOfWay::setHeld(bool held)
{
    m_held = held;
    evaluate();
}

void OutOfWay::moveBead(Point to)
{
    if (m_state.presence != Presence::Bead) {
        return;
    }
    const Edge edge = nearestEdge(to, m_screen);
    Placement nearest = m_current;
    double best = -1;
    for (Placement p : allPlacements) {
        if (edgeOf(p) != edge) {
            continue;
        }
        const Point c = clockAt(p);
        const double d = (c.x - to.x) * (c.x - to.x) + (c.y - to.y) * (c.y - to.y);
        if (best < 0 || d < best) {
            nearest = p;
            best = d;
        }
    }
    m_current = nearest;
    // Across the edge, where a clock sits on it; along it, where it was let
    // go, kept as far from the screen's other edges as from its own.
    const Point at = clockAt(nearest);
    const double half = m_parts.beadLength() / 2 + (1 - Parts::beadScale) / 2 * m_parts.thickness + m_config.margin;
    if (isVertical(nearest)) {
        m_beadSpot = Point{at.x, std::clamp(to.y, m_screen.y + half, m_screen.bottom() - half)};
    } else {
        m_beadSpot = Point{std::clamp(to.x, m_screen.x + half, m_screen.right() - half), at.y};
    }
    evaluate();
}

void OutOfWay::openBead(double nowMs)
{
    if (m_state.presence != Presence::Bead && m_state.presence != Presence::OpenBead) {
        return;
    }
    m_beadOpened = true;
    m_rebeadAt = nowMs + m_config.rebeadDelayMs;
    evaluate();
}

void OutOfWay::activity(double nowMs)
{
    if (m_beadOpened) {
        m_rebeadAt = nowMs + m_config.rebeadDelayMs;
    }
}

void OutOfWay::setSliverRevealed(bool revealed)
{
    m_revealed = revealed;
    evaluate();
}

void OutOfWay::advance(double nowMs)
{
    if (m_beadOpened && m_rebeadAt && nowMs >= *m_rebeadAt && !m_held) {
        m_beadOpened = false;
        m_rebeadAt.reset();
        evaluate();
    }
}

std::vector<const WindowInfo *> OutOfWay::visibleWindows() const
{
    std::vector<const WindowInfo *> out;
    for (const WindowInfo &w : m_windows) {
        if (!w.minimized && w.geometry.intersects(m_screen)) {
            out.push_back(&w);
        }
    }
    return out;
}

Rect OutOfWay::footprintAt(Placement p) const
{
    return footprint(p, m_parts.at(p), m_screen, m_config.margin);
}

Point OutOfWay::clockAt(Placement p) const
{
    return clockCenter(p, m_parts.at(p), m_parts.clock, m_screen, m_config.margin);
}

bool OutOfWay::isFree(Placement p) const
{
    const Rect f = footprintAt(p);
    for (const WindowInfo *w : visibleWindows()) {
        if (w->geometry.overlapsBy(f, m_config.coverSlack)) {
            return false;
        }
    }
    return true;
}

void OutOfWay::place(Presence presence, Placement p, std::string reason)
{
    OutOfWayState s;
    s.presence = presence;
    s.placement = p;
    s.reason = std::move(reason);
    s.dodged = presence == Presence::Placed && p != m_config.defaultPlacement;
    s.centeredLayout = isCentered(p);
    s.corner = isInCorner(p);
    const Edge edge = edgeOf(p);
    const Rect full = footprintAt(p);
    switch (presence) {
    case Presence::Placed:
        s.footprint = full;
        s.clock = clockAt(p);
        break;
    case Presence::Bead: {
        s.clock = m_beadSpot.value_or(clockAt(p));
        // Rule 4.22: the bead is the clock at 75 % of its size, in its own
        // shape: round, or the wide digital face's capsule along the edge,
        // only as long as its time needs (the maintainer, 2026-12-16).
        const double across = Parts::beadScale * m_parts.thickness, along = m_parts.beadLength();
        const double w = isVertical(p) ? across : along;
        const double h = isVertical(p) ? along : across;
        s.footprint = {s.clock.x - w / 2, s.clock.y - h / 2, w, h};
        break;
    }
    case Presence::OpenBead: {
        // Right where the bead sits, running along the side edge if the bead
        // is on one (rule 4.18), with the layout of the zone the bead is in:
        // p, the placement on its edge whose clock spot is nearest (moveBead),
        // so aligned to the right end near the right end of an edge, to the
        // left near the left, centered near the middle, and to the top or
        // bottom end of a side edge, whatever the default placement (the
        // maintainer, 2026-12-18; before, always the centered layout). The
        // clock stays on the bead's spot; the rest moves in from the edge as
        // far as it must to fit (motion studies, beadopen).
        const Point bead = m_beadSpot.value_or(clockAt(p));
        const Point home = clockAt(p);
        // From the start of the footprint (left or top) to the clock, as at p.
        const double off = isVertical(p) ? home.y - full.y : home.x - full.x;
        Rect f = full;
        // Longer than the edge between its margins (many tray icons on a
        // side edge): centred on the screen. std::clamp with its bounds the
        // wrong way round is undefined (TP-05).
        const auto along = [](double want, double lo, double hi) { return lo <= hi ? std::clamp(want, lo, hi) : (lo + hi) / 2; };
        if (isVertical(p)) {
            f.y = along(bead.y - off, m_screen.y + m_config.margin, m_screen.bottom() - m_config.margin - f.height);
            s.clock = {f.x + f.width / 2, f.y + off};
        } else {
            f.x = along(bead.x - off, m_screen.x + m_config.margin, m_screen.right() - m_config.margin - f.width);
            s.clock = {f.x + off, f.y + f.height / 2};
        }
        s.footprint = f;
        // Aligned, it is in the corner only where the placement itself sits;
        // woken further along the edge it has the aligned look but not the
        // corner's quarter fans (the maintainer, 2026-12-18).
        s.corner = s.corner && std::abs(isVertical(p) ? f.y - full.y : f.x - full.x) < 0.5;
        break;
    }
    case Presence::Sliver:
        s.revealed = m_revealed;
        s.clock = clockAt(p);
        if (m_revealed) {
            s.footprint = full;
        } else {
            // A thin line on its edge, where The Timepiece runs (rule 4.19).
            const double t = m_config.sliverThickness;
            switch (edge) {
            case Edge::Bottom:
                s.footprint = {full.x, m_screen.bottom() - t, full.width, t};
                break;
            case Edge::Top:
                s.footprint = {full.x, m_screen.y, full.width, t};
                break;
            case Edge::Left:
                s.footprint = {m_screen.x, full.y, t, full.height};
                break;
            case Edge::Right:
                s.footprint = {m_screen.right() - t, full.y, t, full.height};
                break;
            }
        }
        break;
    case Presence::Behind:
        s.clock = clockAt(p);
        break;
    }
    if (s != m_state) {
        m_state = s;
        if (changed) {
            changed();
        }
    }
}

void OutOfWay::evaluate()
{
    if (m_held) {
        // It stays where it is, as it is; but its parts may have changed (a
        // face chosen in its own pie, an icon), and its room is always theirs.
        const bool revealed = std::exchange(m_revealed, m_state.revealed);
        place(m_state.presence, m_state.placement, m_state.reason);
        m_revealed = revealed;
        return;
    }
    const std::vector<const WindowInfo *> visible = visibleWindows();

    // Behind (rule 4.20): a fullscreen app, or a borderless fullscreen one (a
    // window that is not maximized yet covers the whole screen), has that
    // mode respected; nothing of The Timepiece shows, not even the clock.
    // Only while it is on top of every other window on this screen
    // (maintainer decision, TP-21): Alt-Tab to a browser over a fullscreen
    // video brings The Timepiece back, out of the browser's way.
    int topStacking = std::numeric_limits<int>::min();
    for (const WindowInfo *w : visible) {
        topStacking = std::max(topStacking, w->stacking);
    }
    for (const WindowInfo *w : visible) {
        if (w->stacking < topStacking) {
            continue;
        }
        if (w->fullscreen) {
            place(Presence::Behind, m_current, "fullscreen");
            return;
        }
        if (!w->maximized && w->geometry.contains(m_screen)) {
            place(Presence::Behind, m_current, "borderless fullscreen");
            return;
        }
    }

    // Sliver (rule 4.19): the window on top is fully maximized (not
    // fullscreen) and plays media. PLACEHOLDER reading of "a single window":
    // the topmost window on the screen; open point.
    const auto top = std::max_element(visible.begin(), visible.end(), [](const WindowInfo *a, const WindowInfo *b) {
        return a->stacking < b->stacking;
    });
    if (top != visible.end() && (*top)->maximized && (*top)->playingMedia) {
        place(Presence::Sliver, m_current, "maximized media");
        return;
    }
    m_revealed = false;

    // Home (rule 4.18): whenever the default placement is free, back there.
    if (isFree(m_config.defaultPlacement)) {
        m_beadSpot.reset();
        m_current = m_config.defaultPlacement;
        m_beadOpened = false;
        m_rebeadAt.reset();
        place(Presence::Placed, m_current, "default free");
        return;
    }
    // Dodge (rule 4.17): stay where it went while that stays free, otherwise
    // the nearest free placement along the edges.
    if (isFree(m_current)) {
        m_beadSpot.reset();
        m_beadOpened = false;
        m_rebeadAt.reset();
        place(Presence::Placed, m_current, "dodged");
        return;
    }
    for (Placement p : searchOrder(m_current, m_parts, m_screen, m_config.tieBreak, m_config.margin)) {
        if (isFree(p)) {
            m_beadSpot.reset();
            m_current = p;
            m_beadOpened = false;
            m_rebeadAt.reset();
            place(Presence::Placed, p, "dodged");
            return;
        }
    }
    // No room anywhere: the bead (rule 4.18), opened while it was clicked.
    // Over a maximized or fullscreen window, a bead nobody has moved goes to
    // the nearest bottom corner, off the app's own controls (rule 4.18 as
    // amended by the maintainer, LW-77); one the person dragged stays put.
    const bool overFullWindow = std::any_of(visible.begin(), visible.end(), [](const WindowInfo *w) {
        return w->maximized || w->fullscreen;
    });
    if (!m_beadSpot && overFullWindow && m_current != Placement::BottomLeft && m_current != Placement::BottomRight) {
        const Point c = clockAt(m_current);
        m_current = c.x < m_screen.x + m_screen.width / 2 ? Placement::BottomLeft : Placement::BottomRight;
    }
    if (m_beadOpened) {
        place(Presence::OpenBead, m_current, "bead opened");
        return;
    }
    place(Presence::Bead, m_current, "no room");
}

} // namespace ticktock::timepiece
