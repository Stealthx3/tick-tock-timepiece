// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "plasmatray.h"

#include <KConfig>
#include <KConfigGroup>

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>

using namespace Qt::StringLiterals;

QString PlasmaTray::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/plasma-org.kde.plasma.desktop-appletsrc"_s;
}

namespace
{
/// A group's subgroups by number (groupList() has no set order, and it
/// differs between KConfig builds), so the combined lists come out the same.
QStringList byNumber(const KConfigGroup &group)
{
    QStringList ids = group.groupList();
    std::sort(ids.begin(), ids.end(), [](const QString &a, const QString &b) {
        bool okA = false, okB = false;
        const qlonglong na = a.toLongLong(&okA), nb = b.toLongLong(&okB);
        if (okA != okB) {
            return okA; // numbered groups first
        }
        return okA ? na < nb : a < b;
    });
    return ids;
}
} // namespace

QVariantMap PlasmaTray::read(const QString &path)
{
    if (!QFileInfo::exists(path)) {
        return {};
    }
    const KConfig config(path, KConfig::SimpleConfig);
    const KConfigGroup containments = config.group(u"Containments"_s);
    // Where a system tray keeps its lists, as Plasma has written it over
    // the years: the system tray's own containment
    // (org.kde.plasma.private.systemtray, [Containments][N][General]), or
    // the system tray applet in a panel (org.kde.plasma.systemtray,
    // [Containments][N][Applets][M][General]; Plasma 6.6 on the
    // maintainer's workstation, 2026-12-13). An applet may point at its
    // containment (SystrayContainmentId), which is read too.
    const QStringList containmentIds = byNumber(containments);
    QStringList trayContainments;
    for (const QString &id : containmentIds) {
        const KConfigGroup c = containments.group(id);
        if (c.readEntry("plugin", QString()) == "org.kde.plasma.private.systemtray"_L1) {
            trayContainments << id;
        }
    }
    struct Source {
        KConfigGroup general;
        QString name;
    };
    QList<Source> sources;
    QStringList read; // containments already taken, once each
    const auto takeContainment = [&](const QString &id) {
        if (!read.contains(id)) {
            read << id;
            sources.append({containments.group(id).group(u"General"_s), u"containment "_s + id});
        }
    };
    for (const QString &id : containmentIds) {
        const KConfigGroup c = containments.group(id);
        if (trayContainments.contains(id)) {
            takeContainment(id);
        }
        const KConfigGroup applets = c.group(u"Applets"_s);
        for (const QString &appletId : byNumber(applets)) {
            const KConfigGroup a = applets.group(appletId);
            if (a.readEntry("plugin", QString()) != "org.kde.plasma.systemtray"_L1) {
                continue;
            }
            const QString target = a.group(u"Configuration"_s).readEntry("SystrayContainmentId", QString());
            // Its own lists, or none yet (Plasma's rule for every app) when
            // it names no containment that keeps them.
            if (a.hasGroup(u"General"_s) || target.isEmpty() || !containments.hasGroup(target)) {
                sources.append({a.group(u"General"_s), u"applet "_s + appletId});
            }
            if (!target.isEmpty() && containments.hasGroup(target)) {
                takeContainment(target); // its containment, whatever its plugin says
            }
        }
    }
    if (sources.isEmpty()) {
        return {};
    }
    bool showAll = false;
    QStringList shown, hidden, names;
    for (const Source &source : std::as_const(sources)) {
        names << source.name;
        showAll = showAll || source.general.readEntry("showAllItems", false);
        for (const QString &i : source.general.readEntry("shownItems", QStringList())) {
            if (!i.isEmpty() && !shown.contains(i)) {
                shown << i;
            }
        }
        for (const QString &i : source.general.readEntry("hiddenItems", QStringList())) {
            if (!i.isEmpty() && !hidden.contains(i)) {
                hidden << i;
            }
        }
    }
    return {{u"showAll"_s, showAll}, {u"shown"_s, shown}, {u"hidden"_s, hidden}, {u"sources"_s, names}};
}

PlasmaTray::PlasmaTray(const QString &path, QObject *parent)
    : QObject(parent)
    , m_path(path)
    , m_settings(read(path))
{
    m_settle.setSingleShot(true);
    m_settle.setInterval(250); // Plasma writes, then renames: read once it is done
    connect(&m_settle, &QTimer::timeout, this, &PlasmaTray::reread);
    const QString folder = QFileInfo(path).absolutePath();
    QDir().mkpath(folder);
    m_watcher.addPath(folder);
    if (QFileInfo::exists(path)) {
        m_watcher.addPath(path);
    }
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_settle, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));
}

void PlasmaTray::reread()
{
    // A file replaced by a rename is no longer watched: watch the new one.
    if (QFileInfo::exists(m_path) && !m_watcher.files().contains(m_path)) {
        m_watcher.addPath(m_path);
    }
    const QVariantMap now = read(m_path);
    if (now != m_settings) {
        m_settings = now;
        Q_EMIT changed();
    }
}
