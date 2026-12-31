// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "onscreenkeyboard.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QTimer>
#include <QWindow>

#include <memory>
#include <utility>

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
/// KWin's own interface, for its version (supportInformation()).
const QString kwinObject = u"/KWin"_s;
const QString kwinInterface = u"org.kde.KWin"_s;
/// How long a setting turned on for Show may wait for the keyboard to come
/// up before it is put back (KWin 6.6 starts the keyboard's program then).
constexpr int neverShownMs = 10000;
}

void afterKeyboardLeft(QObject *context, std::function<void()> run, int timeoutMs)
{
    if (!context || !run) {
        return;
    }
    if (!qGuiApp || !QGuiApplication::focusWindow()) {
        run();
        return;
    }
    // Owned by the context: gone with it, and with it the connection and the
    // timer. The first of the two runs it; the other finds it taken.
    auto *waiter = new QObject(context);
    auto pending = std::make_shared<std::function<void()>>(std::move(run));
    const auto fire = [waiter, pending] {
        if (!*pending) {
            return;
        }
        const std::function<void()> chosen = std::exchange(*pending, nullptr);
        waiter->deleteLater();
        chosen();
    };
    QObject::connect(qGuiApp, &QGuiApplication::focusWindowChanged, waiter, [fire](QWindow *window) {
        if (!window) {
            fire();
        }
    });
    QTimer::singleShot(timeoutMs, waiter, fire);
}

bool forceActivateShowsAlways(const QString &supportInformation)
{
    static const QRegularExpression version(u"^KWin version: (\\d+)\\.(\\d+)(?:\\.(\\d+))?"_s, QRegularExpression::MultilineOption);
    const QRegularExpressionMatch m = version.match(supportInformation);
    if (!m.hasMatch()) {
        return false;
    }
    const int major = m.captured(1).toInt(), minor = m.captured(2).toInt(), patch = m.captured(3).toInt();
    // KWin commit ebb2ab8d02: in 6.8.0, and its betas (6.7.90 and up).
    return major > 6 || (major == 6 && (minor > 7 || (minor == 7 && patch >= 90)));
}

OnScreenKeyboard::OnScreenKeyboard(QObject *parent, const QDBusConnection &bus)
    : QObject(parent)
    , m_bus(bus)
{
    auto *watcher = new QDBusServiceWatcher(service, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &OnScreenKeyboard::read);
    for (const QString &signal : {u"availableChanged"_s, u"activeChanged"_s, u"visibleChanged"_s, u"modeChanged"_s, u"enabledChanged"_s,
                                u"activeClientSupportsTextInputChanged"_s}) {
        m_bus.connect(service, keyboardPath, keyboardInterface, signal, this, SLOT(read()));
    }
    m_bus.connect(service, kwinPath, tabletInterface, u"tabletModeChanged"_s, this, SLOT(onTabletMode(bool)));
    // Another KWin (a restart, an update): ask its version again.
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
        m_versionAsked = false;
        m_forceShowsAlways = false;
    });
    m_neverShown = new QTimer(this);
    m_neverShown->setSingleShot(true);
    m_neverShown->setInterval(neverShownMs);
    connect(m_neverShown, &QTimer::timeout, this, [this] {
        if (!m_restoreName.isEmpty() && !m_shownSinceChange) {
            qCInfo(lcKeyboard) << "on-screen keyboard: did not come up; putting" << m_restoreName << "back";
            putBack();
        }
    });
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
        m_hasMode = p.contains(u"mode"_s);
        m_kwinMode = p.value(u"mode"_s, 1).toInt();
        m_enabled = p.value(u"enabled"_s, true).toBool();
        if (m_hasMode && !m_versionAsked && p.contains(u"available"_s)) {
            askVersion();
        }
        // What Show changed for a moment: someone else changed it since (the
        // pie's own choice goes through setMode(), tick-tock-input's watcher,
        // System Settings): theirs, nothing to put back. Shown and hidden
        // again: put back.
        if (m_restoreName == u"mode"_s && m_kwinMode != 2) {
            m_restoreName.clear();
        } else if (m_restoreName == u"enabled"_s && !m_enabled) {
            m_restoreName.clear();
        }
        if (!m_restoreName.isEmpty()) {
            if (visible) {
                m_shownSinceChange = true;
                m_neverShown->stop();
            } else if (m_shownSinceChange) {
                putBack();
            }
        }
        if (m_restoreName.isEmpty()) {
            m_neverShown->stop();
        }
        const int shownMode = mode();
        if (available != m_available || visible != m_visible || shownMode != m_shownMode) {
            m_available = available;
            m_visible = visible;
            m_shownMode = shownMode;
            qCInfo(lcKeyboard) << "on-screen keyboard: available" << available << "visible" << visible << "mode" << shownMode;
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
    // A read already on its way may answer from before the change: read
    // again behind it (the same connection keeps the order).
    read();
}

