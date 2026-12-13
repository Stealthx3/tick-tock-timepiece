// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "timepiececontroller.h"

#include <QDateTime>

using namespace ticktock::timepiece;

namespace
{
QString q(std::string_view s)
{
    return QString::fromUtf8(s.data(), qsizetype(s.size()));
}
QRectF toQt(const Rect &r)
{
    return {r.x, r.y, r.width, r.height};
}
Rect fromQt(const QRectF &r)
{
    return {r.x(), r.y(), r.width(), r.height()};
}
} // namespace

TimepieceController::TimepieceController(QObject *parent)
    : QObject(parent)
{
    m_clock.start();
    m_rebeadTimer.setSingleShot(true);
    connect(&m_rebeadTimer, &QTimer::timeout, this, [this] {
        m_core->advance(now());
        scheduleRebead();
    });
    rebuild();
}

double TimepieceController::now() const
{
    return double(m_clock.elapsed());
}

void TimepieceController::rebuild()
{
    m_core = std::make_unique<OutOfWay>(m_config);
    m_core->setScreen(fromQt(m_screen));
    m_core->setExtent({m_length, m_thickness, m_clockOffset}, m_clockLength);
    m_core->setWindows(m_windows);
    m_core->changed = [this] {
        coreChanged();
    };
    coreChanged();
}

void TimepieceController::coreChanged()
{
    const bool centered = centeredLayout();
    const int direction = orderDirection();
    if (centered != m_lastCentered || direction != m_lastDirection) {
        m_lastCentered = centered;
        m_lastDirection = direction;
        Q_EMIT layoutChanged();
    }
    Q_EMIT changed();
}

void TimepieceController::pushExtent()
{
    m_core->setExtent({m_length, m_thickness, m_clockOffset}, m_clockLength); // notifies through coreChanged() if the state moved
}

void TimepieceController::scheduleRebead()
{
    if (const auto at = m_core->rebeadDeadline()) {
        m_rebeadTimer.start(int(std::max(0.0, *at - now())) + 1);
    } else {
        m_rebeadTimer.stop();
    }
}

void TimepieceController::setWindows(const QVariantList &windows)
{
    m_windows.clear();
    for (const QVariant &v : windows) {
        const QVariantMap m = v.toMap();
        WindowInfo w;
        w.id = m.value(QStringLiteral("id")).toString().toStdString();
        w.geometry = {m.value(QStringLiteral("x")).toDouble(),
                      m.value(QStringLiteral("y")).toDouble(),
                      m.value(QStringLiteral("width")).toDouble(),
                      m.value(QStringLiteral("height")).toDouble()};
        w.minimized = m.value(QStringLiteral("minimized")).toBool();
        w.maximized = m.value(QStringLiteral("maximized")).toBool();
        w.fullscreen = m.value(QStringLiteral("fullscreen")).toBool();
        w.playingMedia = m.value(QStringLiteral("playingMedia")).toBool();
        w.stacking = m.value(QStringLiteral("stacking")).toInt();
        m_windows.push_back(std::move(w));
    }
    m_core->setWindows(m_windows);
    scheduleRebead();
    Q_EMIT changed(); // windowCount
}

void TimepieceController::openBead()
{
    m_core->openBead(now());
    scheduleRebead();
}

void TimepieceController::moveBead(qreal x, qreal y)
{
    m_core->moveBead({x, y});
}

QString TimepieceController::placementNear(qreal x, qreal y) const
{
    return q(nameOf(ticktock::timepiece::nearestPlacement({x, y}, {m_length, m_thickness, m_clockOffset}, m_clockLength, fromQt(m_screen), m_config.margin)));
}

void TimepieceController::noteActivity()
{
    m_core->activity(now());
    scheduleRebead();
}

void TimepieceController::setSliverRevealed(bool revealed)
{
    m_core->setSliverRevealed(revealed);
}

QVariantMap TimepieceController::fanAt(qreal along, qreal radius, bool quarterHolds, bool fromClock) const
{
    const OutOfWayState &s = m_core->state();
    const Edge e = edgeOf(s.placement);
    // In an opened bead the layout is the centered one, so its fans are half
    // circles; otherwise the placement decides, and whether a quarter holds
    // the fan's slices when it opens from a band (LW-11).
    const FanFacing usual = s.presence == Presence::OpenBead ? fanFacing(e) : fanFacing(s.placement, quarterHolds, fromClock);
    const Point at = fanApex(e, s.footprint, m_pillThickness, along);
    const FanPlacement fit = radius > 0 ? fittingFan(usual, e, at, radius, fromQt(m_screen)) : FanPlacement{usual, at};
    const FanFacing &f = fit.facing;
    const Point &apex = fit.apex;
    return {{QStringLiteral("x"), apex.x},
            {QStringLiteral("y"), apex.y},
            {QStringLiteral("corner"), f.corner},
            {QStringLiteral("spanStart"), f.spanStart}};
}

