// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "windowwatcher.h"
#include "mediawatcher.h"

#include <QLoggingCategory>
#include <QRect>
#include <QSet>
#include <QUrl>

#include <KWindowSystem>
#include <taskmanager/abstracttasksmodel.h>

using namespace Qt::StringLiterals;
using TaskManager::AbstractTasksModel;

Q_LOGGING_CATEGORY(lcMedia, "org.ticktock.timepiece.media", QtInfoMsg)

WindowWatcher::WindowWatcher(MediaWatcher *media, QObject *parent)
    : QObject(parent)
    , m_media(media)
{
    m_tasks.setSourceModel(&m_windows);
    // Only what is on screen now: the current virtual desktop and activity.
    // (Plasma 6.6's filter cannot follow the current desktop by itself.)
    const auto follow = [this] {
        m_tasks.setVirtualDesktop(m_desktops.currentDesktop());
        m_tasks.setActivity(m_activities.currentActivity());
    };
    follow();
    connect(&m_desktops, &TaskManager::VirtualDesktopInfo::currentDesktopChanged, this, follow);
    connect(&m_activities, &TaskManager::ActivityInfo::currentActivityChanged, this, follow);
    m_tasks.setFilterByVirtualDesktop(true);
    m_tasks.setFilterByActivity(true);
    m_tasks.setFilterByScreen(false); // the core compares geometry with its screen
    m_tasks.setFilterMinimized(false); // reported, and ignored by the core
    // Rule 4.17 (artbook 5.12): skip-taskbar windows do not cover, but a
    // dialog counts as its parent, and KWin marks dialogs skip-taskbar.
    // libtaskmanager does not say whose dialog a window is, so windows() keeps
    // a skip-taskbar window when its process also has an ordinary window.
    m_tasks.setFilterSkipTaskbar(false);

    // Many changes arrive together (a move sends geometry and stacking): one
    // update per event loop pass.
    m_settle.setSingleShot(true);
    m_settle.setInterval(0);
    connect(&m_settle, &QTimer::timeout, this, &WindowWatcher::changed);
    const auto poke = [this] {
        m_settle.start();
    };
    connect(&m_tasks, &QAbstractItemModel::dataChanged, this, poke);
    connect(&m_tasks, &QAbstractItemModel::rowsInserted, this, poke);
    connect(&m_tasks, &QAbstractItemModel::rowsRemoved, this, poke);
    connect(&m_tasks, &QAbstractItemModel::modelReset, this, poke);
    connect(&m_tasks, &QAbstractItemModel::layoutChanged, this, poke);
    connect(m_media, &MediaWatcher::changed, this, poke);
    connect(KWindowSystem::self(), &KWindowSystem::showingDesktopChanged, this, poke);
}

void WindowWatcher::setOrigin(QPoint origin)
{
    if (origin != m_origin) {
        m_origin = origin;
        m_settle.start();
    }
}

