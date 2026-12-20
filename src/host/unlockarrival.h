// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The handover from the lock screen (tick-tock-shell's docs/lock-screen.md):
// what its UnlockFrom call says, and when the lock begins and ends. The
// Timepiece plays its arrival when the lock ends (main.cpp).

#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QTimer>

#include <optional>

/// Where the lock screen had the picture and the halves of the band, in logical
/// pixels from the top left of `screen`.
struct UnlockCall {
    QString screen;
    QPointF middle; ///< The picture's.
    double diameter = 0;
    QString file; ///< The picture, or "".
    QRectF left, right;
    bool still = false;

    /// Reads the call's JSON, written by another program: everything it needs is
    /// there, of its type and of a size that can be on a screen, or nothing.
    static std::optional<UnlockCall> read(const QString &json, QString *why = nullptr);
    /// Whether all of it is on a screen of this size.
    bool fits(const QSizeF &screenSize) const;
};

/// The person's picture, cut round, `side` pixels across; null unless `path` is
/// an ordinary picture file of an ordinary size.
QImage readUnlockPicture(const QString &path, int side);

/// Keeps the last UnlockFrom call for as long as it is good for, and follows
/// the lock (org.freedesktop.ScreenSaver) without ever waiting for it.
class UnlockArrival : public QObject
{
    Q_OBJECT

public:
    explicit UnlockArrival(QObject *parent = nullptr);

    /// How long a call is good for, in milliseconds (the handover).
    static constexpr int goodFor = 3000;

    void take(const QString &json);
    bool locked() const
    {
        return m_locked;
    }

Q_SIGNALS:
    /// The lock is about to end: get ready, unseen, for `call`.
    void coming(const UnlockCall &call);
    /// The person's picture for it has been read (null: there is none). It
    /// can come before or after arrived().
    void picture(const QImage &image);
    /// The lock has ended, and the call is still good.
    void arrived(const UnlockCall &call);
    /// It did not end in time, or the screen is locked again.
    void calledOff();

private Q_SLOTS:
    void onActiveChanged(bool active);

private:
    void forget();

    std::optional<UnlockCall> m_call;
    QTimer m_old;
    bool m_locked = false;
    quint64 m_generation = 0; ///< A picture read for an older call is dropped.
};
