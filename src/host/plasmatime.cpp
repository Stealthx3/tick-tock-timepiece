// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "plasmatime.h"

#include "plasmatray.h"

#include <KConfig>
#include <KConfigGroup>

#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace
{
/// [Formats] of plasma-localerc, with the system's defaults under the user's
/// as Plasma reads it.
QMap<QString, QString> regionFile()
{
    const KConfig config(u"plasma-localerc"_s, KConfig::CascadeConfig);
    const KConfigGroup formats = config.group(u"Formats"_s);
    QMap<QString, QString> out;
    for (const QString &v : PlasmaTime::variables()) {
        if (const QString value = formats.readEntry(v, QString()); !value.isEmpty()) {
            out.insert(v, value);
        }
    }
    return out;
}
} // namespace

QStringList PlasmaTime::variables()
{
    return {u"LC_ALL"_s, u"LC_TIME"_s, u"LANG"_s};
}

QString PlasmaTime::regionName(const QMap<QString, QString> &file, const QMap<QString, QString> &env)
{
    for (const QString &v : variables()) {
        if (const QString value = file.value(v, env.value(v)); !value.isEmpty()) {
            return value;
        }
    }
    return {};
}

QString PlasmaTime::clockChoice(const QString &path)
{
    if (!QFileInfo::exists(path)) {
        return u"region"_s;
    }
    const KConfig config(path, KConfig::SimpleConfig);
    const KConfigGroup containments = config.group(u"Containments"_s);
    // The lowest containment and applet number with a choice: groupList()
    // has no set order.
    std::pair<std::pair<int, int>, QString> first{{0, 0}, u"region"_s};
    const QStringList containmentIds = containments.groupList();
    for (const QString &id : containmentIds) {
        const KConfigGroup applets = containments.group(id).group(u"Applets"_s);
        const QStringList appletIds = applets.groupList();
        for (const QString &appletId : appletIds) {
            const KConfigGroup a = applets.group(appletId);
            if (a.readEntry("plugin", QString()) != "org.kde.plasma.digitalclock"_L1) {
                continue;
            }
            const int use24 = a.group(u"Configuration"_s).group(u"Appearance"_s).readEntry("use24hFormat", 1);
            if (use24 != 0 && use24 != 2) {
                continue;
            }
            const std::pair<int, int> at{id.toInt(), appletId.toInt()};
            if (first.second == "region"_L1 || at < first.first) {
                first = {at, use24 == 0 ? u"12"_s : u"24"_s};
            }
        }
    }
    return first.second;
}

std::optional<QStringList> PlasmaTime::calendarPlugins(const QString &path)
{
    if (!QFileInfo::exists(path)) {
        return std::nullopt;
    }
    const KConfig config(path, KConfig::SimpleConfig);
    const KConfigGroup containments = config.group(u"Containments"_s);
    std::optional<std::pair<std::pair<int, int>, QStringList>> first;
    const QStringList containmentIds = containments.groupList();
    for (const QString &id : containmentIds) {
        const KConfigGroup applets = containments.group(id).group(u"Applets"_s);
        const QStringList appletIds = applets.groupList();
        for (const QString &appletId : appletIds) {
            const KConfigGroup a = applets.group(appletId);
            if (a.readEntry("plugin", QString()) != "org.kde.plasma.digitalclock"_L1) {
                continue;
            }
            const KConfigGroup general = a.group(u"Configuration"_s).group(u"General"_s);
            if (!general.hasKey("enabledCalendarPlugins")) {
                continue;
            }
            const std::pair<int, int> at{id.toInt(), appletId.toInt()};
            if (!first || at < first->first) {
                QStringList ids = general.readEntry("enabledCalendarPlugins", QStringList());
                // Plasma 5 wrote paths to the plugin files: their base names are the ids.
                for (QString &plugin : ids) {
                    plugin = QFileInfo(plugin).completeBaseName();
                }
                ids.removeAll(QString());
                first = {at, ids};
            }
        }
    }
    if (!first) {
        return std::nullopt;
    }
    return first->second;
}

PlasmaTime::PlasmaTime(QObject *parent)
    : QObject(parent)
    , m_applets(PlasmaTray::defaultPath())
    , m_region(QFileInfo(m_applets).absolutePath() + u"/plasma-localerc"_s)
{
    // What Plasma's file held at login is in the environment too. It is not
    // the environment's own word then: taken out of the file later ("inherit
    // the language"), it must not come back from there.
    const QMap<QString, QString> file = regionFile();
    for (const QString &v : variables()) {
        if (!file.contains(v)) {
            m_env.insert(v, qEnvironmentVariable(v.toLatin1().constData()));
        }
    }
    m_settle.setSingleShot(true);
    m_settle.setInterval(250); // written, then renamed: read once it is done
    connect(&m_settle, &QTimer::timeout, this, &PlasmaTime::reread);
    QDir().mkpath(QFileInfo(m_applets).absolutePath());
    m_watcher.addPath(QFileInfo(m_applets).absolutePath());
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_settle, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));
    reread();
}

void PlasmaTime::watch()
{
    // A file replaced by a rename is no longer watched: watch the new one.
    for (const QString &path : {m_applets, m_region}) {
        if (QFileInfo::exists(path) && !m_watcher.files().contains(path)) {
            m_watcher.addPath(path);
        }
    }
}

void PlasmaTime::reread()
{
    watch();
    const QString choice = clockChoice(m_applets);
    const QString name = regionName(regionFile(), m_env);
    const QLocale locale = name.isEmpty() ? QLocale() : QLocale(name);
    if (choice != m_choice || locale != m_locale) {
        m_choice = choice;
        m_locale = locale;
        Q_EMIT changed();
    }
}
