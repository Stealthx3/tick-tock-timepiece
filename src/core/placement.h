// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Where The Timepiece sits: the ten placements (rule 4.8), the room each one
// takes on screen, the order dodge tries them in (rule 4.17), and how the
// fans it opens face (rules 4.2, 4.13 to 4.15). Geometry only: nothing here
// draws.
//
// Conventions: logical pixels, y grows downward; angles in degrees, clockwise
// from 12 o'clock (as in tick-tock-pie-engine's geometry.h).

#pragma once

#include <array>
#include <optional>
#include <string_view>
#include <vector>

namespace ticktock::timepiece
{

struct Point {
    double x = 0;
    double y = 0;
    bool operator==(const Point &) const = default;
};

struct Rect {
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;

    double right() const
    {
        return x + width;
    }
    double bottom() const
    {
        return y + height;
    }
    Point center() const
    {
        return {x + width / 2, y + height / 2};
    }
    bool isEmpty() const
    {
        return width <= 0 || height <= 0;
    }
    /// True when the two overlap by a positive area (touching edges do not count).
    bool intersects(const Rect &o) const;
    /// True when the two overlap by more than `slack` both across and along.
    bool overlapsBy(const Rect &o, double slack) const;
    /// True when `o` lies wholly inside this rectangle.
    bool contains(const Rect &o) const;
    bool contains(Point p) const;
    bool operator==(const Rect &) const = default;
};

enum class Edge { Top, Right, Bottom, Left };

/// The ten placements of rule 4.8 and the Planning sketch: centered on the top
/// or bottom edge; aligned to either end of the top or bottom edge; and at
/// either end of each side edge, where The Timepiece runs vertically. There is
/// no centered placement on a side edge.
enum class Placement {
    BottomCenter, ///< The drawn default (rule 4.8, plates pp. 86 and 88).
    BottomLeft,
    BottomRight,
    TopCenter,
    TopLeft,
    TopRight,
    LeftTop,
    LeftBottom,
    RightTop,
    RightBottom,
};

inline constexpr std::array<Placement, 10> allPlacements{
    Placement::BottomCenter,
    Placement::BottomLeft,
    Placement::BottomRight,
    Placement::TopCenter,
    Placement::TopLeft,
    Placement::TopRight,
    Placement::LeftTop,
    Placement::LeftBottom,
    Placement::RightTop,
    Placement::RightBottom,
};

Edge edgeOf(Placement p);
/// Centered on its edge (only the top and bottom edges have one).
bool isCentered(Placement p);
/// Aligned to a corner: the clock sits at the corner end and the order mirrors (rule 4.8).
bool isInCorner(Placement p);
/// On a side edge The Timepiece runs vertically (rule 4.8).
bool isVertical(Placement p);
std::string_view nameOf(Placement p);
std::optional<Placement> placementNamed(std::string_view name);

/// The Timepiece's size laid out along an edge: its length along the edge and
/// its thickness across it (the clock's bulge included). The renderer
/// measures it; it does not change with the placement, only turns with it.
struct Extent {
    double length = 0;
    double thickness = 0;
    /// In the centered layout, from the start of the length (left or top) to
    /// the clock's center; negative: the middle. Centered, the clock sits in
    /// the middle of its edge even when the two sides differ by an icon
    /// (rule 4.8).
    double clockOffset = -1;

    double centeredClockOffset() const
    {
        return clockOffset < 0 ? length / 2 : clockOffset;
    }
};

/// What The Timepiece is made of, as lengths along its edge: everything the
/// renderer measures, and nothing that depends on where The Timepiece is. Its
/// length differs by placement (centered, the icons take two bands instead of
/// one), so the core works it out for each placement: handed the length of the
/// current one only, it would judge the others by a wrong size, and the
/// renderer would have to measure again after every move, in a circle.
struct Parts {
    double thickness = 44; ///< Across the edge, the clock's bulge included.
    double clock = 44; ///< The clock, along the edge it is on.
    double before = 0; ///< Centered: all that comes before the clock.
    double after = 0; ///< Centered: all that comes after it.
    double aligned = 0; ///< Aligned to a corner: all that follows the clock.
    double bead = 0; ///< The clock folded into the bead; 0: at 75 % (rule 4.22).

    bool operator==(const Parts &) const = default;

