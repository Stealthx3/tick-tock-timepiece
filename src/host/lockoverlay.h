// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The person's picture and the halves of the band over the lock screen, from
// the lock screen's call until the arrival's first frame is on the desktop
// (docs/status/2026-12-20-unlock-arrival.md, "Over the lock screen"). KWin
// draws black between the greeter's window and the desktop, and the greeter's
// window goes some 10 ms after its call: so these are drawn at once, on the
// processor, as the arrival draws them at its start (ArrivalPicture.qml,
// ArrivalHalf.qml), each on a small layer surface of its own that takes no
// input of any kind. The host allows each over the lock screen
// (kde_lockscreen_overlay_v1) before its first frame.

#pragma once

#include <QColor>
#include <QFont>
#include <QImage>
#include <QObject>
#include <QRasterWindow>
#include <QRectF>
#include <QList>

#include <functional>
#include <memory>
#include <vector>

class QScreen;
struct wl_surface;

/// What the arrival's first frame shows, as ArrivalPicture.qml and
/// ArrivalHalf.qml draw it.
struct OverlayLook {
    QPointF middle; ///< The picture's, on its screen.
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
    /// `allow` is called with each part's surface after its shell surface is
    /// made and before its first frame.
    explicit LockOverlay(std::function<void(wl_surface *)> allow, QObject *parent = nullptr);
    ~LockOverlay() override;

    /// Maps the parts; `ready` gives the look's glyphs, called while the
    /// compositor answers the new surfaces (before their first frame).
    void show(QScreen *screen, const OverlayLook &look, const std::function<void(OverlayLook &)> &ready = {});
    void hide();
    bool isVisible() const;
    /// Whether this build can hand its surfaces to the compositor's protocol
    /// (Qt's private Gui headers).
    static bool possible();
    /// Whether every part has drawn its first frame.
    bool drawn() const;
    /// For tests: "<output>|<input region>" while shown ("none" when no part
    /// takes input anywhere), else "".
    QString state() const;

    /// The parts' drawing, for tests: each at its place on a screen-sized picture.
    static void paintPicture(QPainter &p, const OverlayLook &look, qreal devicePixel);
    static void paintHalf(QPainter &p, const OverlayLook &look, bool low, qreal devicePixel);

Q_SIGNALS:
    /// Every part has drawn its first frame.
    void allDrawn();

private:
    class Part;
    std::function<void(wl_surface *)> m_allow;
    std::vector<std::unique_ptr<Part>> m_parts;
    OverlayLook m_look;
};
