// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The renderer's view of the core: a QML-facing wrapper around OutOfWay and
// the placement geometry. The host feeds it the windows on The Timepiece's
// screen (setWindows); Timepiece.qml reads where and how to draw, and tells it
// what it measured (its length and thickness) and what people did (open the
// bead, push into the edge, open a pie).

#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <memory>
#include <qqmlregistration.h>

#include <outofway.h>
#include <tray.h>

class TimepieceController : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// The surface The Timepiece draws in, in the same coordinates as the windows.
    Q_PROPERTY(QRectF screen READ screen WRITE setScreen NOTIFY changed)
    /// What Timepiece.qml measured: length along the edge, thickness across it
    /// (the clock's bulge included), the clock's share of the length, and the
    /// pills' thickness.
    Q_PROPERTY(qreal extentLength READ extentLength WRITE setExtentLength NOTIFY changed)
    Q_PROPERTY(qreal extentThickness READ extentThickness WRITE setExtentThickness NOTIFY changed)
    Q_PROPERTY(qreal clockLength READ clockLength WRITE setClockLength NOTIFY changed)
    /// In the centered layout, from the start of the length to the clock's center.
    Q_PROPERTY(qreal clockOffset READ clockOffset WRITE setClockOffset NOTIFY changed)
    Q_PROPERTY(qreal pillThickness READ pillThickness WRITE setPillThickness NOTIFY changed)
    /// One of the ten placement names: "bottom-center" (the default), "bottom-left", ...
    Q_PROPERTY(QString defaultPlacement READ defaultPlacement WRITE setDefaultPlacement NOTIFY changed)
    /// A pie opened from The Timepiece is open: it holds still.
    Q_PROPERTY(bool held READ isHeld WRITE setHeld NOTIFY changed)
    /// GUESS 6000 ms (shell settings list): how long an opened bead waits.
    Q_PROPERTY(int rebeadDelay READ rebeadDelay WRITE setRebeadDelay NOTIFY changed)

    // The result.
    Q_PROPERTY(QString presence READ presence NOTIFY changed) ///< placed, bead, open-bead, sliver, behind
    Q_PROPERTY(QString placement READ placement NOTIFY changed)
    Q_PROPERTY(QString edge READ edge NOTIFY changed) ///< top, right, bottom, left
    Q_PROPERTY(bool vertical READ isVertical NOTIFY changed)
    /// The layout has its own signal: Timepiece.qml measures its length from
    /// it and writes the length back, which must not re-notify the layout.
    Q_PROPERTY(bool centeredLayout READ centeredLayout NOTIFY layoutChanged)
    /// +1: items before the clock come first in reading order; -1: mirrored (rule 4.8).
    Q_PROPERTY(int orderDirection READ orderDirection NOTIFY layoutChanged)
    Q_PROPERTY(bool dodged READ dodged NOTIFY changed)
    Q_PROPERTY(bool revealed READ revealed NOTIFY changed)
    Q_PROPERTY(QRectF footprint READ footprint NOTIFY changed)
    Q_PROPERTY(QPointF clock READ clock NOTIFY changed)
    Q_PROPERTY(QString reason READ reason NOTIFY changed)
    /// Where The Timepiece takes pointer input now (the host's input region).
    Q_PROPERTY(QRectF inputRegion READ inputRegion NOTIFY changed)
    /// The windows last reported, for logs and tests.
    Q_PROPERTY(int windowCount READ windowCount NOTIFY changed)

