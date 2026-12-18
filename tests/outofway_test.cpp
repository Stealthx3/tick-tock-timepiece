// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Getting out of the way: dodge (rule 4.17, plate p. 94), bead (rule 4.18,
// plate p. 95), sliver (rule 4.19, plate p. 96) and behind (rule 4.20,
// plate p. 97), in that order of priority.

#include "outofway.h"

#include <QTest>

using namespace ticktock::timepiece;

namespace
{
const Rect screen{0, 0, 1920, 1080};

WindowInfo window(const std::string &id, Rect r, int stacking = 1)
{
    WindowInfo w;
    w.id = id;
    w.geometry = r;
    w.stacking = stacking;
    return w;
}

WindowInfo maximized(const std::string &id, int stacking = 1)
{
    WindowInfo w = window(id, screen, stacking);
    w.maximized = true;
    return w;
}

OutOfWay make()
{
    OutOfWay o;
    o.setScreen(screen);
    o.setExtent({300, 44}, 44);
    return o;
}
} // namespace

class OutOfWayTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void restsAtBottomCenter()
    {
        OutOfWay o = make();
        QCOMPARE(o.state().presence, Presence::Placed);
        QCOMPARE(o.state().placement, Placement::BottomCenter);
        QVERIFY(!o.state().dodged);
        QVERIFY(o.state().centeredLayout);
        // A window elsewhere changes nothing.
        o.setWindows({window("a", {100, 100, 600, 400})});
        QCOMPARE(o.state().placement, Placement::BottomCenter);
    }

    void dodgesToTheNearestFreePlacement()
    {
        OutOfWay o = make();
        int changes = 0;
        o.changed = [&] {
            ++changes;
        };
        o.setWindows({window("editor", {600, 600, 700, 470})});
        QCOMPARE(o.state().presence, Presence::Placed);
        QCOMPARE(o.state().placement, Placement::BottomRight);
        QVERIFY(o.state().dodged);
        QCOMPARE(o.state().reason, std::string("dodged"));
        QVERIFY(changes > 0);
    }

    // Plate p. 94: a window is dragged over The Timepiece's spot; the
    // bottom-right corner would cover the browser, so it is skipped, and The
    // Timepiece moves to the bottom left.
    void theDodgePlate()
    {
        OutOfWay o = make();
        const WindowInfo browser = window("browser", {1300, 500, 620, 580});
        o.setWindows({browser});
        QCOMPARE(o.state().placement, Placement::BottomCenter);
        o.setWindows({browser, window("editor", {600, 600, 700, 470})});
        QCOMPARE(o.state().placement, Placement::BottomLeft);
        QVERIFY(!o.state().centeredLayout); // aligned: the clock at the corner end
    }

    void staysWhereItWentWhileThatStaysFree()
    {
        OutOfWay o = make();
        o.setWindows({window("editor", {600, 600, 700, 470})});
        QCOMPARE(o.state().placement, Placement::BottomRight);
        // Another window covers bottom left: no reason to move.
        o.setWindows({window("editor", {600, 600, 700, 470}), window("x", {0, 700, 300, 380})});
        QCOMPARE(o.state().placement, Placement::BottomRight);
    }

    void returnsWhenTheSpaceClears()
    {
        OutOfWay o = make();
        o.setWindows({window("editor", {600, 600, 700, 470})});
        QCOMPARE(o.state().placement, Placement::BottomRight);
        o.setWindows({window("editor", {600, 100, 700, 470})});
        QCOMPARE(o.state().placement, Placement::BottomCenter);
        QCOMPARE(o.state().reason, std::string("default free"));
    }

    void turnsACornerOnlyOntoAnOpenSide()
    {
        OutOfWay o = make();
        // The whole bottom edge is taken (and with it the lower ends of both
        // sides), and the left side too: up the right side.
        o.setWindows({window("strip", {0, 900, 1920, 180}), window("left", {0, 0, 200, 1080})});
        QCOMPARE(o.state().placement, Placement::RightTop);
        QVERIFY(isVertical(o.state().placement));
    }

    void minimizedAndOffscreenWindowsDoNotCount()
    {
        OutOfWay o = make();
        WindowInfo w = window("min", {600, 600, 700, 470});
        w.minimized = true;
        o.setWindows({w, window("other screen", {1920, 0, 1920, 1080})});
        QCOMPARE(o.state().placement, Placement::BottomCenter);
    }

    // Plate p. 95: a maximized editor covers every placement: the bead.
    // Rule 4.17 (artbook 5.12): an overlap of 8 px or less does not cover.
    void aSmallOverlapDoesNotCover()
    {
        OutOfWay o = make();
        const Rect f = o.state().footprint;
        // Reaching 8 px into the footprint from above: stays.
        o.setWindows({window("a", {f.x, f.y - 400, f.width, 408})});
        QCOMPARE(o.state().placement, Placement::BottomCenter);
        // Nine: covers, and it dodges.
        o.setWindows({window("a", {f.x, f.y - 400, f.width, 409})});
        QVERIFY(o.state().placement != Placement::BottomCenter);
        // Across the whole height but only 8 px along: stays.
        o.setWindows({window("a", {f.right() - 8, 0, 600, 1080})});
        QCOMPARE(o.state().placement, Placement::BottomCenter);
    }

    void beadWhenThereIsNoRoom()
    {
        OutOfWay o = make();
        o.setWindows({maximized("editor")});
        QCOMPARE(o.state().presence, Presence::Bead);
        // LW-77 (rule 4.18 amended): over a maximized window, the nearest
        // bottom corner, off the app's controls (from the middle: right).
        QCOMPARE(o.state().placement, Placement::BottomRight);
        QCOMPARE(o.state().reason, std::string("no room"));
        // The bead is the clock's spot there.
        QCOMPARE(o.state().footprint.width, 33.0); // rule 4.22: 75 %
        QCOMPARE(o.state().footprint.center(), (Point{1892, 1052}));
        o.setWindows({});
        QCOMPARE(o.state().presence, Presence::Placed);
        QCOMPARE(o.state().placement, Placement::BottomCenter);
    }

    // LW-77: with no room but no maximized or fullscreen window, the bead
    // stays where The Timepiece was (rule 4.18): bottom center here.
    void beadStaysWithoutAFullWindow()
    {
        OutOfWay o = make();
        // Covers every placement, yet is neither maximized nor the whole
        // screen (not borderless fullscreen either).
        o.setWindows({window("big", {0, 0, 1920, 1079})});
        QCOMPARE(o.state().presence, Presence::Bead);
        QCOMPARE(o.state().placement, Placement::BottomCenter);
        QCOMPARE(o.state().footprint.center(), (Point{960, 1052}));
        // Maximized: the nearest bottom corner.
        o.setWindows({maximized("big")});
        QCOMPARE(o.state().placement, Placement::BottomRight);
    }

    // LW-77: a bead the person dragged stays where it was put; one from the
    // left half goes to the bottom-left corner.
    void beadGoesToABottomCornerUnlessMoved()
    {
        OutOfWay o = make();
        o.setDefaultPlacement(Placement::LeftTop);
        o.setWindows({maximized("editor")});
        QCOMPARE(o.state().presence, Presence::Bead);
        QCOMPARE(o.state().placement, Placement::BottomLeft);
        o.moveBead({1919, 400});
        QCOMPARE(edgeOf(o.state().placement), Edge::Right);
        o.setWindows({maximized("editor"), window("other", {0, 0, 400, 300}, 2)});
        QCOMPARE(o.state().presence, Presence::Bead);
        QCOMPARE(edgeOf(o.state().placement), Edge::Right); // still where it was put
    }

    void beadFromADodgePlacementStaysThere()
    {
        OutOfWay o = make();
        o.setWindows({window("editor", {600, 600, 700, 470})});
        QCOMPARE(o.state().placement, Placement::BottomRight);
        o.setWindows({maximized("editor")});
        QCOMPARE(o.state().presence, Presence::Bead);
        QCOMPARE(o.state().placement, Placement::BottomRight);
        QCOMPARE(o.state().footprint.center(), (Point{1892, 1052}));
    }

    // Rule 4.18: click, hold and drag moves the bead to any edge, where it
    // stays until the default placement is free again.
    void beadMovesToAnyEdge()
    {
        OutOfWay o = make();
        o.setWindows({maximized("editor")});
        QCOMPARE(o.state().presence, Presence::Bead);
        o.moveBead({30, 400}); // let go near the left edge
        QCOMPARE(o.state().presence, Presence::Bead);
        QCOMPARE(o.state().placement, Placement::LeftTop);
        QCOMPARE(o.state().footprint.center(), (Point{28, 400}));
        // Opened, it runs along the left edge right where it sits.
        o.openBead(0);
        QCOMPARE(o.state().presence, Presence::OpenBead);
        QCOMPARE(o.state().clock, (Point{28, 400}));
        QCOMPARE(o.state().footprint.height, 300.0);
        o.advance(7000);
        QCOMPARE(o.state().footprint.center(), (Point{28, 400}));
        // Kept whole on screen, on the nearest edge.
        o.moveBead({1919, 5});
        QCOMPARE(o.state().placement, Placement::RightTop);
        QCOMPARE(o.state().footprint.center(), (Point{1892, 28}));
        // The default spot frees up: home, and the dragged spot is forgotten.
        o.setWindows({});
        QCOMPARE(o.state().presence, Presence::Placed);
        QCOMPARE(o.state().placement, Placement::BottomCenter);
        o.setWindows({maximized("editor")});
        QCOMPARE(o.state().footprint.center(), (Point{1892, 1052})); // a fresh bead: the bottom corner (LW-77)
        // Only the bead moves this way.
        o.setWindows({});
        o.moveBead({30, 400});
        QCOMPARE(o.state().placement, Placement::BottomCenter);
    }

    // Each placement's own length (2026-12-16): centered, the icons take two
    // bands. Every answer uses the length of the placement it is about, not
    // of the one it is at now.
    void eachPlacementItsOwnLength()
    {
        OutOfWay o = make();
        const Parts parts{44, 104, 80, 60, 130};
        o.setParts(parts);
        QCOMPARE(o.state().footprint, (Rect{960 - 80 - 52, 1030, 244, 44}));
        QCOMPARE(o.state().clock, (Point{960, 1052}));
        // From the middle (244 long) the corner is judged at its own 234: a
        // window reaching 8 px into that leaves it free, 18 px into 244.
        o.setWindows({window("a", {1600, 900, 88, 180})});
        QVERIFY(o.isFree(Placement::BottomRight));
        o.setWindows({});
        o.setDefaultPlacement(Placement::BottomLeft);
        QCOMPARE(o.state().footprint, (Rect{6, 1030, 234, 44}));
        QCOMPARE(o.state().clock, (Point{58, 1052}));
        o.setDefaultPlacement(Placement::RightTop);
        QCOMPARE(o.state().footprint, (Rect{1870, 6, 44, 234}));
        QCOMPARE(o.state().clock, (Point{1892, 58}));
        // The parts change while a pie holds it: the same place, its new room.
        o.setDefaultPlacement(Placement::BottomRight);
        o.setHeld(true);
        o.setParts({44, 44, 80, 60, 130});
        QCOMPARE(o.state().placement, Placement::BottomRight);
        QCOMPARE(o.state().footprint, (Rect{1914 - 174, 1030, 174, 44}));
        o.setHeld(false);
        // An opened bead takes the layout of its zone, on a side edge too (the
        // maintainer, 2026-12-18): near the top of the right edge, aligned to
        // its top end at its own length, the clock on the bead's spot.
        o.setParts(parts);
        o.setWindows({maximized("editor")});
        o.moveBead({1919, 500});
        QCOMPARE(o.state().placement, Placement::RightTop);
        o.openBead(0);
        QVERIFY(!o.state().centeredLayout);
        QCOMPARE(o.state().footprint, (Rect{1870, 500 - 52, 44, 234}));
        QCOMPARE(o.state().clock, (Point{1892, 500}));
    }

    // The wide digital face's bead keeps its shape (the maintainer,
    // 2026-12-16): a capsule lying along its edge, 75 % across and as long as
    // the renderer says (its time), whole on screen and as far from the other
    // edges as from its own wherever it is let go.
    void wideBeadLiesAlongItsEdge()
    {
        OutOfWay o = make();
        o.setParts({44, 104, 128, 128, 256, 59});
        o.setWindows({maximized("editor")});
        QCOMPARE(o.state().presence, Presence::Bead);
        QCOMPARE(o.state().footprint.width, 59.0);
        QCOMPARE(o.state().footprint.height, 33.0);
        for (const Point to : {Point{0, 0}, Point{960, 0}, Point{1919, 300}, Point{1919, 1079}, Point{5, 700}, Point{0, 1079}, Point{400, 1079}}) {
            o.moveBead(to);
            QCOMPARE(o.state().presence, Presence::Bead);
            const Rect f = o.state().footprint;
            const bool side = isVertical(o.state().placement);
            QCOMPARE(f.width, side ? 33.0 : 59.0);
            QCOMPARE(f.height, side ? 59.0 : 33.0);
            const double gap = defaultMargin + 5.5; // what 75 % leaves across the edge
            QVERIFY(f.x >= gap - 1e-9 && f.y >= gap - 1e-9);
            QVERIFY(f.right() <= 1920 - gap + 1e-9 && f.bottom() <= 1080 - gap + 1e-9);
            QCOMPARE(f.center(), o.state().clock);
        }
        // With no length of its own it is 75 % of the clock.
        o.setParts({44, 44, 128, 128, 256});
        QCOMPARE(o.state().footprint.width, 33.0);
        QCOMPARE(o.state().footprint.height, 33.0);
    }

    // Rule 4.18: a click opens the default layout where the bead sits; left
    // alone with no placement free, it folds back after a short delay.
    void openedBeadFoldsBackWhenLeftAlone()
    {
        OutOfWay o = make();
        o.setWindows({maximized("editor")});
        o.openBead(1000);
        QCOMPARE(o.state().presence, Presence::OpenBead);
        QVERIFY(!o.state().centeredLayout); // the bead is in the bottom-right corner (LW-77)
        QCOMPARE(o.state().footprint.width, 300.0);
        QCOMPARE(o.rebeadDeadline().value(), 7000.0);
        o.advance(6000);
        QCOMPARE(o.state().presence, Presence::OpenBead);
        o.activity(6500); // anything done on it starts the wait again
        o.advance(7000);
        QCOMPARE(o.state().presence, Presence::OpenBead);
        o.advance(12500);
        QCOMPARE(o.state().presence, Presence::Bead);
        QVERIFY(!o.rebeadDeadline());
    }

    // In a corner it opens aligned to that corner, the clock on the bead
    // (the maintainer, 2026-12-18; it used to open centered, moved in).
    void openedBeadInACornerIsAlignedToIt()
    {
        OutOfWay o = make();
        o.setWindows({window("editor", {600, 600, 700, 470})});
        o.setWindows({maximized("editor")});
        QCOMPARE(o.state().placement, Placement::BottomRight);
        const Point bead = o.state().clock;
        o.openBead(0);
        QCOMPARE(o.state().presence, Presence::OpenBead);
        QVERIFY(screen.contains(o.state().footprint));
        QCOMPARE(o.state().footprint.right(), 1914.0);
        QVERIFY(!o.state().centeredLayout);
        QCOMPARE(o.state().clock, bead);
        QCOMPARE(o.state().clock.x, 1914.0 - 22);
    }

    // The maintainer, 2026-12-18: woken, the bead opens with the layout of
    // the zone it sits in (the placement on its edge whose clock spot is
    // nearest), not of the default placement, from the bead's own spot.
    void openedBeadTakesItsZonesLayout_data()
    {
        QTest::addColumn<double>("x");
        QTest::addColumn<double>("y");
        QTest::addColumn<int>("zoneIndex"); // a Placement
        QTest::addColumn<int>("clockAt"); // -1 the start of its footprint, 0 between, +1 the end
        QTest::addColumn<bool>("corner"); // in a real corner: quarter fans
        QTest::addRow("bottom-right corner") << 1919.0 << 1079.0 << int(Placement::BottomRight) << 1 << true;
        QTest::addRow("bottom, right of the middle") << 1500.0 << 1079.0 << int(Placement::BottomRight) << 1 << false;
        QTest::addRow("bottom-left corner") << 3.0 << 1079.0 << int(Placement::BottomLeft) << -1 << true;
        QTest::addRow("bottom, middle") << 1100.0 << 1079.0 << int(Placement::BottomCenter) << 0 << false;
        QTest::addRow("top, left") << 300.0 << 0.0 << int(Placement::TopLeft) << -1 << false;
        QTest::addRow("left, low") << 0.0 << 800.0 << int(Placement::LeftBottom) << 1 << false;
        QTest::addRow("left, bottom corner") << 0.0 << 1070.0 << int(Placement::LeftBottom) << 1 << true;
        QTest::addRow("right, high") << 1919.0 << 200.0 << int(Placement::RightTop) << -1 << false;
    }
    void openedBeadTakesItsZonesLayout()
    {
        QFETCH(double, x);
        QFETCH(double, y);
        QFETCH(int, zoneIndex);
        const auto zone = Placement(zoneIndex);
        QFETCH(int, clockAt);
        QFETCH(bool, corner);
        OutOfWay o = make();
        o.setParts({44, 44, 80, 60, 130});
        o.setWindows({maximized("editor")});
        o.moveBead({x, y});
        QCOMPARE(o.state().placement, zone);
        const Point bead = o.state().clock;
        o.openBead(0);
        QCOMPARE(o.state().presence, Presence::OpenBead);
        QCOMPARE(o.state().placement, zone);
        QCOMPARE(o.state().centeredLayout, clockAt == 0);
        QCOMPARE(o.state().corner, corner);
        QCOMPARE(o.state().clock, bead);
        const Rect f = o.state().footprint;
        QVERIFY(screen.contains(f));
        const bool side = isVertical(zone);
        QCOMPARE(side ? f.height : f.width, clockAt == 0 ? 44.0 + 140 : 44.0 + 130);
        const double start = side ? f.y : f.x, end = side ? f.bottom() : f.right(), c = side ? bead.y : bead.x;
        if (clockAt < 0) {
            QCOMPARE(c, start + 22);
        } else if (clockAt > 0) {
            QCOMPARE(c, end - 22);
        } else {
            QCOMPARE(c, start + 80 + 22);
        }
        // Afterwards it stays where it woke (rule 4.18): left alone it folds
        // back on the same spot.
        o.advance(6000);
        QCOMPARE(o.state().presence, Presence::Bead);
        QCOMPARE(o.state().clock, bead);
    }

    void openedBeadHeldOpenByAPie()
    {
        OutOfWay o = make();
        o.setWindows({maximized("editor")});
        o.openBead(0);
        o.setHeld(true);
        o.advance(60000);
        QCOMPARE(o.state().presence, Presence::OpenBead);
        o.setHeld(false);
        o.activity(60000);
        o.advance(60000 + 6000);
        QCOMPARE(o.state().presence, Presence::Bead);
    }

    // TP-04: while held, an opened bead has no fold deadline, so the
    // controller's timer stops instead of firing every millisecond.
    void noRebeadDeadlineWhileHeld()
    {
        OutOfWay o = make();
        o.setWindows({maximized("editor")});
        o.openBead(0);
        QVERIFY(o.rebeadDeadline().has_value());
        o.setHeld(true);
        QVERIFY(!o.rebeadDeadline().has_value());
        o.setHeld(false);
        o.activity(10000);
        QVERIFY(o.rebeadDeadline().has_value());
        QVERIFY(*o.rebeadDeadline() > 10000);
    }

    // TP-05: opened on a side edge shorter than The Timepiece, it is centred
    // on the screen (std::clamp with reversed bounds was undefined).
    void openedBeadLongerThanTheEdge()
    {
        OutOfWay o = make();
        o.setExtent({1200, 44}, 44);
        o.setWindows({maximized("editor")});
        QCOMPARE(o.state().presence, Presence::Bead);
        o.moveBead({0, 500});
        QCOMPARE(edgeOf(o.state().placement), Edge::Left);
        o.openBead(0);
        QCOMPARE(o.state().presence, Presence::OpenBead);
        const Rect f = o.state().footprint;
        QCOMPARE(f.y + f.height / 2, 540.0);
    }

    void returnsHomeFromTheBead()
    {
        OutOfWay o = make();
        o.setWindows({maximized("editor")});
        o.openBead(0);
        o.setWindows({window("editor", {0, 0, 900, 600})});
        QCOMPARE(o.state().presence, Presence::Placed);
        QCOMPARE(o.state().placement, Placement::BottomCenter);
        QVERIFY(!o.rebeadDeadline());
    }

    // Rule 4.19, plate p. 96.
    void sliverOverAMaximizedWindowPlayingMedia()
    {
        OutOfWay o = make();
        WindowInfo player = maximized("player");
        player.playingMedia = true;
        o.setWindows({player});
        QCOMPARE(o.state().presence, Presence::Sliver);
        QCOMPARE(o.state().footprint.height, 3.0);
        QCOMPARE(o.state().footprint.bottom(), 1080.0);
        QCOMPARE(o.state().footprint.width, 300.0);
        o.setSliverRevealed(true);
        QVERIFY(o.state().revealed);
        QCOMPARE(o.state().footprint.height, 44.0);
        o.setSliverRevealed(false);
        QCOMPARE(o.state().footprint.height, 3.0);
        // Paused: no media, so a bead.
        player.playingMedia = false;
        o.setWindows({player});
        QCOMPARE(o.state().presence, Presence::Bead);
    }

    void noSliverWhenTheMediaWindowIsBelowAnother()
    {
        OutOfWay o = make();
        WindowInfo player = maximized("player", 1);
        player.playingMedia = true;
        o.setWindows({player, maximized("editor", 2)});
        QCOMPARE(o.state().presence, Presence::Bead);
        WindowInfo small = window("player", {100, 100, 640, 360}, 3);
        small.playingMedia = true;
        o.setWindows({small});
        QCOMPARE(o.state().presence, Presence::Placed); // not maximized: nothing to fold for
    }

    // Rule 4.20, plate p. 97: fullscreen and borderless fullscreen.
    void behindFullscreen()
    {
        OutOfWay o = make();
        WindowInfo game = window("game", screen);
        game.fullscreen = true;
        o.setWindows({game});
        QCOMPARE(o.state().presence, Presence::Behind);
        QCOMPARE(o.state().reason, std::string("fullscreen"));
        QVERIFY(o.state().footprint.isEmpty());
        game.playingMedia = true; // a fullscreen video player too: behind, never a sliver
        o.setWindows({game});
        QCOMPARE(o.state().presence, Presence::Behind);
        o.setWindows({window("borderless", {0, 0, 1920, 1080})});
        QCOMPARE(o.state().presence, Presence::Behind);
        QCOMPARE(o.state().reason, std::string("borderless fullscreen"));
        // Switched to windowed mode: back in place.
        o.setWindows({window("borderless", {100, 100, 800, 600})});
        QCOMPARE(o.state().presence, Presence::Placed);
    }

    // TP-21 (maintainer decision): behind only while the fullscreen window
    // is on top of every other window on the screen.
    void behindOnlyWhileFullscreenIsOnTop()
    {
        OutOfWay o = make();
        WindowInfo video = window("video", screen, 1);
        video.fullscreen = true;
        o.setWindows({video});
        QCOMPARE(o.state().presence, Presence::Behind);
        // Alt-Tab to a browser: it is on top, so The Timepiece comes back,
        // out of the browser's way (the video still covers the screen).
        WindowInfo browser = window("browser", {200, 100, 900, 600}, 2);
        o.setWindows({video, browser});
        QVERIFY(o.state().presence != Presence::Behind);
        // Back to the video: behind again.
        browser.stacking = 1;
        video.stacking = 2;
        o.setWindows({video, browser});
        QCOMPARE(o.state().presence, Presence::Behind);
    }

    void fullscreenOnAnotherScreenDoesNotHide()
    {
        OutOfWay o = make();
        WindowInfo game = window("game", {1920, 0, 1920, 1080});
        game.fullscreen = true;
        o.setWindows({game});
        QCOMPARE(o.state().presence, Presence::Placed);
    }

    void heldStillWhileAPieIsOpen()
    {
        OutOfWay o = make();
        o.setHeld(true);
        o.setWindows({window("editor", {600, 600, 700, 470})});
        QCOMPARE(o.state().placement, Placement::BottomCenter);
        o.setHeld(false);
        QCOMPARE(o.state().placement, Placement::BottomRight);
    }

    void aNewDefaultPlacement()
    {
        OutOfWay o = make();
        o.setDefaultPlacement(Placement::TopLeft);
        QCOMPARE(o.state().placement, Placement::TopLeft);
        QVERIFY(!o.state().dodged);
        QVERIFY(!o.state().centeredLayout);
    }
};

QTEST_GUILESS_MAIN(OutOfWayTest)
#include "outofway_test.moc"