    /// The same length in every layout, `clockLength` of it the clock's.
    static Parts of(const Extent &e, double clockLength)
    {
        const double before = e.centeredClockOffset() - clockLength / 2;
        return {e.thickness, clockLength, before, e.length - clockLength - before, e.length - clockLength, 0};
    }
    double beadLength() const
    {
        return bead > 0 ? bead : beadScale * clock;
    }
    /// Rule 4.22: folded into the bead the clock is 75 % of its size.
    static constexpr double beadScale = 0.75;
    /// Laid out centered: at the centered placements, and an opened bead in
    /// their zones.
    Extent centered() const
    {
        return {before + clock + after, thickness, before + clock / 2};
    }
    /// Laid out as it is at p.
    Extent at(Placement p) const
    {
        return isCentered(p) ? centered() : Extent{clock + aligned, thickness};
    }
};

/// PLACEHOLDER gap between The Timepiece and the screen edge; no document sets it.
inline constexpr double defaultMargin = 6;

/// The room The Timepiece takes at a placement.
Rect footprint(Placement p, const Extent &e, const Rect &screen, double margin = defaultMargin);

/// Where the clock's center is at a placement: the middle when centered, the
/// corner end when aligned (rule 4.8). `clockLength` is how much of the
/// length the clock takes.
Point clockCenter(Placement p, const Extent &e, double clockLength, const Rect &screen, double margin = defaultMargin);

/// Which way the order runs from the clock outwards when aligned, and for a
/// centered placement which side is "before" the clock: +1 when the items
/// before the clock come first in reading order (left or top), -1 when the
/// order mirrors (aligned to the right or bottom end).
int orderDirection(Placement p);

/// Where a dragged Timepiece lands (rule 4.15, "by dragging it to any
/// spot"): the placement whose clock spot is nearest to where the clock was
/// dropped. "Any spot" is one of the ten placements of rule 4.8, not a free
/// position (maintainer decision 36, 2026-11-30).
Placement nearestPlacement(Point droppedClock, const Parts &parts, const Rect &screen, double margin = defaultMargin);

/// The screen edge nearest to a point.
Edge nearestEdge(Point p, const Rect &screen);

/// Ties in the dodge search: placements equally near on either side.
enum class TieBreak {
    /// Counterclockwise round the screen first. From bottom center that is the
    /// bottom-right corner first, as on the dodge plate (p. 94), which checks
    /// bottom right before moving to bottom left.
    CounterclockwiseFirst,
    /// Clockwise first, as the motion studies' guess says ("clockwise first on
    /// a tie", dodge study); from bottom center that is bottom left first.
    ClockwiseFirst,
};
/// PLACEHOLDER (open point): the dodge plate and the motion studies' guess
/// disagree on ties; the plate is followed until the artbook's owner rules.
inline constexpr TieBreak defaultTieBreak = TieBreak::CounterclockwiseFirst;

/// Every other placement, nearest first along the edges from `from`
/// (rule 4.17, plate p. 94; motion studies, dodge: "checked nearest first
/// along the edges"). Distance is measured round the screen's perimeter
/// between the clock's spots at each placement, so a corner is reached
/// before the next edge.
std::vector<Placement> searchOrder(Placement from,
                                   const Parts &parts,
                                   const Rect &screen,
                                   TieBreak tie = defaultTieBreak,
                                   double margin = defaultMargin);

/// How a fan opened from The Timepiece faces, for tick-tock-pie-engine's
/// Anchor: a half circle facing into the screen along an edge, a quarter fan
/// into the screen in a corner (rules 4.2, 4.13 to 4.15, plate p. 90). Slices
/// keep their clockwise order in every placement.
struct FanFacing {
    bool corner = false; ///< Quarter fan (span 90); otherwise a half circle (span 180).
    double spanStart = 270; ///< First angle the slices cover, clockwise.
};
/// PLACEHOLDER (open point): every fan of a Timepiece aligned to a corner is a
/// quarter fan, whether it opens from the clock (at the corner end) or from a
/// band further along; rule 4.2 says only "in a corner it opens as a quarter
/// fan".
FanFacing fanFacing(Placement p);
FanFacing fanFacing(Edge e);
/// The usual facing for a fan. A fan from the clock keeps fanFacing(p)
/// (rule 4.2: a quarter fan in a corner). A fan from a band in a corner
/// placement whose slices a quarter does not hold (`quarterHolds` false)
/// opens as the half fan of its edge instead (LW-11; the open point above),
/// placed by fittingFan like any other. The renderer asks the pie engine,
/// whose PieController::fanFormFor(count) holds the slice-arc floor
/// (pie-engine#99, Metrics::minSliceArc): a quarter holds them only when it
/// answers CornerFan. On an edge the half fan stays whatever the count
/// (rule 4.2; the live walk found eight slices fine at bottom center).
FanFacing fanFacing(Placement p, bool quarterHolds, bool fromClock);

/// Whether a fan of `radius` with its apex at `apex`, facing `f`, lies whole
/// on `screen` (its rim's ends and every quarter point between them).
bool fanFits(const FanFacing &f, Point apex, double radius, const Rect &screen);

/// Where a fan opens and how it faces.
struct FanPlacement {
    FanFacing facing;
    Point apex;
};

/// The fan to open when the usual one would be cut off by the screen (high
/// zoom, a small screen). Maintainer decision, 2026-11-30, adding to rule
/// 4.2 (which keeps the quarter fan in a corner and the half fan on an
/// edge): "the fan switches position, like the recall". Tried in order, the
/// first that fits whole is taken:
///   1. the usual fan at its apex;
///   2. the usual fan shifted along the edge, past the clock, just far
///      enough to fit (as the recall's pie goes past the pill);
///   3. for a quarter fan, the other quarter into the screen; for a half fan,
///      a quarter fan toward the side with more room; each at its apex, then
///      shifted.
/// If none fits, the usual fan at its apex. `radius` is the fan's at the
/// current zoom; the apex moves only along the edge.
FanPlacement fittingFan(const FanFacing &usual, Edge e, Point apex, double radius, const Rect &screen);

/// The fan's apex: on the inner edge of the pills (the edge facing into the
/// screen), at `along` on the Timepiece's axis (x on a horizontal edge, y on a
/// side edge). The clock bulges past the pills and covers the lowest strip
/// (rule 4.2). `pillThickness` is the pills' thickness, centered in the
/// footprint's thickness.
Point fanApex(Edge e, const Rect &footprint, double pillThickness, double along);

/// The shared sizing rule: the clock's diameter on a screen of this logical
/// size, before the person's own zoom and Size. About 6 % of the screen's
/// height (its shorter side, so a portrait screen is not oversized), from 44
/// to 80 logical px. Logical px already carry Plasma's scale factor.
/// PLACEHOLDER clamps.
inline double clockForScreen(double width, double height)
{
    const double d = 0.06 * (width < height ? width : height);
    return d < 44 ? 44 : d > 80 ? 80 : d;
}

} // namespace ticktock::timepiece
