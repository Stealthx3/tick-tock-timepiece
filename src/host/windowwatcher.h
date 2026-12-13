// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The windows on The Timepiece's screen, for dodge, bead, sliver and behind
// (rules 4.17 to 4.20). It reads the plasma window-management protocol
// through libtaskmanager (geometry, maximized, fullscreen, minimized, stacking
// order, process id, virtual desktop and activity), and asks MediaWatcher
// which of them play media. KWin hands that protocol only to programs whose
// desktop file lists it (org.ticktock.Timepiece.desktop).

#pragma once

#include <QHash>
#include <QObject>
#include <QPoint>
#include <QTimer>
#include <QVariantList>

#include <taskmanager/activityinfo.h>
#include <taskmanager/taskfilterproxymodel.h>
#include <taskmanager/virtualdesktopinfo.h>
#include <taskmanager/windowtasksmodel.h>

#include "playermatch.h"

class MediaWatcher;

class WindowWatcher : public QObject
{
    Q_OBJECT

public:
    explicit WindowWatcher(MediaWatcher *media, QObject *parent = nullptr);

    /// Window geometry is global; The Timepiece's surface starts here.
    void setOrigin(QPoint origin);
    /// One map per window on the current virtual desktop and activity, in
    /// the surface's coordinates (TimepieceController::setWindows).
    QVariantList windows() const;
    /// "title x,y wxh flags" per window, for logs and tests.
    QStringList describe() const;

Q_SIGNALS:
    void changed();

private:
    /// Logs why a window does or does not play media, once per change.
    void noteMedia(const QString &title, const WindowIdentity &window, const QString &player, const QString &rule) const;

    MediaWatcher *m_media;
    mutable QHash<QString, QString> m_mediaNotes;
    // A filter over the window tasks, not TasksModel: TasksModel always
    // leaves out skip-taskbar windows, and dialogs are among them (rule 4.17).
    TaskManager::WindowTasksModel m_windows;
    TaskManager::TaskFilterProxyModel m_tasks;
    TaskManager::VirtualDesktopInfo m_desktops;
    TaskManager::ActivityInfo m_activities;
    QPoint m_origin;
    QTimer m_settle;
};
