// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "fingerpress.h"

#include <QLineF>
#include <QQuickWindow>

FingerPress::FingerPress(QQuickItem *parent)
    : QQuickItem(parent)
{
    setAcceptTouchEvents(true);
}

bool FingerPress::byFinger() const
{
    return m_byFinger;
}

bool FingerPress::taken() const
{
    return m_taken;
}

bool FingerPress::strayed() const
{
    return m_strayed;
}

void FingerPress::arm(int ms)
{
    if (!m_down || m_two || m_strayed) {
        return;
    }
    m_holdMs = ms;
    m_late = false;
    m_timer.start(ms, this);
}

void FingerPress::take()
{
    if (!m_down || !m_device || m_grabs) {
        return;
    }
    m_grabs = true;
    setTaken(true);
    QTouchEvent event(QEvent::TouchUpdate, m_device, {}, m_points);
    for (const QEventPoint &point : std::as_const(m_points)) {
        // A finger that only lands now has nobody to lose it: it is offered
        // here first (touchEvent).
        if (event.exclusiveGrabber(point)) {
            event.setExclusiveGrabber(point, this);
        }
    }
}

void FingerPress::forget()
{
    if (!m_down) {
        setByFinger(false);
    }
}

void FingerPress::itemChange(ItemChange change, const ItemChangeData &value)
{
    if (change == ItemSceneChange) {
        if (m_window) {
            m_window->removeEventFilter(this);
        }
        m_window = value.window;
        if (m_window) {
            m_window->installEventFilter(this);
        }
    }
    QQuickItem::itemChange(change, value);
}

bool FingerPress::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window) {
        switch (event->type()) {
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::TouchCancel:
            watch(static_cast<QTouchEvent *>(event));
            break;
        case QEvent::MouseButtonPress:
        case QEvent::TabletPress:
            if (!m_down) {
                setByFinger(false);
            }
            break;
        default:
            break;
        }
    }
    return QQuickItem::eventFilter(watched, event);
}

void FingerPress::watch(const QTouchEvent *event)
{
    // A touchpad's fingers are not on the screen.
    if (!event->pointingDevice() || event->pointingDevice()->type() != QInputDevice::DeviceType::TouchScreen) {
        return;
    }
    if (event->type() == QEvent::TouchCancel) {
        if (m_down) {
            disarm();
            m_down = false;
            Q_EMIT lost();
            setTaken(false);
        }
        return;
    }
    m_device = event->pointingDevice();
    m_points.clear();
    for (const QEventPoint &point : event->points()) {
        if (point.state() != QEventPoint::Released) {
            m_points << point;
        }
    }
    if (event->type() == QEvent::TouchBegin) {
        begin(event);
    } else if (m_down && event->type() == QEvent::TouchEnd) {
        end(event);
    } else if (m_down) {
        update(event);
    }
}

void FingerPress::begin(const QTouchEvent *event)
{
    if (m_down) { // the last touch had no end
        disarm();
        Q_EMIT lost();
    }
    const QEventPoint &first = event->points().first();
    m_down = true;
    m_two = false;
    m_grabs = false;
    m_id = first.id();
    m_start = mapFromScene(first.scenePosition());
    m_startTime = event->timestamp();
    m_clock.start();
    setTaken(false);
    setStrayed(false);
    setByFinger(true);
    Q_EMIT began();
    if (m_points.size() > 1) {
        twoFingers();
    }
}

void FingerPress::update(const QTouchEvent *event)
{
    if (m_points.size() > 1) {
        twoFingers();
        return;
    }
    if (m_two) {
        m_span = 0; // one of them is left, or another comes for the one that went
        return;
    }
    for (const QEventPoint &point : event->points()) {
        if (point.id() != m_id) {
            continue;
        }
        const QPointF p = mapFromScene(point.scenePosition());
        noteStray(p, event);
        if (m_taken && m_strayed) {
            Q_EMIT moved(p.x(), p.y());
        }
    }
}

void FingerPress::end(const QTouchEvent *event)
{
    if (!m_two) {
        QPointF p = m_start;
        for (const QEventPoint &point : event->points()) {
            if (point.id() == m_id) {
                p = mapFromScene(point.scenePosition());
            }
        }
        m_points = event->points(); // take() needs the finger, though it is lifted
        noteStray(p, event);
        holdIfDue(event);
        if (m_taken) {
            // No longer down for whoever asks while the lift is handled.
            setTaken(false);
            Q_EMIT lifted(p.x(), p.y());
        }
    }
    disarm();
    setTaken(false);
    m_down = false;
}

void FingerPress::twoFingers()
{
    const QPointF a = mapFromScene(m_points.at(0).scenePosition());
    const QPointF b = mapFromScene(m_points.at(1).scenePosition());
    const qreal span = QLineF(a, b).length();
    if (!m_two) {
        m_two = true;
        disarm();
        Q_EMIT secondFinger(a, b);
    } else if (m_taken && m_span > 0 && span > 0 && span != m_span) {
        Q_EMIT pinched(span / m_span - 1);
    }
    m_span = span;
}

void FingerPress::noteStray(QPointF p, const QTouchEvent *event)
{
    if (!m_strayed && QLineF(m_start, p).length() > m_distance) {
        holdIfDue(event); // it was still until now
        disarm();
        setStrayed(true);
    }
}

void FingerPress::disarm()
{
    m_timer.stop();
    m_holdMs = -1;
}

void FingerPress::hold()
{
    disarm();
    Q_EMIT held();
}

void FingerPress::holdIfDue(const QTouchEvent *event)
{
    // On a busy computer the lift, or the slide after the hold, can come
    // before the timer does: the events' own times say that it was a hold.
    if (m_holdMs >= 0 && heldFor(event) >= m_holdMs) {
        hold();
    }
}

qint64 FingerPress::heldFor(const QTouchEvent *until) const
{
    // The compositor's milliseconds; a source that sets none falls back to
    // the time between handling the two.
    if (m_startTime != 0 && until->timestamp() >= m_startTime) {
        return qint64(until->timestamp() - m_startTime);
    }
    return m_clock.elapsed();
}

void FingerPress::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != m_timer.timerId()) {
        QQuickItem::timerEvent(event);
        return;
    }
    if (!m_late) {
        // A quick tap's lift may be waiting behind this timer: what has
        // already come is handled first, and the finger must still be down
        // after it (as tick-tock-input's PieInputArea does).
        m_late = true;
        m_timer.start(0, this);
        return;
    }
    hold();
}

void FingerPress::touchEvent(QTouchEvent *event)
{
    event->setAccepted(m_grabs);
}

void FingerPress::setByFinger(bool on)
{
    if (m_byFinger != on) {
        m_byFinger = on;
        Q_EMIT byFingerChanged();
    }
}

void FingerPress::setTaken(bool on)
{
    if (m_taken != on) {
        m_taken = on;
        Q_EMIT takenChanged();
    }
}

void FingerPress::setStrayed(bool on)
{
    if (m_strayed != on) {
        m_strayed = on;
        Q_EMIT strayedChanged();
    }
}
