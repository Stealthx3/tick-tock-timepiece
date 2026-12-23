// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Plasma Vaults, for the vault glyph and its pie (missing tools 18, the
// maintainer approved 2026-12-22): its kded module (org.kde.kded6
// /modules/plasmavault, org.kde.plasmavault), the one Plasma's Vaults applet
// reads. Unlocking asks for the password in the module's own dialog.

#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QVariantList>

class Vaults : public QObject
{
    Q_OBJECT
    /// The module answered.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// The vaults: a list of { device, name, open, busy, error }.
    Q_PROPERTY(QVariantList vaults READ vaults NOTIFY changed)
    /// How many are open.
    Q_PROPERTY(int openCount READ openCount NOTIFY changed)

public:
    explicit Vaults(QObject *parent = nullptr, const QDBusConnection &bus = QDBusConnection::sessionBus());

    bool available() const
    {
        return m_available;
    }
    QVariantList vaults() const
    {
        return m_vaults;
    }
    int openCount() const;

    Q_INVOKABLE void open(const QString &device);
    Q_INVOKABLE void lock(const QString &device);
    Q_INVOKABLE void lockAll();
    Q_INVOKABLE void showInFileManager(const QString &device);

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void read();

private:
    void call(const QString &method, const QVariantList &args = {});
    QDBusConnection m_bus;
    bool m_available = false;
    QVariantList m_vaults;
    int m_generation = 0;
};
