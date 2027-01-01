// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// One finger's press on The Timepiece, for what a MouseArea cannot tell: that
// it is a finger at all, how long it has been down by the touch events' own
// times, and that a second finger has landed (the gesture vocabulary's rules
// 3 to 5; `tick-tock-shell/docs/design/gesture-vocabulary.md`).
//
// It watches the window's touch events before Qt Quick gives them to the item
// under the finger, and changes nothing for that item until take(): then the
// press of the item (a MouseArea, the pies' input layer) is cancelled, as
// another item taking the finger cancels it, and the rest of the finger's way
// comes here: moved() and lifted().
//
// It fills the surface, over everything. A finger it has not taken passes it.

#pragma once

#include <QBasicTimer>
#include <QElapsedTimer>
#include <QPointer>
#include <QPointingDevice>
#include <QQuickItem>
#include <QTouchEvent>
#include <qqmlregistration.h>

class FingerPress : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    /// The press being handled is a finger's: from its touch until another
    /// device's press, so the release handled last still reads it.
    Q_PROPERTY(bool byFinger READ byFinger NOTIFY byFingerChanged)
    /// Its rest comes here (take()), until it is lifted.
    Q_PROPERTY(bool taken READ taken NOTIFY takenChanged)
    /// It has left `distance` since its press: a stroke, no tap and no hold.
    Q_PROPERTY(bool strayed READ strayed NOTIFY strayedChanged)
    /// How far a tap or a hold may move, in pixels.
    Q_PROPERTY(qreal distance MEMBER m_distance NOTIFY distanceChanged)

public:
    explicit FingerPress(QQuickItem *parent = nullptr);

    bool byFinger() const;
    bool taken() const;
    bool strayed() const;

    /// held() comes once this press has lasted `ms` without straying. Called
    /// while the press is handled; a second finger, a stray or the lift ends it.
    Q_INVOKABLE void arm(int ms);
    /// The item under the finger loses the press; the rest comes here.
    Q_INVOKABLE void take();
    /// What comes next is no press at all (a shortcut, a screen reader, a call
    /// over D-Bus): byFinger no longer stands for the last one. Nothing while
    /// a finger is down.
    Q_INVOKABLE void forget();

Q_SIGNALS:
    /// A finger lands, before the item under it is told.
    void began();
    void held();
    /// Only once taken, and strayed.
    void moved(qreal x, qreal y);
    /// Only once taken, and with no second finger.
    void lifted(qreal x, qreal y);
    /// A second finger has landed, before anything is told of it. Both where they are now.
    void secondFinger(QPointF first, QPointF second);
    /// Once taken, two fingers: their distance changed by this much of it (0.1: 10% more).
    void pinched(qreal change);
    /// The compositor took the touch: it has no lift.
    void lost();

    void byFingerChanged();
    void takenChanged();
    void strayedChanged();
    void distanceChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void touchEvent(QTouchEvent *event) override;
    void timerEvent(QTimerEvent *event) override;

private:
    void watch(const QTouchEvent *event);
    void begin(const QTouchEvent *event);
    void update(const QTouchEvent *event);
    void end(const QTouchEvent *event);
    void twoFingers();
    void noteStray(QPointF p, const QTouchEvent *event);
    void disarm();
    void hold();
    void holdIfDue(const QTouchEvent *event);
    qint64 heldFor(const QTouchEvent *until) const;
    void setByFinger(bool on);
    void setTaken(bool on);
    void setStrayed(bool on);

    QPointer<QQuickWindow> m_window;
    QPointer<const QPointingDevice> m_device;
    QList<QEventPoint> m_points; ///< the fingers down, as last reported
    QPointF m_start;
    quint64 m_startTime = 0;
    QElapsedTimer m_clock;
    QBasicTimer m_timer;
    qreal m_distance = 12;
    qreal m_span = 0; ///< between two fingers
    int m_id = -1;
    int m_holdMs = -1; ///< armed while 0 or more
    bool m_late = false;
    bool m_down = false;
    bool m_two = false;
    bool m_byFinger = false;
    bool m_taken = false;
    bool m_grabs = false; ///< taken, until the next touch begins
    bool m_strayed = false;
};