QVariantList WindowWatcher::windows() const
{
    QVariantList out;
    // "Show desktop" hides the windows without minimizing them: none covers.
    if (KWindowSystem::showingDesktop()) {
        return out;
    }
    QSet<uint> withOrdinaryWindow;
    for (int row = 0; row < m_tasks.rowCount(); ++row) {
        const QModelIndex i = m_tasks.index(row, 0);
        if (i.data(AbstractTasksModel::IsWindow).toBool() && !i.data(AbstractTasksModel::SkipTaskbar).toBool()) {
            withOrdinaryWindow.insert(i.data(AbstractTasksModel::AppPid).toUInt());
        }
    }
    for (int row = 0; row < m_tasks.rowCount(); ++row) {
        const QModelIndex i = m_tasks.index(row, 0);
        if (!i.data(AbstractTasksModel::IsWindow).toBool()) {
            continue; // launchers and startup notifications
        }
        const bool skip = i.data(AbstractTasksModel::SkipTaskbar).toBool();
        const uint owner = i.data(AbstractTasksModel::AppPid).toUInt();
        if (skip && (owner == 0 || !withOrdinaryWindow.contains(owner))) {
            continue; // a skip-taskbar window of its own, not a dialog
        }
        const QRect g = i.data(AbstractTasksModel::Geometry).toRect().translated(-m_origin);
        const uint pid = i.data(AbstractTasksModel::AppPid).toUInt();
        const QString appId = i.data(AbstractTasksModel::AppId).toString();
        WindowIdentity identity;
        identity.pid = pid;
        identity.appId = appId;
        identity.desktopId = desktopIdOfLauncher(i.data(AbstractTasksModel::LauncherUrlWithoutIcon).toUrl().toString());
        identity.appName = i.data(AbstractTasksModel::AppName).toString();
        identity.flatpak = flatpakOf(pid);
        identity.processName = processNameOf(pid);
        QString rule;
        const QString player = m_media->playingIn(identity, &rule);
        noteMedia(i.data(Qt::DisplayRole).toString(), identity, player, rule);
        out << QVariantMap{{u"id"_s, i.data(Qt::DisplayRole).toString()},
                           {u"x"_s, g.x()},
                           {u"y"_s, g.y()},
                           {u"width"_s, g.width()},
                           {u"height"_s, g.height()},
                           {u"minimized"_s, i.data(AbstractTasksModel::IsMinimized).toBool()},
                           {u"maximized"_s, i.data(AbstractTasksModel::IsMaximized).toBool()},
                           {u"fullscreen"_s, i.data(AbstractTasksModel::IsFullScreen).toBool()},
                           {u"playingMedia"_s, !player.isEmpty()},
                           {u"stacking"_s, i.data(AbstractTasksModel::StackingOrder).toInt()}};
    }
    return out;
}

void WindowWatcher::noteMedia(const QString &title, const WindowIdentity &w, const QString &player, const QString &rule) const
{
    // Once per change, and for a window that plays nothing only while some
    // player plays: why it does or does not count as playing (sliver).
    const QStringList playing = m_media->playing();
    const QString key = w.appId + u'/' + QString::number(w.pid);
    const QString why = !player.isEmpty() ? u"plays media: %1 (by %2)"_s.arg(player, rule)
        : playing.isEmpty()                ? QString()
                                           : u"plays no media; playing: %1"_s.arg(playing.join(u", "_s));
    if (m_mediaNotes.value(key) == why) {
        return;
    }
    m_mediaNotes.insert(key, why);
    if (!why.isEmpty()) {
        qCInfo(lcMedia).noquote() << u"window \"%1\" app %2 pid %3 (%6)%4%5:"_s.arg(title, w.appId).arg(w.pid)
                                           .arg(w.desktopId.isEmpty() ? QString() : u" desktop "_s + w.desktopId,
                                                w.flatpak.app.isEmpty() ? QString() : u" flatpak %1/%2"_s.arg(w.flatpak.app, w.flatpak.instance), w.processName)
                                    << why;
    }
}

QStringList WindowWatcher::describe() const
{
    QStringList out;
    for (const QVariant &v : windows()) {
        const QVariantMap m = v.toMap();
        QStringList flags;
        for (const char *f : {"minimized", "maximized", "fullscreen", "playingMedia"}) {
            if (m.value(QString::fromLatin1(f)).toBool()) {
                flags << QString::fromLatin1(f);
            }
        }
        out << u"%1 %2,%3 %4x%5 stack=%6 %7"_s.arg(m.value(u"id"_s).toString())
                   .arg(m.value(u"x"_s).toInt())
                   .arg(m.value(u"y"_s).toInt())
                   .arg(m.value(u"width"_s).toInt())
                   .arg(m.value(u"height"_s).toInt())
                   .arg(m.value(u"stacking"_s).toInt())
                   .arg(flags.join(u',') );
    }
    return out;
}