QRectF TimepieceController::footprintAt(const QString &placement) const
{
    const auto p = placementNamed(placement.toStdString());
    return p ? toQt(ticktock::timepiece::footprint(*p, {m_length, m_thickness, m_clockOffset}, fromQt(m_screen), m_config.margin)) : QRectF();
}

QStringList TimepieceController::placements() const
{
    QStringList out;
    for (Placement p : allPlacements) {
        out << q(nameOf(p));
    }
    return out;
}

bool TimepieceController::trayItemShows(const QString &status, const QString &visibility, bool alwaysShown) const
{
    const auto st = trayStatusNamed(status.toStdString()).value_or(TrayStatus::Passive);
    const auto vis = trayVisibilityNamed(visibility.toStdString()).value_or(defaultTrayVisibility);
    return ticktock::timepiece::trayItemShows(st, vis, alwaysShown);
}

QVariantMap TimepieceController::trayDefault(const QVariantMap &plasma, const QString &id, const QString &category) const
{
    PlasmaTraySettings settings;
    if (!plasma.isEmpty()) {
        settings.showAll = plasma.value(QStringLiteral("showAll")).toBool();
        for (const QString &i : plasma.value(QStringLiteral("shown")).toStringList()) {
            settings.shown.push_back(i.toStdString());
        }
        for (const QString &i : plasma.value(QStringLiteral("hidden")).toStringList()) {
            settings.hidden.push_back(i.toStdString());
        }
    }
    const TrayDefault d = trayDefaultFor(plasma.isEmpty() ? nullptr : &settings, id.toStdString(), category.toStdString());
    return {{QStringLiteral("visibility"), q(nameOf(d.visibility))}, {QStringLiteral("source"), q(nameOf(d.source))}};
}

QString TimepieceController::effectiveTrayVisibility(const QString &visibility, const QString &schedule, const QDateTime &when) const
{
    const auto vis = trayVisibilityNamed(visibility.toStdString()).value_or(defaultTrayVisibility);
    const auto ranges = parseTraySchedule(schedule.toStdString());
    if (!ranges) {
        return q(nameOf(vis));
    }
    const QTime t = when.time();
    return q(nameOf(ticktock::timepiece::effectiveTrayVisibility(vis, *ranges, when.date().dayOfWeek(), t.hour() * 60 + t.minute())));
}

QVariantList TimepieceController::trayScheduleRanges(const QString &schedule) const
{
    QVariantList out;
    const auto ranges = parseTraySchedule(schedule.toStdString());
    if (!ranges) {
        return out;
    }
    const auto time = [](int m) {
        return QTime(m / 60, m % 60).toString(QStringLiteral("HH:mm"));
    };
    for (const TrayScheduleRange &r : *ranges) {
        QVariantList days;
        for (int d = 0; d < 7; ++d) {
            if (r.days & (1u << d)) {
                days << d + 1;
            }
        }
        out << QVariantMap{{QStringLiteral("days"), days}, {QStringLiteral("from"), time(r.from)}, {QStringLiteral("to"), time(r.to)}};
    }
    return out;
}

QString TimepieceController::trayScheduleText(const QVariantList &ranges) const
{
    TraySchedule schedule;
    const auto minute = [](const QString &s) -> int {
        const QTime t = QTime::fromString(s.trimmed(), QStringLiteral("HH:mm"));
        return t.isValid() ? t.hour() * 60 + t.minute() : -1;
    };
    for (const QVariant &v : ranges) {
        const QVariantMap m = v.toMap();
        TrayScheduleRange r;
        for (const QVariant &d : m.value(QStringLiteral("days")).toList()) {
            const int day = d.toInt();
            if (day >= 1 && day <= 7) {
                r.days |= 1u << (day - 1);
            }
        }
        r.from = minute(m.value(QStringLiteral("from")).toString());
        r.to = minute(m.value(QStringLiteral("to")).toString());
        if (r.days != 0 && r.from >= 0 && r.to >= 0) {
            schedule.push_back(r);
        }
    }
    return q(formatTraySchedule(schedule));
}

bool TimepieceController::trayScheduleValid(const QString &schedule) const
{
    return parseTraySchedule(schedule.toStdString()).has_value();
}

QStringList TimepieceController::faces() const
{
    QStringList out;
    for (ClockFace f : allFaces) {
        out << q(nameOf(f));
    }
    return out;
}

QString TimepieceController::faceLabel(const QString &face) const
{
    const auto f = faceNamed(face.toStdString());
    return f ? q(labelOf(*f)) : QString();
}

