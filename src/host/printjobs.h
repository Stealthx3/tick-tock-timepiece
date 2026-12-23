// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// This person's print jobs waiting or printing, for the printer glyph and
// its pie (missing tools 17, the maintainer approved 2026-12-22): CUPS,
// through libcups, as Plasma's printer applet reads it. Only one's own
// jobs; read off the GUI thread, every 2 s while there are jobs and every
// 10 s otherwise, so a slow or missing cupsd never holds the Timepiece up.

#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>

namespace Printing
{
/// A job's state in a word, from CUPS's ipp_jstate_t: "Waiting", "Held",
/// "Printing", "Stopped"; "" for a job no longer active.
QString stateText(int ippJobState);
}

class PrintJobs : public QObject
{
    Q_OBJECT
    /// CUPS answered.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// The active jobs, oldest first: a list of { id, title, printer, state }.
    Q_PROPERTY(QVariantList jobs READ jobs NOTIFY changed)

public:
    explicit PrintJobs(QObject *parent = nullptr);

    bool available() const
    {
        return m_available;
    }
    QVariantList jobs() const
    {
        return m_jobs;
    }

    /// Cancels the job `id` on `printer`, off the GUI thread.
    Q_INVOKABLE void cancel(int id, const QString &printer);
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private:
    QTimer m_poll;
    bool m_reading = false;
    bool m_available = false;
    QVariantList m_jobs;
};
