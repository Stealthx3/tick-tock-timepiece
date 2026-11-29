// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "windowwatcher.h"
#include "mediawatcher.h"

#include <QRect>

#include <taskmanager/abstracttasksmodel.h>

using namespace Qt::StringLiterals;
using TaskManager::AbstractTasksModel;

WindowWatcher::WindowWatcher(MediaWatcher *media, QObject *parent)
    : QObject(parent)
    , m_media(media)
{
    m_tasks.setGroupMode(TaskManager::TasksModel::GroupDisabled);
    // Only what is on screen now: the current virtual desktop and activity.
    m_tasks.setFilterByVirtualDesktop(true);
    m_tasks.setFilterByActivity(true);
    m_tasks.setFilterByScreen(false); // the core compares geometry with its screen
    m_tasks.setFilterMinimized(false); // reported, and ignored by the core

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
    for (int row = 0; row < m_tasks.rowCount(); ++row) {
        const QModelIndex i = m_tasks.index(row, 0);
        if (!i.data(AbstractTasksModel::IsWindow).toBool()) {
            continue; // launchers and startup notifications
        }
        const QRect g = i.data(AbstractTasksModel::Geometry).toRect().translated(-m_origin);
        const uint pid = i.data(AbstractTasksModel::AppPid).toUInt();
        const QString appId = i.data(AbstractTasksModel::AppId).toString();
        out << QVariantMap{{u"id"_s, i.data(Qt::DisplayRole).toString()},
                           {u"x"_s, g.x()},
                           {u"y"_s, g.y()},
                           {u"width"_s, g.width()},
                           {u"height"_s, g.height()},
                           {u"minimized"_s, i.data(AbstractTasksModel::IsMinimized).toBool()},
                           {u"maximized"_s, i.data(AbstractTasksModel::IsMaximized).toBool()},
                           {u"fullscreen"_s, i.data(AbstractTasksModel::IsFullScreen).toBool()},
                           {u"playingMedia"_s, m_media->isPlaying(pid, appId)},
                           {u"stacking"_s, i.data(AbstractTasksModel::StackingOrder).toInt()}};
    }
    return out;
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
