// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "printjobs.h"

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QPointer>
#include <QThreadPool>

#include <cups/cups.h>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcPrint, "org.ticktock.timepiece.printing", QtInfoMsg)

namespace Printing
{
QString stateText(int state)
{
    switch (state) {
    case IPP_JSTATE_PENDING:
        return u"Waiting"_s;
    case IPP_JSTATE_HELD:
        return u"Held"_s;
    case IPP_JSTATE_PROCESSING:
        return u"Printing"_s;
    case IPP_JSTATE_STOPPED:
        return u"Stopped"_s;
    default:
        return {};
    }
}
}

PrintJobs::PrintJobs(QObject *parent)
    : QObject(parent)
{
    m_poll.setSingleShot(true);
    connect(&m_poll, &QTimer::timeout, this, &PrintJobs::refresh);
    refresh();
}

void PrintJobs::refresh()
{
    if (m_reading) {
        return;
    }
    m_reading = true;
    const QPointer<PrintJobs> self(this);
    QThreadPool::globalInstance()->start([self] {
        cups_job_t *jobs = nullptr;
        // This person's active jobs only (myjobs = 1).
        const int n = cupsGetJobs2(CUPS_HTTP_DEFAULT, &jobs, nullptr, 1, CUPS_WHICHJOBS_ACTIVE);
        const bool ok = n >= 0 && cupsLastError() <= IPP_STATUS_OK_EVENTS_COMPLETE;
        QVariantList list;
        for (int i = 0; i < n; ++i) {
            const QString state = Printing::stateText(jobs[i].state);
            if (state.isEmpty()) {
                continue;
            }
            list << QVariantMap{{u"id"_s, jobs[i].id},
                                {u"title"_s, QString::fromUtf8(jobs[i].title)},
                                {u"printer"_s, QString::fromUtf8(jobs[i].dest)},
                                {u"state"_s, state}};
        }
        if (jobs) {
            cupsFreeJobs(n, jobs);
        }
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, ok, list] {
                if (!self) {
                    return;
                }
                self->m_reading = false;
                if (ok != self->m_available || list != self->m_jobs) {
                    self->m_available = ok;
                    self->m_jobs = list;
                    qCInfo(lcPrint) << "print jobs:" << list.size();
                    Q_EMIT self->changed();
                }
                self->m_poll.start(list.isEmpty() ? 10000 : 2000);
            },
            Qt::QueuedConnection);
    });
}

void PrintJobs::cancel(int id, const QString &printer)
{
    const QByteArray dest = printer.toUtf8();
    const QPointer<PrintJobs> self(this);
    qCInfo(lcPrint) << "cancel print job" << id;
    QThreadPool::globalInstance()->start([self, id, dest] {
        const ipp_status_t status = cupsCancelJob2(CUPS_HTTP_DEFAULT, dest.constData(), id, 0);
        if (status > IPP_STATUS_OK_EVENTS_COMPLETE) {
            qCWarning(lcPrint) << "cannot cancel job" << id << cupsLastErrorString();
        }
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self] {
            if (self) {
                self->refresh();
            }
        }, Qt::QueuedConnection);
    });
}
