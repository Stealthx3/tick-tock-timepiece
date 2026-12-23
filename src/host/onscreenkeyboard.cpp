// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "onscreenkeyboard.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QLoggingCategory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcKeyboard, "org.ticktock.timepiece.onscreenkeyboard", QtInfoMsg)

namespace
{
const QString service = u"org.kde.KWin"_s;
const QString keyboardPath = u"/VirtualKeyboard"_s;
const QString keyboardInterface = u"org.kde.kwin.VirtualKeyboard"_s;
const QString kwinPath = u"/org/kde/KWin"_s;
const QString tabletInterface = u"org.kde.KWin.TabletModeManager"_s;
const QString properties = u"org.freedesktop.DBus.Properties"_s;
}

OnScreenKeyboard::OnScreenKeyboard(QObject *parent, const QDBusConnection &bus)
    : QObject(parent)
    , m_bus(bus)
{
    auto *watcher = new QDBusServiceWatcher(service, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &OnScreenKeyboard::read);
    for (const QString &signal : {u"availableChanged"_s, u"activeChanged"_s, u"visibleChanged"_s, u"modeChanged"_s, u"activeClientSupportsTextInputChanged"_s}) {
        m_bus.connect(service, keyboardPath, keyboardInterface, signal, this, SLOT(read()));
    }
    m_bus.connect(service, kwinPath, tabletInterface, u"tabletModeChanged"_s, this, SLOT(onTabletMode(bool)));
    read();
}

void OnScreenKeyboard::read()
{
    const int generation = ++m_generation;
    QDBusMessage all = QDBusMessage::createMethodCall(service, keyboardPath, properties, u"GetAll"_s);
    all << keyboardInterface;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(all), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, generation](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        if (generation != m_generation) {
            return;
        }
        const QDBusPendingReply<QVariantMap> reply = *c;
        const QVariantMap p = reply.isValid() ? reply.value() : QVariantMap();
        const bool available = p.value(u"available"_s).toBool();
        const bool visible = p.value(u"visible"_s).toBool();
        const bool textInput = p.value(u"activeClientSupportsTextInput"_s).toBool();
        const int mode = p.value(u"mode"_s, 1).toInt();
        if (available != m_available || visible != m_visible || textInput != m_textInput || mode != m_mode) {
            m_available = available;
            m_visible = visible;
            m_textInput = textInput;
            m_mode = mode;
            qCInfo(lcKeyboard) << "on-screen keyboard: available" << available << "visible" << visible << "mode" << mode;
            Q_EMIT changed();
        }
    });
    QDBusMessage tablet = QDBusMessage::createMethodCall(service, kwinPath, properties, u"Get"_s);
    tablet << tabletInterface << u"tabletMode"_s;
    auto *t = new QDBusPendingCallWatcher(m_bus.asyncCall(tablet), this);
    connect(t, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *c;
        onTabletMode(reply.isValid() && reply.value().variant().toBool());
    });
}

void OnScreenKeyboard::onTabletMode(bool on)
{
    if (on != m_tabletMode) {
        m_tabletMode = on;
        Q_EMIT changed();
    }
}

void OnScreenKeyboard::set(const QString &name, const QVariant &value)
{
    QDBusMessage call = QDBusMessage::createMethodCall(service, keyboardPath, properties, u"Set"_s);
    call << keyboardInterface << name << QVariant::fromValue(QDBusVariant(value));
    m_bus.asyncCall(call);
}

void OnScreenKeyboard::show()
{
    if (m_textInput) {
        set(u"active"_s, true);
    } else {
        // The app takes no input method: a plain keyboard, as Plasma's applet does.
        m_bus.asyncCall(QDBusMessage::createMethodCall(service, keyboardPath, keyboardInterface, u"forceActivate"_s));
    }
}

void OnScreenKeyboard::hide()
{
    set(u"active"_s, false);
}

void OnScreenKeyboard::setMode(int mode)
{
    if (mode >= 0 && mode <= 2) {
        set(u"mode"_s, mode);
    }
}
