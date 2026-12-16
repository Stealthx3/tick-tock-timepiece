// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Music in the home fan opened from the clock, as in tick-tock-home's own pie
// (tick-tock-home-search, docs/status/2026-12-16-home-for-hosts.md): the music
// control while a player is open, else the default music app. What the slice
// is, when it changes and what runs is tick-tock-home's word; this only gives
// the fan's controls a player to control, and passes home's answers on to the
// open pie.
//
// The player source (tick-tock-controls' MediaPlayerSource) is made when the
// home fan first opens, so nothing here watches players before that. Without
// it, or with a pie engine, controls or tick-tock-home from before all this,
// the fan is as it was: Music is a plain action there.

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

class HomeLink;
class QQmlEngine;

class HomeMusic : public QObject
{
    Q_OBJECT

public:
    /// `timepiece`: the Timepiece item, with its `pie`, `controls`,
    /// `bindings`, `openPie` and `homeSource`.
    HomeMusic(QQmlEngine *engine, QObject *timepiece, HomeLink *home, QObject *parent = nullptr);

private Q_SLOTS:
    void onFanOpening(const QString &kind);
    void onItemChanged(const QString &path, const QString &item);
    void onRan(const QString &path, const QString &error);

private:
    /// The open fan is tick-tock-home's menu.
    bool showsHome() const;

    QQmlEngine *m_engine;
    QPointer<QObject> m_timepiece;
    QPointer<QObject> m_pie;
    QPointer<HomeLink> m_home;
    bool m_tried = false;
};
