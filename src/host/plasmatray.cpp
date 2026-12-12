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

QVariantMap PlasmaTray::read(const QString &path)
{
    if (!QFileInfo::exists(path)) {
        return {};
    }
    const KConfig config(path, KConfig::SimpleConfig);
    const KConfigGroup containments = config.group(u"Containments"_s);
    bool any = false;
    bool showAll = false;
    QStringList shown, hidden;
    // groupList() has no set order (it differs between KConfig builds): take
    // the containments by number, so the combined lists come out the same.
    QStringList ids = containments.groupList();
    std::sort(ids.begin(), ids.end(), [](const QString &a, const QString &b) {
        bool okA = false, okB = false;
        const qlonglong na = a.toLongLong(&okA), nb = b.toLongLong(&okB);
        if (okA != okB) {
            return okA; // numbered containments first
        }
        return okA ? na < nb : a < b;
    });
    for (const QString &id : std::as_const(ids)) {
        const KConfigGroup c = containments.group(id);
        if (c.readEntry("plugin", QString()) != "org.kde.plasma.private.systemtray"_L1) {
            continue;
        }
        any = true;
        const KConfigGroup general = c.group(u"General"_s);
        showAll = showAll || general.readEntry("showAllItems", false);
        for (const QString &i : general.readEntry("shownItems", QStringList())) {
            if (!i.isEmpty() && !shown.contains(i)) {
                shown << i;
            }
        }
        for (const QString &i : general.readEntry("hiddenItems", QStringList())) {
            if (!i.isEmpty() && !hidden.contains(i)) {
                hidden << i;
            }
        }
    }
    if (!any) {
        return {};
    }
    return {{u"showAll"_s, showAll}, {u"shown"_s, shown}, {u"hidden"_s, hidden}};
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
