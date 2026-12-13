// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Plasma's order of outputs (kde_output_order_v1, the protocol plasmashell
// places its panels by): the first is Plasma's primary. The Timepiece goes
// on the first of them Qt knows, not on Qt's primary screen, which on
// Wayland is only the first output KWin announced (the maintainer's
// workstation, 2026-12-13: Plasma's order there is DP-2, the 1.25
// ultrawide, then DP-3).

#pragma once

#include <QScreen>
#include <QStringList>
#include <QtWaylandClient/QWaylandClientExtension>

#include "qwayland-kde-output-order-v1.h"

class OutputOrder : public QWaylandClientExtensionTemplate<OutputOrder>, public QtWayland::kde_output_order_v1
{
    Q_OBJECT

public:
    OutputOrder();
    ~OutputOrder() override;

    /// The outputs' names, Plasma's primary first; empty without the protocol.
    QStringList order() const
    {
        return m_order;
    }
    /// The first screen in Plasma's order, else Qt's primary screen.
    QScreen *preferredScreen() const;
    /// Waits for the compositor's first list (a few round trips at most),
    /// so the first surface goes straight onto the right output.
    void waitForOrder();

Q_SIGNALS:
    void orderChanged();

protected:
    void kde_output_order_v1_output(const QString &outputName) override;
    void kde_output_order_v1_done() override;

private:
    QStringList m_order;
    QStringList m_pending;
    bool m_listDone = true;
    bool m_received = false;
};
