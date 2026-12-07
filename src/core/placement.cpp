// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "placement.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ticktock::timepiece
{

bool Rect::intersects(const Rect &o) const
{
    return !isEmpty() && !o.isEmpty() && x < o.right() && o.x < right() && y < o.bottom() && o.y < bottom();
}

bool Rect::overlapsBy(const Rect &o, double slack) const
{
    if (isEmpty() || o.isEmpty()) {
        return false;
    }
    const double w = std::min(right(), o.right()) - std::max(x, o.x);
    const double h = std::min(bottom(), o.bottom()) - std::max(y, o.y);
    return w > slack && h > slack;
}

bool Rect::contains(const Rect &o) const
{
    return o.x >= x && o.y >= y && o.right() <= right() && o.bottom() <= bottom();
}

bool Rect::contains(Point p) const
{
    return p.x >= x && p.y >= y && p.x < right() && p.y < bottom();
}

Edge edgeOf(Placement p)
{
    switch (p) {
    case Placement::BottomCenter:
    case Placement::BottomLeft:
    case Placement::BottomRight:
        return Edge::Bottom;
    case Placement::TopCenter:
    case Placement::TopLeft:
    case Placement::TopRight:
        return Edge::Top;
    case Placement::LeftTop:
    case Placement::LeftBottom:
        return Edge::Left;
    case Placement::RightTop:
    case Placement::RightBottom:
        return Edge::Right;
    }
    return Edge::Bottom;
}

bool isCentered(Placement p)
{
    return p == Placement::BottomCenter || p == Placement::TopCenter;
}

bool isInCorner(Placement p)
{
    return !isCentered(p);
}

bool isVertical(Placement p)
{
    const Edge e = edgeOf(p);
    return e == Edge::Left || e == Edge::Right;
}

namespace
{
struct Named {
    Placement placement;
    std::string_view name;
};
constexpr std::array<Named, 10> names{{
    {Placement::BottomCenter, "bottom-center"},
    {Placement::BottomLeft, "bottom-left"},
    {Placement::BottomRight, "bottom-right"},
    {Placement::TopCenter, "top-center"},
    {Placement::TopLeft, "top-left"},
    {Placement::TopRight, "top-right"},
    {Placement::LeftTop, "left-top"},
    {Placement::LeftBottom, "left-bottom"},
    {Placement::RightTop, "right-top"},
    {Placement::RightBottom, "right-bottom"},
}};

// Which end of its edge an aligned placement sits at: -1 the start (left or
// top), +1 the end (right or bottom), 0 centered.
int endOf(Placement p)
{
    switch (p) {
    case Placement::BottomLeft:
    case Placement::TopLeft:
    case Placement::LeftTop:
    case Placement::RightTop:
        return -1;
    case Placement::BottomRight:
    case Placement::TopRight:
    case Placement::LeftBottom:
    case Placement::RightBottom:
        return 1;
    case Placement::BottomCenter:
    case Placement::TopCenter:
        return 0;
    }
    return 0;
}

// Position round the screen's perimeter, clockwise from the top-left corner.
double perimeterAt(Point c, Edge e, const Rect &s)
{
    switch (e) {
    case Edge::Top:
        return c.x - s.x;
    case Edge::Right:
        return s.width + (c.y - s.y);
    case Edge::Bottom:
        return s.width + s.height + (s.right() - c.x);
    case Edge::Left:
        return 2 * s.width + s.height + (s.bottom() - c.y);
    }
    return 0;
}
} // namespace

std::string_view nameOf(Placement p)
{
    for (const Named &n : names) {
        if (n.placement == p) {
            return n.name;
        }
    }
    return {};
}

std::optional<Placement> placementNamed(std::string_view name)
{
    for (const Named &n : names) {
        if (n.name == name) {
            return n.placement;
        }
    }
    return std::nullopt;
}

Rect footprint(Placement p, const Extent &e, const Rect &s, double margin)
{
    const Edge edge = edgeOf(p);
    const int end = endOf(p);
    if (!isVertical(p)) {
        const double y = edge == Edge::Bottom ? s.bottom() - margin - e.thickness : s.y + margin;
        const double x = end < 0 ? s.x + margin : end > 0 ? s.right() - margin - e.length : s.x + s.width / 2 - e.centeredClockOffset();
        return {x, y, e.length, e.thickness};
    }
    const double x = edge == Edge::Right ? s.right() - margin - e.thickness : s.x + margin;
    const double y = end < 0 ? s.y + margin : s.bottom() - margin - e.length;
    return {x, y, e.thickness, e.length};
}

Point clockCenter(Placement p, const Extent &e, double clockLength, const Rect &screen, double margin)
{
    const Rect f = footprint(p, e, screen, margin);
    const int end = endOf(p);
    if (!isVertical(p)) {
        const double x = end < 0 ? f.x + clockLength / 2 : end > 0 ? f.right() - clockLength / 2 : f.x + e.centeredClockOffset();
        return {x, f.y + f.height / 2};
    }
    const double y = end < 0 ? f.y + clockLength / 2 : f.bottom() - clockLength / 2;
    return {f.x + f.width / 2, y};
}

int orderDirection(Placement p)
{
    return endOf(p) > 0 ? -1 : 1;
}

Placement nearestPlacement(Point dropped, const Extent &e, double clockLength, const Rect &screen, double margin)
{
    // In a corner two placements share the clock's spot (bottom left and
    // left bottom): the edge nearest to where it was dropped decides.
    const Edge edge = nearestEdge(dropped, screen);
    Placement best = allPlacements.front();
    double bestDistance = -1;
    for (Placement p : allPlacements) {
        const Point c = clockCenter(p, e, clockLength, screen, margin);
        const double d = std::hypot(c.x - dropped.x, c.y - dropped.y);
        const bool tie = bestDistance >= 0 && std::abs(d - bestDistance) < 0.5;
        if (bestDistance < 0 || (d < bestDistance && !tie) || (tie && edgeOf(p) == edge && edgeOf(best) != edge)) {
            best = p;
            bestDistance = std::min(d, bestDistance < 0 ? d : bestDistance);
        }
    }
    return best;
}

Edge nearestEdge(Point p, const Rect &s)
{
    const double top = p.y - s.y, bottom = s.bottom() - p.y, left = p.x - s.x, right = s.right() - p.x;
    const double m = std::min({top, bottom, left, right});
    return m == bottom ? Edge::Bottom : m == top ? Edge::Top : m == left ? Edge::Left : Edge::Right;
}

std::vector<Placement> searchOrder(Placement from, const Extent &e, const Rect &s, TieBreak tie, double margin, double clockLength)
{
    const double clock = clockLength < 0 ? e.thickness : clockLength;
    const double perimeter = 2 * (s.width + s.height);
    const double origin = perimeterAt(clockCenter(from, e, clock, s, margin), edgeOf(from), s);
    struct Candidate {
        Placement placement;
        double distance;
        bool clockwise;
    };
    std::vector<Candidate> candidates;
    for (Placement p : allPlacements) {
        if (p == from) {
            continue;
        }
        double d = perimeterAt(clockCenter(p, e, clock, s, margin), edgeOf(p), s) - origin;
        d = std::fmod(d + perimeter, perimeter); // clockwise distance
        const bool clockwise = d <= perimeter - d;
        candidates.push_back({p, std::min(d, perimeter - d), clockwise});
    }
    std::stable_sort(candidates.begin(), candidates.end(), [tie](const Candidate &a, const Candidate &b) {
        if (std::fabs(a.distance - b.distance) > 0.5) {
            return a.distance < b.distance;
        }
        const bool preferClockwise = tie == TieBreak::ClockwiseFirst;
        return a.clockwise == preferClockwise && b.clockwise != preferClockwise;
    });
    std::vector<Placement> out;
    for (const Candidate &c : candidates) {
        out.push_back(c.placement);
    }
    return out;
}

FanFacing fanFacing(Edge e)
{
    switch (e) {
    case Edge::Bottom:
        return {false, 270}; // left, up, right
    case Edge::Top:
        return {false, 90}; // right, down, left
    case Edge::Left:
        return {false, 0}; // up, right, down
    case Edge::Right:
        return {false, 180}; // down, left, up
    }
    return {};
}

FanFacing fanFacing(Placement p)
{
    switch (p) {
    case Placement::BottomCenter:
    case Placement::TopCenter:
        return fanFacing(edgeOf(p));
    case Placement::BottomLeft:
    case Placement::LeftBottom:
        return {true, 0}; // up to right
    case Placement::BottomRight:
    case Placement::RightBottom:
        return {true, 270}; // left to up
    case Placement::TopLeft:
    case Placement::LeftTop:
        return {true, 90}; // right to down
    case Placement::TopRight:
    case Placement::RightTop:
        return {true, 180}; // down to left
    }
    return {};
}

FanFacing fanFacing(Placement p, int slices, bool fromClock)
{
    const FanFacing usual = fanFacing(p);
    if (!usual.corner || fromClock || slices <= 0 || 90.0 / slices >= minSliceArc) {
        return usual;
    }
    return fanFacing(edgeOf(p));
}

bool fanFits(const FanFacing &f, Point apex, double radius, const Rect &screen)
{
    constexpr double pi = 3.14159265358979323846;
    const double span = f.corner ? 90 : 180;
    const auto inside = [&](double degrees) {
        const double a = degrees * pi / 180;
        const double x = apex.x + radius * std::sin(a);
        const double y = apex.y - radius * std::cos(a);
        constexpr double slack = 0.5;
        return x >= screen.x - slack && x <= screen.right() + slack && y >= screen.y - slack && y <= screen.bottom() + slack;
    };
    if (!inside(f.spanStart) || !inside(f.spanStart + span)) {
        return false;
    }
    for (double q = std::ceil(f.spanStart / 90) * 90; q < f.spanStart + span; q += 90) {
        if (!inside(q)) {
            return false;
        }
    }
    return true;
}

namespace
{
constexpr double degreesToRadians = 3.14159265358979323846 / 180;

// The along-the-edge extent of a fan relative to its apex: the smallest and
// largest offset of its rim's ends and quarter points.
std::pair<double, double> alongExtent(const FanFacing &f, Edge e, double radius)
{
    const bool alongX = e == Edge::Top || e == Edge::Bottom;
    const double span = f.corner ? 90 : 180;
    double lo = 0, hi = 0;
    const auto take = [&](double degrees) {
        const double a = degrees * degreesToRadians;
        const double off = alongX ? radius * std::sin(a) : -radius * std::cos(a);
        lo = std::min(lo, off);
        hi = std::max(hi, off);
    };
    take(f.spanStart);
    take(f.spanStart + span);
    for (double q = std::ceil(f.spanStart / 90) * 90; q < f.spanStart + span; q += 90) {
        take(q);
    }
    return {lo, hi};
}

// The apex moved along the edge just far enough for the fan's extent to lie
// within the screen along it (unchanged if it already does or cannot).
Point shifted(const FanFacing &f, Edge e, Point apex, double radius, const Rect &screen)
{
    const bool alongX = e == Edge::Top || e == Edge::Bottom;
    const auto [lo, hi] = alongExtent(f, e, radius);
    const double start = alongX ? screen.x : screen.y;
    const double end = alongX ? screen.right() : screen.bottom();
    double at = alongX ? apex.x : apex.y;
    if (hi - lo > end - start) {
        return apex;
    }
    at = std::clamp(at, start - lo, end - hi);
    return alongX ? Point{at, apex.y} : Point{apex.x, at};
}
} // namespace

FanPlacement fittingFan(const FanFacing &usual, Edge e, Point apex, double radius, const Rect &screen)
{
    std::vector<FanFacing> facings{usual};
    const FanFacing half = fanFacing(e);
    const FanFacing firstQuarter{true, half.spanStart};
    const FanFacing secondQuarter{true, std::fmod(half.spanStart + 90, 360)};
    if (usual.corner) {
        // The other quarter into the screen.
        facings.push_back(std::fabs(usual.spanStart - firstQuarter.spanStart) < 1e-9 ? secondQuarter : firstQuarter);
    } else {
        // A quarter toward the side with more room. Clockwise from the half
        // fan's start: on the bottom edge (270) the first quarter points left
        // (toward x = 0), on the top edge (90) right, on the left edge (0) up,
        // on the right edge (180) down.
        const bool alongX = e == Edge::Top || e == Edge::Bottom;
        const double roomBefore = alongX ? apex.x - screen.x : apex.y - screen.y;
        const double roomAfter = alongX ? screen.right() - apex.x : screen.bottom() - apex.y;
        const bool firstPointsBefore = e == Edge::Bottom || e == Edge::Left;
        const bool firstHasMoreRoom = firstPointsBefore ? roomBefore >= roomAfter : roomAfter >= roomBefore;
        facings.push_back(firstHasMoreRoom ? firstQuarter : secondQuarter);
        facings.push_back(firstHasMoreRoom ? secondQuarter : firstQuarter);
    }
    for (const FanFacing &f : facings) {
        if (fanFits(f, apex, radius, screen)) {
            return {f, apex};
        }
        const Point moved = shifted(f, e, apex, radius, screen);
        if (fanFits(f, moved, radius, screen)) {
            return {f, moved};
        }
    }
    return {usual, apex};
}

Point fanApex(Edge e, const Rect &f, double pillThickness, double along)
{
    switch (e) {
    case Edge::Bottom:
        return {along, f.y + (f.height - pillThickness) / 2};
    case Edge::Top:
        return {along, f.bottom() - (f.height - pillThickness) / 2};
    case Edge::Left:
        return {f.right() - (f.width - pillThickness) / 2, along};
    case Edge::Right:
        return {f.x + (f.width - pillThickness) / 2, along};
    }
    return {};
}

} // namespace ticktock::timepiece