QRectF TimepieceController::screen() const
{
    return m_screen;
}
void TimepieceController::setScreen(const QRectF &screen)
{
    if (screen != m_screen) {
        m_screen = screen;
        m_core->setScreen(fromQt(screen));
        Q_EMIT changed();
    }
}
qreal TimepieceController::extentLength() const
{
    return m_length;
}
void TimepieceController::setExtentLength(qreal v)
{
    if (v != m_length) {
        m_length = v;
        pushExtent();
    }
}
qreal TimepieceController::extentThickness() const
{
    return m_thickness;
}
void TimepieceController::setExtentThickness(qreal v)
{
    if (v != m_thickness) {
        m_thickness = v;
        pushExtent();
    }
}
qreal TimepieceController::clockLength() const
{
    return m_clockLength;
}
void TimepieceController::setClockLength(qreal v)
{
    if (v != m_clockLength) {
        m_clockLength = v;
        pushExtent();
    }
}
qreal TimepieceController::clockOffset() const
{
    return m_clockOffset;
}
void TimepieceController::setClockOffset(qreal v)
{
    if (v != m_clockOffset) {
        m_clockOffset = v;
        pushExtent();
    }
}
qreal TimepieceController::pillThickness() const
{
    return m_pillThickness;
}
void TimepieceController::setPillThickness(qreal v)
{
    if (v != m_pillThickness) {
        m_pillThickness = v;
        Q_EMIT changed();
    }
}
QString TimepieceController::defaultPlacement() const
{
    return q(nameOf(m_config.defaultPlacement));
}
void TimepieceController::setDefaultPlacement(const QString &name)
{
    const auto p = placementNamed(name.toStdString());
    if (p && *p != m_config.defaultPlacement) {
        m_config.defaultPlacement = *p;
        m_core->setDefaultPlacement(*p);
        Q_EMIT changed();
    }
}
bool TimepieceController::isHeld() const
{
    return m_core->isHeld();
}
void TimepieceController::setHeld(bool held)
{
    if (held != m_core->isHeld()) {
        m_core->setHeld(held);
        if (!held) {
            // Leaving a pie counts as an action on The Timepiece.
            m_core->activity(now());
        }
        scheduleRebead(); // held: no deadline, so the timer stops (TP-04)
        Q_EMIT changed();
    }
}
int TimepieceController::rebeadDelay() const
{
    return int(m_config.rebeadDelayMs);
}
void TimepieceController::setRebeadDelay(int ms)
{
    if (ms != int(m_config.rebeadDelayMs)) {
        m_config.rebeadDelayMs = ms;
        m_config.defaultPlacement = m_core->config().defaultPlacement;
        rebuild();
    }
}

QString TimepieceController::presence() const
{
    return q(nameOf(m_core->state().presence));
}
QString TimepieceController::placement() const
{
    return q(nameOf(m_core->state().placement));
}
QString TimepieceController::edge() const
{
    switch (edgeOf(m_core->state().placement)) {
    case Edge::Top:
        return QStringLiteral("top");
    case Edge::Right:
        return QStringLiteral("right");
    case Edge::Bottom:
        return QStringLiteral("bottom");
    case Edge::Left:
        return QStringLiteral("left");
    }
    return {};
}
bool TimepieceController::isVertical() const
{
    return ticktock::timepiece::isVertical(m_core->state().placement);
}
bool TimepieceController::centeredLayout() const
{
    return m_core->state().centeredLayout;
}
int TimepieceController::orderDirection() const
{
    return ticktock::timepiece::orderDirection(m_core->state().placement);
}
bool TimepieceController::dodged() const
{
    return m_core->state().dodged;
}
bool TimepieceController::revealed() const
{
    return m_core->state().revealed;
}
QRectF TimepieceController::footprint() const
{
    return toQt(m_core->state().footprint);
}
QPointF TimepieceController::clock() const
{
    const Point c = m_core->state().clock;
    return {c.x, c.y};
}
QString TimepieceController::reason() const
{
    return QString::fromStdString(m_core->state().reason);
}
QRectF TimepieceController::inputRegion() const
{
    const OutOfWayState &s = m_core->state();
    if (s.presence == Presence::Behind) {
        return {};
    }
    QRectF r = toQt(s.footprint);
    if (s.presence == Presence::Sliver && s.revealed) {
        // Brought back by a push into the edge: keep the strip up to the edge,
        // where the pointer still is, so it stays until the pointer goes.
        switch (edgeOf(s.placement)) {
        case Edge::Bottom:
            r.setBottom(m_screen.bottom());
            break;
        case Edge::Top:
            r.setTop(m_screen.top());
            break;
        case Edge::Left:
            r.setLeft(m_screen.left());
            break;
        case Edge::Right:
            r.setRight(m_screen.right());
            break;
        }
    }
    return r;
}
int TimepieceController::windowCount() const
{
    return int(m_windows.size());
}

#include "moc_timepiececontroller.cpp"
