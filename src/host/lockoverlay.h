// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The person's picture and the halves of the band over the lock screen, from
// the lock screen's call until the arrival's first frame is on the desktop
// (docs/status/2026-12-20-unlock-arrival.md, "Over the lock screen"). KWin
// draws black between the greeter's window and the desktop, and the greeter's
// window goes 5 to 20 ms after its call: too soon for a new surface, which
// waits for the compositor's answer before its first frame (10 ms and more on
// a busy machine). So as the lock begins, three surfaces on each screen are
// made and allowed over the lock screen (kde_lockscreen_overlay_v1), where the
// picture and the halves can be (UnlockCall::areas), with nothing in them: a
// surface with no picture is not shown and takes nothing. A call that the
// rules take fills those of its screen at once, on the processor, as the
// arrival draws its start (ArrivalPicture.qml, ArrivalHalf.qml). None of them
// ever takes input: no keyboard, and an input region of one pixel off the
// surface. hide() takes them all away.

#pragma once

#include <QColor>
#include <QFont>
#include <QImage>
#include <QList>
#include <QObject>
#include <QRectF>

#include <functional>
#include <memory>
#include <vector>

#include "unlockarrival.h"

class QPainter;
class QScreen;
struct wl_surface;

/// What the arrival's first frame shows, as ArrivalPicture.qml and
/// ArrivalHalf.qml draw it, in logical pixels on its screen.
struct OverlayLook {
    QPointF middle; ///< The picture's.
    double diameter = 0;
    QImage picture; ///< Round (readUnlockPicture); null: the login screen's person.
    QRectF left, right;
    /// The glyphs on the halves in their colour (ThemeIcon's pictures), and
    /// the battery's charge; none where the arrival has none.
    QList<QImage> leftGlyphs;
    QImage batteryGlyph;
    QString battery;
    QColor accent, raised, text, window, windowText;
    QFont font;
};

class LockOverlay : public QObject
{
    Q_OBJECT

public:
    /// `allow` is called with each surface after its shell surface is made
    /// and before it has a picture.
    explicit LockOverlay(std::function<void(wl_surface *)> allow, QObject *parent = nullptr);
    ~LockOverlay() override;

    /// Whether this build can hand its surfaces to the compositor's protocol
    /// (Qt's private Gui headers).
    static bool possible();

    /// Makes the empty surfaces on `screen`, where a call can draw.
    void prepare(QScreen *screen, const LockScreenAreas &areas);
    /// Whether there are any, drawn or not.
    bool prepared() const;
    /// Draws `look` on the surfaces of the screen named so; false where there
    /// are none. `ready` adds the look's glyphs first.
    bool show(const QString &screen, const OverlayLook &look, const std::function<void(OverlayLook &)> &ready = {});
    /// Takes every surface away, drawn or not.
    void hide();
    /// Whether a call's picture is on them.
    bool isVisible() const;
    /// Whether every surface of the call has drawn its frame.
    bool drawn() const;
    /// For tests: "<output>|<input region>" while a call's picture is on them
    /// ("none" when no surface takes input anywhere), else "".
    QString state() const;

    /// What is drawn, at its place on the screen.
    static void paintPicture(QPainter &p, const OverlayLook &look);
    static void paintHalf(QPainter &p, const OverlayLook &look, bool low, qreal devicePixel);

Q_SIGNALS:
    /// Every surface of the call has drawn its frame.
    void allDrawn();

private:
    class Part;
    void check();
    std::function<void(wl_surface *)> m_allow;
    std::vector<std::unique_ptr<Part>> m_parts;
    OverlayLook m_look;
    bool m_told = false; ///< allDrawn() is sent.
};
