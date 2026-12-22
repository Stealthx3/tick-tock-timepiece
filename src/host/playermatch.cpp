// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "playermatch.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringList>

using namespace Qt::StringLiterals;

namespace
{
/// Letters and digits only, lower case: "IcefinPlayer" and "icefin-player"
/// are the same name.
QString nameKey(const QString &s)
{
    QString out;
    for (const QChar c : s) {
        if (c.isLetterOrNumber()) {
            out += c.toLower();
        }
    }
    return out;
}

/// The last part of a reverse-DNS id ("io.github.x.Player" → "Player").
QString lastPart(const QString &id)
{
    const qsizetype dot = id.lastIndexOf(u'.');
    return dot < 0 ? id : id.mid(dot + 1);
}

/// org.mpris.MediaPlayer2.<Stem>[.<instance>] → <Stem>.
QString busStem(const QString &busName)
{
    static const QString prefix = u"org.mpris.MediaPlayer2."_s;
    if (!busName.startsWith(prefix)) {
        return {};
    }
    const QString rest = busName.mid(prefix.size());
    const qsizetype dot = rest.indexOf(u'.');
    return dot < 0 ? rest : rest.left(dot);
}

bool sameId(const QString &a, const QString &b)
{
    const QString na = normalizedAppId(a);
    return !na.isEmpty() && na == normalizedAppId(b);
}
} // namespace

QString normalizedAppId(const QString &id)
{
    QString s = id.trimmed().toLower();
    if (s.endsWith(u".desktop"_s)) {
        s.chop(8);
    }
    return s;
}

QString desktopIdOfLauncher(const QString &url)
{
    if (url.isEmpty()) {
        return {};
    }
    QString s = url;
    if (s.startsWith(u"applications:"_s)) {
        s = s.mid(13);
    } else {
        if (s.startsWith(u"file://"_s)) {
            s = s.mid(7);
        }
        const qsizetype slash = s.lastIndexOf(u'/');
        if (slash >= 0) {
            s = s.mid(slash + 1);
        }
    }
    const qsizetype query = s.indexOf(u'?');
    if (query >= 0) {
        s = s.left(query);
    }
    if (!s.endsWith(u".desktop"_s)) {
        return {};
    }
    s.chop(8);
    return s;
}

FlatpakInstance flatpakOf(uint pid, const QString &procRoot)
{
    if (pid == 0) {
        return {};
    }
    const QString dir = procRoot + u'/' + QString::number(pid);
    // The cgroup: flatpak run puts itself, the D-Bus proxy and the sandbox in
    // one systemd scope, app-flatpak-<app>-<instance>.scope.
    QFile cgroup(dir + u"/cgroup"_s);
    if (cgroup.open(QIODevice::ReadOnly)) {
        static const QRegularExpression scope(u"app-flatpak-(.+)-([0-9]+)\\.scope"_s);
        const QRegularExpressionMatch m = scope.match(QString::fromUtf8(cgroup.readAll()));
        if (m.hasMatch()) {
            return {m.captured(1), m.captured(2)};
        }
    }
    // Inside the sandbox: its /.flatpak-info names the app and instance.
    QFile info(dir + u"/root/.flatpak-info"_s);
    if (info.open(QIODevice::ReadOnly)) {
        FlatpakInstance out;
        QString group;
        for (const QString &line : QString::fromUtf8(info.readAll()).split(u'\n')) {
            const QString l = line.trimmed();
            if (l.startsWith(u'[')) {
                group = l;
            } else if (group == u"[Application]"_s && l.startsWith(u"name="_s)) {
                out.app = l.mid(5);
            } else if (group == u"[Instance]"_s && l.startsWith(u"instance-id="_s)) {
                out.instance = l.mid(12);
            }
        }
        return out;
    }
    return {};
}

QString startupWmClassOf(const QString &desktopEntry, const QStringList &dirs)
{
    QString id = desktopEntry.trimmed();
    if (id.isEmpty() || id.contains(u'/')) {
        return {};
    }
    if (!id.endsWith(u".desktop"_s)) {
        id += u".desktop"_s;
    }
    const QStringList where = dirs.isEmpty() ? QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation) : dirs;
    for (const QString &dir : where) {
        QFile file(dir + u'/' + id);
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        // The first file found is the one in effect, as for any desktop file.
        bool inEntry = false;
        for (const QString &line : QString::fromUtf8(file.readAll()).split(u'\n')) {
            const QString l = line.trimmed();
            if (l.startsWith(u'[')) {
                inEntry = l == u"[Desktop Entry]"_s;
            } else if (inEntry && l.startsWith(u"StartupWMClass"_s)) {
                const qsizetype eq = l.indexOf(u'=');
                if (eq > 0 && l.left(eq).trimmed() == u"StartupWMClass"_s) {
                    return l.mid(eq + 1).trimmed();
                }
            }
        }
        return {};
    }
    return {};
}

QString processNameOf(uint pid, const QString &procRoot)
{
    if (pid == 0) {
        return {};
    }
    const QString dir = procRoot + u'/' + QString::number(pid);
    const QString exe = QFileInfo(dir + u"/exe"_s).symLinkTarget();
    if (!exe.isEmpty()) {
        return QFileInfo(exe).fileName();
    }
    QFile comm(dir + u"/comm"_s);
    return comm.open(QIODevice::ReadOnly) ? QString::fromUtf8(comm.readAll()).trimmed() : QString();
}

QString playerMatch(const PlayerIdentity &player, const WindowIdentity &window)
{
    if (player.pid != 0 && player.pid == window.pid) {
        return u"pid"_s;
    }
    if (!player.flatpak.instance.isEmpty() && player.flatpak.instance == window.flatpak.instance
        && sameId(player.flatpak.app, window.flatpak.app)) {
        return u"flatpak instance"_s;
    }
    if (sameId(player.desktopEntry, window.appId) || sameId(player.desktopEntry, window.desktopId)
        || sameId(player.desktopEntry, window.flatpak.app) || sameId(player.desktopEntryWmClass, window.appId)) {
        return u"desktop entry"_s;
    }
    if (sameId(player.flatpak.app, window.flatpak.app) || sameId(player.flatpak.app, window.appId)
        || sameId(player.flatpak.app, window.desktopId)) {
        return u"flatpak app"_s;
    }
    const QString stem = nameKey(busStem(player.busName));
    if (stem.size() >= 3) {
        for (const QString &name :
             {window.appId, lastPart(window.appId), window.desktopId, lastPart(window.desktopId), window.appName, window.processName}) {
            if (nameKey(name) == stem) {
                return u"bus name"_s;
            }
        }
    }
    return {};
}
