// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "outputorder.h"

#include <QGuiApplication>
#include <QLoggingCategory>
#include <QtGui/qguiapplication_platform.h>

#include <wayland-client-core.h>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcOutputOrder, "org.ticktock.timepiece.outputs", QtInfoMsg)

OutputOrder::OutputOrder()
    : QWaylandClientExtensionTemplate<OutputOrder>(1)
{
    initialize();
}

OutputOrder::~OutputOrder()
{
    if (isActive()) {
        destroy();
    }
}

QScreen *OutputOrder::preferredScreen() const
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (const QString &name : m_order) {
        for (QScreen *s : screens) {
            if (s->name() == name) {
                return s;
            }
        }
    }
    return QGuiApplication::primaryScreen();
}

void OutputOrder::waitForOrder()
{
    auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!wayland || !wayland->display()) {
        return;
    }
    for (int i = 0; i < 3 && !m_received; ++i) {
        wl_display_roundtrip(wayland->display());
    }
    qCInfo(lcOutputOrder).noquote() << (isActive() ? u"Plasma's output order:"_s : u"no output order from the compositor; Qt's primary screen:"_s)
                                    << (isActive() ? m_order.join(u", ") : (QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->name() : QString()));
}

void OutputOrder::kde_output_order_v1_output(const QString &outputName)
{
    if (m_listDone) {
        m_pending.clear();
        m_listDone = false;
    }
    m_pending << outputName;
}

void OutputOrder::kde_output_order_v1_done()
{
    m_listDone = true;
    m_received = true;
    if (m_pending != m_order) {
        m_order = m_pending;
        qCInfo(lcOutputOrder).noquote() << "Plasma's output order:" << m_order.join(u", ");
        Q_EMIT orderChanged();
    }
}