public:
    explicit TimepieceController(QObject *parent = nullptr);

    /// Each entry a map: id, x, y, width, height, minimized, maximized,
    /// fullscreen, playingMedia, stacking.
    Q_INVOKABLE void setWindows(const QVariantList &windows);
    /// A click on the bead (rule 4.18).
    /// The clock's diameter the screen asks for (core, clockForScreen).
    Q_INVOKABLE qreal clockForScreen(qreal width, qreal height) const { return ticktock::timepiece::clockForScreen(width, height); }
    Q_INVOKABLE void openBead();
    /// The bead dragged and let go with its center at (x, y) (rule 4.18): it
    /// settles onto the nearest edge there.
    Q_INVOKABLE void moveBead(qreal x, qreal y);
    /// Where The Timepiece dragged with its clock at (x, y) would land (rule
    /// 4.15): the nearest placement's name.
    Q_INVOKABLE QString placementNear(qreal x, qreal y) const;
    /// Anything done on The Timepiece: an opened bead waits again.
    Q_INVOKABLE void noteActivity();
    /// A push into the edge brings the sliver back; false when the pointer goes.
    Q_INVOKABLE void setSliverRevealed(bool revealed);
    /// How a fan opened at `along` (x on a horizontal edge, y on a side edge)
    /// faces: { x, y (the apex), corner (bool), spanStart }.
    /// `radius`: the fan's at the current zoom; when it is given and the
    /// usual fan would be cut off by the screen, the fan shifts along the
    /// edge or flips to the side with room (fittingFan in placement.h).
    /// `quarterHolds`: whether a quarter fan gives its slices room, as the
    /// pie engine's fanFormFor answers (LW-11); `fromClock`: the fan opens
    /// from the clock, not a band (fanFacing in placement.h).
    Q_INVOKABLE QVariantMap fanAt(qreal along, qreal radius = 0, bool quarterHolds = true, bool fromClock = true) const;
    /// The footprint The Timepiece would take at a placement (for tests).
    Q_INVOKABLE QRectF footprintAt(const QString &placement) const;
    /// The ten placement names.
    Q_INVOKABLE QStringList placements() const;
    /// Whether a tray app shows in a band (rules 4.12, 4.15): its status
    /// ("Passive", "Active", "NeedsAttention"), its visibility setting
    /// ("always", "attention", "never") and whether it is in Always show.
    Q_INVOKABLE bool trayItemShows(const QString &status, const QString &visibility, bool alwaysShown) const;
    /// The visibility a tray item with no Tick-Tock setting takes (tray.h,
    /// trayDefaultFor; the maintainer, 2026-12-12 and 2026-12-13), by its
    /// StatusNotifierItem Id and Category: { visibility: "always" |
    /// "attention" | "active", source: "plasma-shown" | "plasma-hidden" |
    /// "app-shown" | "plasma-rule" | "default" }. `plasma` is what the host
    /// read from Plasma's system tray ({ showAll, shown: [Ids], hidden: [Ids] }),
    /// or empty when Plasma has none.
    Q_INVOKABLE QVariantMap trayDefault(const QVariantMap &plasma, const QString &id, const QString &category) const;
    /// Maintainer decision 40, "On a schedule": the visibility in effect at
    /// `when` for an app set to `visibility` with `schedule` in its stored
    /// form (tray.h, parseTraySchedule). No schedule, or one that does not
    /// parse: `visibility` itself.
    Q_INVOKABLE QString effectiveTrayVisibility(const QString &visibility, const QString &schedule, const QDateTime &when) const;
    /// A schedule in its stored form as a list of { days: [1..7] (ISO
    /// weekdays), from: "HH:MM", to: "HH:MM" }, for the settings window;
    /// empty when it does not parse.
    Q_INVOKABLE QVariantList trayScheduleRanges(const QString &schedule) const;
    /// The other way: ranges to the stored form. Ranges with no days, or a
    /// time that is not "HH:MM", are left out.
    Q_INVOKABLE QString trayScheduleText(const QVariantList &ranges) const;
    /// Whether a schedule's text parses.
    Q_INVOKABLE bool trayScheduleValid(const QString &schedule) const;
    /// The five face names (rule 4.3) and their labels.
    Q_INVOKABLE QStringList faces() const;
    Q_INVOKABLE QString faceLabel(const QString &face) const;

    QRectF screen() const;
    void setScreen(const QRectF &screen);
    qreal extentLength() const;
    void setExtentLength(qreal v);
    qreal extentThickness() const;
    void setExtentThickness(qreal v);
    qreal clockLength() const;
    void setClockLength(qreal v);
    qreal clockOffset() const;
    void setClockOffset(qreal v);
    qreal pillThickness() const;
    void setPillThickness(qreal v);
    QString defaultPlacement() const;
    void setDefaultPlacement(const QString &name);
    bool isHeld() const;
    void setHeld(bool held);
    int rebeadDelay() const;
    void setRebeadDelay(int ms);

    QString presence() const;
    QString placement() const;
    QString edge() const;
    bool isVertical() const;
    bool centeredLayout() const;
    int orderDirection() const;
    bool dodged() const;
    bool revealed() const;
    QRectF footprint() const;
    QPointF clock() const;
    QString reason() const;
    QRectF inputRegion() const;
    int windowCount() const;

    const ticktock::timepiece::OutOfWay &core() const
    {
        return *m_core;
    }

Q_SIGNALS:
    void changed();
    void layoutChanged();

private:
    void rebuild(); ///< A new core with the current config (delay, default).
    void pushExtent();
    void scheduleRebead();
    void coreChanged();
    bool m_lastCentered = true;
    int m_lastDirection = 1;
    double now() const;

    std::unique_ptr<ticktock::timepiece::OutOfWay> m_core;
    ticktock::timepiece::OutOfWay::Config m_config;
    QRectF m_screen{0, 0, 1920, 1080};
    qreal m_length = 320;
    qreal m_thickness = 44;
    qreal m_clockLength = 44;
    qreal m_clockOffset = -1;
    qreal m_pillThickness = 32;
    std::vector<ticktock::timepiece::WindowInfo> m_windows;
    QElapsedTimer m_clock;
    QTimer m_rebeadTimer;
};
