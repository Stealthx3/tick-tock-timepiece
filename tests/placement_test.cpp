// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The ten placements (rule 4.8), the dodge search order (rule 4.17, plate
// p. 94) and how the fans face (rules 4.2, 4.13, plate p. 90).

#include "placement.h"

#include <QTest>

using namespace ticktock::timepiece;

namespace
{
const Rect screen{0, 0, 1920, 1080};
const Extent extent{300, 44};
const Parts parts = Parts::of(extent, 44);
} // namespace

class PlacementTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void tenPlacementsWithNames()
    {
        QCOMPARE(allPlacements.size(), 10u);
        for (Placement p : allPlacements) {
            QCOMPARE(placementNamed(nameOf(p)).value(), p);
        }
        QVERIFY(!placementNamed("left-center")); // no centered side placement
        int centered = 0, vertical = 0;
        for (Placement p : allPlacements) {
            centered += isCentered(p);
            vertical += isVertical(p);
        }
        QCOMPARE(centered, 2);
        QCOMPARE(vertical, 4);
    }

    void footprintsSitOnTheirEdge()
    {
        const Rect bc = footprint(Placement::BottomCenter, extent, screen, 6);
        QCOMPARE(bc, (Rect{810, 1030, 300, 44}));
        QCOMPARE(footprint(Placement::TopLeft, extent, screen, 6), (Rect{6, 6, 300, 44}));
        QCOMPARE(footprint(Placement::BottomRight, extent, screen, 6), (Rect{1614, 1030, 300, 44}));
        // On a side edge it runs vertically (rule 4.8).
        QCOMPARE(footprint(Placement::LeftBottom, extent, screen, 6), (Rect{6, 774, 44, 300}));
        QCOMPARE(footprint(Placement::RightTop, extent, screen, 6), (Rect{1870, 6, 44, 300}));
        for (Placement p : allPlacements) {
            QVERIFY(screen.contains(footprint(p, extent, screen)));
        }
    }

    void clockSitsInTheMiddleOrAtTheCornerEnd()
    {
        QCOMPARE(clockCenter(Placement::BottomCenter, extent, 44, screen, 6), (Point{960, 1052}));
        QCOMPARE(clockCenter(Placement::BottomLeft, extent, 44, screen, 6), (Point{28, 1052}));
        QCOMPARE(clockCenter(Placement::BottomRight, extent, 44, screen, 6), (Point{1892, 1052}));
        QCOMPARE(clockCenter(Placement::RightBottom, extent, 44, screen, 6), (Point{1892, 1052}));
        QCOMPARE(clockCenter(Placement::LeftTop, extent, 44, screen, 6), (Point{28, 28}));
        // The order mirrors at the right or bottom end.
        QCOMPARE(orderDirection(Placement::BottomLeft), 1);
        QCOMPARE(orderDirection(Placement::BottomRight), -1);
        QCOMPARE(orderDirection(Placement::LeftBottom), -1);
        QCOMPARE(orderDirection(Placement::BottomCenter), 1);
    }

    // Rule 4.15: dragged, The Timepiece lands at the placement whose clock
    // spot is nearest to where its clock was let go; in a corner, the edge
    // nearest to the drop decides between the two placements there.
    void dropsAtTheNearestPlacement()
    {
        for (Placement p : allPlacements) {
            const Point c = clockCenter(p, extent, 44, screen, 6);
            // A little into the screen from its own edge.
            const Edge e = edgeOf(p);
            const Point in{c.x + (e == Edge::Left ? 20 : e == Edge::Right ? -20 : 0), c.y + (e == Edge::Top ? 20 : e == Edge::Bottom ? -20 : 0)};
            if (!isInCorner(p)) {
                QCOMPARE(std::string(nameOf(nearestPlacement(in, parts, screen, 6))), std::string(nameOf(p)));
            }
        }
        QCOMPARE(nearestPlacement({700, 900}, parts, screen, 6), Placement::BottomCenter);
        QCOMPARE(nearestPlacement({300, 1050}, parts, screen, 6), Placement::BottomLeft);
        QCOMPARE(nearestPlacement({40, 980}, parts, screen, 6), Placement::LeftBottom);
        QCOMPARE(nearestPlacement({60, 1060}, parts, screen, 6), Placement::BottomLeft);
        QCOMPARE(nearestPlacement({1880, 60}, parts, screen, 6), Placement::RightTop);
        QCOMPARE(nearestPlacement({1700, 15}, parts, screen, 6), Placement::TopRight);
        QCOMPARE(nearestEdge({5, 540}, screen), Edge::Left);
        QCOMPARE(nearestEdge({960, 1070}, screen), Edge::Bottom);
    }

    // Plate p. 94: from bottom center, the bottom-right corner is checked
    // first, then the bottom left; the corner comes before the next edge.
    void searchIsNearestFirstAlongTheEdges()
    {
        const auto order = searchOrder(Placement::BottomCenter, parts, screen);
        QCOMPARE(order.size(), 9u);
        QCOMPARE(order[0], Placement::BottomRight);
        QCOMPARE(order[1], Placement::BottomLeft);
        QCOMPARE(order[2], Placement::RightBottom);
        QCOMPARE(order[3], Placement::LeftBottom);
        QCOMPARE(order.back(), Placement::TopCenter);
        // The motion studies' guess, clockwise first on a tie.
        const auto cw = searchOrder(Placement::BottomCenter, parts, screen, TieBreak::ClockwiseFirst);
        QCOMPARE(cw[0], Placement::BottomLeft);
        QCOMPARE(cw[1], Placement::BottomRight);
    }

    void searchFromACornerStaysNearby()
    {
        const auto order = searchOrder(Placement::BottomRight, parts, screen);
        // The side placement in the same corner is nearest.
        QCOMPARE(order[0], Placement::RightBottom);
        QCOMPARE(order[1], Placement::BottomCenter);
    }

    // Rule 4.2 and plate p. 90: a half circle facing into the screen on an
    // edge, a quarter fan in a corner, slices clockwise.
    void fansFaceIntoTheScreen()
    {
        QCOMPARE(fanFacing(Placement::BottomCenter).corner, false);
        QCOMPARE(fanFacing(Placement::BottomCenter).spanStart, 270.0);
        QCOMPARE(fanFacing(Placement::TopCenter).spanStart, 90.0);
        QCOMPARE(fanFacing(Placement::BottomLeft).corner, true);
        QCOMPARE(fanFacing(Placement::BottomLeft).spanStart, 0.0);
        QCOMPARE(fanFacing(Placement::BottomRight).spanStart, 270.0);
        QCOMPARE(fanFacing(Placement::TopRight).spanStart, 180.0);
        QCOMPARE(fanFacing(Placement::LeftTop).spanStart, 90.0);
        QCOMPARE(fanFacing(Edge::Left).spanStart, 0.0);
        // LW-11: a fan from a band in a corner whose slices a quarter does
        // not hold (the engine's fanFormFor) opens as its edge's half fan;
        // the clock's own fans stay quarter fans (rule 4.2), and an edge
        // keeps its half fan.
        QCOMPARE(fanFacing(Placement::BottomRight, true, false).corner, true);
        QCOMPARE(fanFacing(Placement::BottomRight, false, false).corner, false);
        QCOMPARE(fanFacing(Placement::BottomRight, false, false).spanStart, 270.0);
        QCOMPARE(fanFacing(Placement::RightTop, false, false).spanStart, 180.0);
        QCOMPARE(fanFacing(Placement::BottomRight, false, true).corner, true);
        QCOMPARE(fanFacing(Placement::BottomCenter, false, false).corner, false);
        QCOMPARE(fanFacing(Placement::BottomCenter, true, false).corner, false);
        QCOMPARE(fanFacing(Edge::Right).spanStart, 180.0);
    }

    // The fan rests on the inner edge of the pills; the clock covers its base.
    void apexOnThePillsInnerEdge()
    {
        const Rect f = footprint(Placement::BottomCenter, extent, screen, 6);
        QCOMPARE(fanApex(Edge::Bottom, f, 32, 960), (Point{960, 1036}));
        const Rect t = footprint(Placement::TopCenter, extent, screen, 6);
        QCOMPARE(fanApex(Edge::Top, t, 32, 960), (Point{960, 44}));
        const Rect l = footprint(Placement::LeftTop, extent, screen, 6);
        QCOMPARE(fanApex(Edge::Left, l, 32, 100), (Point{44, 100}));
    }

    // Maintainer decision, 2026-11-30, adding to rule 4.2: a fan that would
    // be cut off by the screen shifts along the edge past the clock, or flips
    // to the side with room; otherwise it stays as rule 4.2 has it.
    void fansShiftOrFlipWhenCutOff()
    {
        const Rect screen{0, 0, 1280, 800};
        const FanFacing half = fanFacing(Edge::Bottom);
        // Room for it: unchanged.
        FanPlacement f = fittingFan(half, Edge::Bottom, {640, 756}, 150, screen);
        QCOMPARE(f.facing.spanStart, 270.0);
        QCOMPARE(f.apex, (Point{640, 756}));
        // Near the left end: the half fan shifts right, just far enough.
        f = fittingFan(half, Edge::Bottom, {100, 756}, 150, screen);
        QVERIFY(!f.facing.corner);
        QCOMPARE(f.apex, (Point{150, 756}));
        // Wider than the screen: a quarter fan toward the side with room,
        // shifted to fit (the left quarter here: both sides have the same room).
        f = fittingFan(half, Edge::Bottom, {640, 756}, 700, screen);
        QVERIFY(f.facing.corner);
        QCOMPARE(f.facing.spanStart, 270.0);
        QCOMPARE(f.apex, (Point{700, 756}));
        // A corner keeps its quarter fan while it fits...
        const FanFacing corner = fanFacing(Placement::BottomLeft);
        f = fittingFan(corner, Edge::Bottom, {30, 756}, 150, screen);
        QCOMPARE(f.facing.spanStart, corner.spanStart);
        QCOMPARE(f.apex, (Point{30, 756}));
        // ...and shifts along the edge when it would be cut off.
        f = fittingFan(corner, Edge::Bottom, {1200, 756}, 150, screen);
        QCOMPARE(f.facing.spanStart, corner.spanStart);
        QCOMPARE(f.apex, (Point{1130, 756}));
        // A side edge: a quarter fan from near the bottom flips upward.
        const FanFacing leftBottom = fanFacing(Placement::LeftTop); // right to down
        f = fittingFan(leftBottom, Edge::Left, {28, 760}, 150, screen);
        QVERIFY(fanFits(f.facing, f.apex, 150, screen));
        // Too deep for the screen: nothing fits, the usual fan stays.
        f = fittingFan(half, Edge::Bottom, {640, 756}, 900, screen);
        QCOMPARE(f.facing.spanStart, 270.0);
        QCOMPARE(f.apex, (Point{640, 756}));
    }
};

QTEST_GUILESS_MAIN(PlacementTest)
#include "placement_test.moc"
