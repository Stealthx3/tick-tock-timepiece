// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The handover from the lock screen (tick-tock-shell's docs/lock-screen.md):
// what its UnlockFrom call says, and when the lock begins and ends. The
// Timepiece plays its arrival when the lock ends (main.cpp).

#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QString>
#include <QTimer>

#include <functional>
#include <optional>

/// The screen a lock screen was on, as far as the rules for drawing over it
/// need it: its size in logical pixels and QScreen's devicePixelRatio.
struct LockScreenSpace {
    QSizeF size;
    qreal scale = 1;
};

/// Where anything is that a call the rules take (UnlockCall::asOnTheLockScreen)
/// draws over the lock screen, the ring of ticks round the picture included,
/// in logical pixels on its screen.
struct LockScreenAreas {
    QRectF picture, left, right;
};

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
    /// Whether the picture and the halves are where Ember's lock screen has them
    /// at the login on a screen like this, give or take its rounding
    /// (tick-tock-shell's EmberLockScreenUi.qml with tick-tock-themes'
    /// Geometry.js): the picture no larger than the login's, in the middle and
    /// no lower than the lock screen ever puts it, so above the password field
    /// and the messages under it; each half the band's height in its bottom
    /// corner. `why` says what is not.
    bool asOnTheLockScreen(const LockScreenSpace &space, QString *why = nullptr) const;
    /// What such calls can cover at most on a screen like this.
    static LockScreenAreas areas(const LockScreenSpace &space);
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
    /// The longest the picture and the halves are drawn over the lock screen
    /// (overlay()), in milliseconds, whatever else happens.
    static constexpr int overlayFor = 400;

    /// A call; `sender` is the D-Bus connection it came from ("" for none).
    void take(const QString &json, const QString &sender = {});
    bool locked() const
    {
        return m_locked;
    }

    /// The screens a call may be about (the host's QGuiApplication::screens()).
    void setScreens(std::function<std::optional<LockScreenSpace>(const QString &name)> screens)
    {
        m_screens = std::move(screens);
    }
    /// Who counts as the lock screen. Tests only: else it is the greeter KWin
    /// started for this lock, found on the bus while the screen is locked.
    void setGreeterCheck(std::function<bool(const QString &sender)> check)
    {
        m_isGreeter = std::move(check);
    }
    /// Whether `pid` is the lock screen's greeter: a child of the compositor
    /// (`compositor`, the owner of org.kde.KWin) that runs kscreenlocker_greet.
    static bool isGreeterProcess(qint64 pid, qint64 compositor);
    /// The files the lock screen can have the person's picture from (KUser's
    /// faceIconPath(): AccountsService's, then ~/.face.icon).
    static QStringList faceFiles();

    /// Whether the picture and the halves are drawn over the lock screen now.
    bool overlaid() const
    {
        return m_overlaid;
    }
    /// Ends that, saying why (the host: handed over to the arrival's first
    /// frame, or nothing to hand over to).
    void endOverlay(const QString &why);
    /// How long ago the last overlay was shown, in ms (the log).
    qint64 overlayAge() const
    {
        return m_overlayShown.isValid() ? m_overlayShown.elapsed() : -1;
    }
    /// What became of the last call's overlay, for tests and the log.
    QString overlayNote() const
    {
        return m_overlayNote;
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
    /// Draw the picture and the halves where `call` says, over the lock screen,
    /// until overlayEnded(): the lock screen's own call while it is locked
    /// (considerOverlay()). `picture` is the person's (null: none). Before
    /// coming() and picture() for the same call.
    void overlay(const UnlockCall &call, const QImage &picture);
    void overlayEnded();
    /// The screen is locked, or unlocked (org.freedesktop.ScreenSaver).
    void lockBegan();
    void lockEnded();

private Q_SLOTS:
    void onActiveChanged(bool active);
    void onNameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);

private:
    void forget();
    void considerOverlay(const UnlockCall &call, const QString &sender, const QImage &picture);
    void lockBegins();
    void lookForGreeter();
    void checkName(const QString &name);
    void readFaces();

    std::optional<UnlockCall> m_call;
    QTimer m_old;
    bool m_locked = false;
    quint64 m_generation = 0; ///< A picture read for an older call is dropped.

    std::function<std::optional<LockScreenSpace>(const QString &)> m_screens;
    std::function<bool(const QString &)> m_isGreeter;
    quint64 m_lockGeneration = 0; ///< What was looked up for an older lock is dropped.
    qint64 m_compositor = 0; ///< The pid of org.kde.KWin's owner, for this lock.
    QSet<QString> m_greeters; ///< The greeter's D-Bus connections.
    QHash<QString, QImage> m_faces; ///< The person's picture, read as the lock began.
    bool m_overlaid = false;
    bool m_overlayUsed = false; ///< One per lock.
    QString m_overlaySender;
    QTimer m_overlayLimit;
    QElapsedTimer m_overlayShown;
    QString m_overlayNote;
};
