// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// How Plasma writes the time, read live (the maintainer, 2026-12-16: the
// digital faces "follow Plasma", 12 or 24 hours). Two places, both in the
// user's config folder:
//   plasma-org.kde.plasma.desktop-appletsrc: a digital clock's own choice,
//     use24hFormat in its [Configuration][Appearance] (0: 12 hours, 1: the
//     region's, 2: 24 hours). 12 or 24 there wins.
//   plasma-localerc: the region, as System Settings, Region & Language saves
//     it: [Formats] LC_TIME, else LANG. Plasma exports it when the session
//     starts, so a change reaches Plasma's own clock at the next login;
//     The Timepiece follows the file at once.

#pragma once

#include <QFileSystemWatcher>
#include <QLocale>
#include <QMap>
#include <QObject>
#include <QString>
#include <QTimer>

#include <optional>

class PlasmaTime : public QObject
{
    Q_OBJECT

public:
    /// A digital clock's own choice in the appletsrc at `path`: "12" or
    /// "24", or "region" when there is no such clock or it follows the
    /// region. With several clocks the first that made a choice counts, by
    /// containment and applet number.
    static QString clockChoice(const QString &path);
    /// The calendar plugins a digital clock in the appletsrc at `path` shows
    /// events from (its [Configuration][General] enabledCalendarPlugins, as
    /// plugin ids: "holidaysevents", "pimevents", ...), for the Timepiece's
    /// Calendar. The first clock that has the entry, by containment and
    /// applet number; nothing when none has it (empty: the clock shows none).
    static std::optional<QStringList> calendarPlugins(const QString &path);
    /// The variables that name the time's locale, the strongest first.
    static QStringList variables();
    /// The locale's name for times: each variable from Plasma's file
    /// (`file`), else from the environment (`env`); empty when none says.
    static QString regionName(const QMap<QString, QString> &file, const QMap<QString, QString> &env);

    explicit PlasmaTime(QObject *parent = nullptr);
    /// "12", "24" or "region" (TimeFormat.qml).
    QString choice() const
    {
        return m_choice;
    }
    QLocale locale() const
    {
        return m_locale;
    }

Q_SIGNALS:
    /// The choice or the region differs from the last one read.
    void changed();

private:
    void reread();
    void watch();

    QString m_applets, m_region;
    QMap<QString, QString> m_env;
    QString m_choice;
    QLocale m_locale;
    QFileSystemWatcher m_watcher;
    QTimer m_settle;
};
