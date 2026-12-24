// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "vaults.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QLoggingCategory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcVaults, "org.ticktock.timepiece.vaults", QtInfoMsg)

namespace
{
const QString service = u"org.kde.kded6"_s;
const QString path = u"/modules/plasmavault"_s;
const QString interface = u"org.kde.plasmavault"_s;
// PlasmaVault::VaultInfo::Status
constexpr quint16 opened = 1;
constexpr quint16 opening = 4;
constexpr quint16 closing = 5;
constexpr quint16 error = 255;
}

Vaults::Vaults(QObject *parent, const QDBusConnection &bus)
    : QObject(parent)
    , m_bus(bus)
{
    for (const QString &signal : {u"vaultAdded"_s, u"vaultChanged"_s, u"vaultRemoved"_s}) {
        m_bus.connect(service, path, interface, signal, this, SLOT(read()));
    }
    read();
}

int Vaults::openCount() const
{
    int n = 0;
    for (const QVariant &v : m_vaults) {
        n += v.toMap().value(u"open"_s).toBool() ? 1 : 0;
    }
    return n;
}

void Vaults::read()
{
    const int generation = ++m_generation;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(QDBusMessage::createMethodCall(service, path, interface, u"availableDevices"_s)), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, generation](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        if (generation != m_generation) {
            return;
        }
        const QDBusMessage reply = c->reply();
        const bool ok = reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty();
        QVariantList vaults;
        if (ok) {
            // PlasmaVault::VaultInfo: (name, device, mountPoint, status,
            // message, activities, isOfflineOnly).
            const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
            arg.beginArray();
            while (!arg.atEnd()) {
                QString name;
                QString device;
                QString mountPoint;
                quint16 status = 0;
                QString message;
                QStringList activities;
                bool offline = false;
                arg.beginStructure();
                arg >> name >> device >> mountPoint >> status >> message >> activities >> offline;
                arg.endStructure();
                vaults << QVariantMap{{u"device"_s, device},
                                      {u"name"_s, name},
                                      {u"open"_s, status == opened},
                                      {u"busy"_s, status == opening || status == closing},
                                      {u"error"_s, status == error ? message : QString()}};
            }
            arg.endArray();
        }
        if (ok != m_available || vaults != m_vaults) {
            m_available = ok;
            m_vaults = vaults;
            qCInfo(lcVaults) << "vaults:" << vaults.size() << "open" << openCount();
            Q_EMIT changed();
        }
    });
}

void Vaults::call(const QString &method, const QVariantList &args)
{
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, interface, method);
    m.setArguments(args);
    m_bus.asyncCall(m);
}

void Vaults::open(const QString &device)
{
    call(u"openVault"_s, {device});
}

void Vaults::lock(const QString &device)
{
    call(u"closeVault"_s, {device});
}

void Vaults::lockAll()
{
    call(u"closeAllVaults"_s);
}

void Vaults::showInFileManager(const QString &device)
{
    call(u"openVaultInFileManager"_s, {device});
}