int OnScreenKeyboard::mode() const
{
    // While Show has KWin in mode 2 for a moment, the person's own choice.
    return m_restoreName == u"mode"_s ? m_restoreValue.toInt() : m_kwinMode;
}

void OnScreenKeyboard::askVersion()
{
    m_versionAsked = true;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(QDBusMessage::createMethodCall(service, kwinObject, kwinInterface, u"supportInformation"_s)), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusPendingReply<QString> reply = *c;
        m_forceShowsAlways = reply.isValid() && forceActivateShowsAlways(reply.value());
        qCInfo(lcKeyboard) << "on-screen keyboard: forceActivate() shows it whatever the mode:" << m_forceShowsAlways;
    });
}

void OnScreenKeyboard::changeForAMoment(const QString &name, const QVariant &value, const QVariant &before)
{
    set(name, value);
    if (m_restoreName.isEmpty()) { // changed by an earlier Show still up: keep what to put back
        m_restoreName = name;
        m_restoreValue = before;
    }
    m_shownSinceChange = false;
    m_neverShown->start();
}

void OnScreenKeyboard::putBack()
{
    const QString name = std::exchange(m_restoreName, QString());
    m_shownSinceChange = false;
    m_neverShown->stop();
    if (name == u"mode"_s) {
        m_kwinMode = m_restoreValue.toInt(); // as it will read back
    } else if (name == u"enabled"_s) {
        m_enabled = m_restoreValue.toBool();
    }
    if (!name.isEmpty()) {
        set(name, m_restoreValue);
    }
}

void OnScreenKeyboard::show()
{
    // The pie has the keyboard while it is open (the key catcher), and KWin
    // shows the keyboard for the window with the keyboard focus as it is
    // asked, dropping the request when the focus moves on
    // (InputMethod::setTrackedWindow()): so once the app has it back.
    afterKeyboardLeft(this, [this] {
        bringUp();
    });
}

void OnScreenKeyboard::bringUp()
{
    // The same connection keeps the order: KWin has the change before
    // forceActivate().
    if (!m_hasMode && !m_enabled) {
        // KWin 6.6 runs the keyboard only while `enabled` is on, and
        // tick-tock-input's watcher turns it off with a hardware keyboard.
        changeForAMoment(u"enabled"_s, true, false);
        m_enabled = true;
    } else if (m_hasMode && !m_forceShowsAlways && m_kwinMode != 2) {
        // KWin 6.7 lets forceActivate() show the panel only where it would
        // come by itself (shouldShowOnActive()): mode 2 passes after a mouse
        // or controller press. 6.8 shows it anyway: nothing is written there.
        changeForAMoment(u"mode"_s, 2, m_restoreName == u"mode"_s ? m_restoreValue : QVariant(m_kwinMode));
        m_kwinMode = 2;
    }
    // In a text field it comes up there; in an app that takes no input
    // method, as a plain keyboard (Plasma's applet and lock screen do the same).
    m_bus.asyncCall(QDBusMessage::createMethodCall(service, keyboardPath, keyboardInterface, u"forceActivate"_s));
}

void OnScreenKeyboard::hide()
{
    set(u"active"_s, false);
}

void OnScreenKeyboard::setMode(int mode)
{
    if (mode >= 0 && mode <= 2) {
        // The person's choice, also while Show has KWin in mode 2 for a
        // moment: it stands, and nothing is put back over it.
        if (m_restoreName == u"mode"_s) {
            m_restoreName.clear();
            m_neverShown->stop();
        }
        m_kwinMode = mode;
        set(u"mode"_s, mode);
    }
}
