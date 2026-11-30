// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "microphonestatus.h"

#include <QLoggingCategory>
#include <QTimerEvent>

#include <wp/wp.h>

#include <algorithm>

Q_LOGGING_CATEGORY(lcMicrophone, "org.ticktock.timepiece.microphone", QtWarningMsg)

namespace
{
constexpr int retryMs = 2000;
}

struct MicrophoneStatus::Private {
    MicrophoneStatus *q = nullptr;
    WpCore *core = nullptr;
    WpObjectManager *om = nullptr;
    bool installed = false;

    static void onInstalled(WpObjectManager *, gpointer data)
    {
        auto *self = static_cast<Private *>(data);
        self->installed = true;
        self->q->refresh();
    }
    static void onObjectsChanged(WpObjectManager *, gpointer data)
    {
        static_cast<Private *>(data)->q->refresh();
    }
    static void onStateChanged(WpNode *, WpNodeState, WpNodeState, gpointer data)
    {
        static_cast<Private *>(data)->q->refresh();
    }
    static void onObjectAdded(WpObjectManager *, gpointer object, gpointer data)
    {
        g_signal_connect(object, "state-changed", G_CALLBACK(onStateChanged), data);
    }
    static void onDisconnected(WpCore *, gpointer data)
    {
        auto *self = static_cast<Private *>(data);
        qCDebug(lcMicrophone) << "PipeWire went away";
        QMetaObject::invokeMethod(self->q, [q = self->q] {
            q->disconnectFromPipeWire();
            q->refresh();
            q->m_retry.start(retryMs, q);
        }, Qt::QueuedConnection);
    }

    template<typename F>
    void forEachStream(F f) const
    {
        WpIterator *it = wp_object_manager_new_iterator(om);
        GValue item = G_VALUE_INIT;
        while (wp_iterator_next(it, &item)) {
            f(static_cast<WpNode *>(g_value_get_object(&item)));
            g_value_unset(&item);
        }
        wp_iterator_unref(it);
    }
};

MicrophoneStatus::MicrophoneStatus(QObject *parent)
    : QObject(parent)
{
    static const bool initialised = [] {
        // Not WP_INIT_SET_GLIB_LOG: tick-tock-controls' OutputVolume, in the
        // same process, calls wp_init(WP_INIT_ALL), and GLib aborts when its
        // log writer is set twice.
        wp_init(static_cast<WpInitFlags>(WP_INIT_ALL & ~WP_INIT_SET_GLIB_LOG));
        return true;
    }();
    (void)initialised;
    connectToPipeWire();
}

MicrophoneStatus::~MicrophoneStatus()
{
    disconnectFromPipeWire();
}

void MicrophoneStatus::connectToPipeWire()
{
    d = std::make_unique<Private>();
    d->q = this;
    // GLib's default main context is the one Qt's event loop runs on Linux.
    d->core = wp_core_new(nullptr, nullptr, nullptr);
    d->om = wp_object_manager_new();
    wp_object_manager_add_interest(d->om, WP_TYPE_NODE, WP_CONSTRAINT_TYPE_PW_PROPERTY, "media.class", "=s", "Stream/Input/Audio", nullptr);
    wp_object_manager_request_object_features(d->om, WP_TYPE_NODE, WP_PIPEWIRE_OBJECT_FEATURES_MINIMAL);
    g_signal_connect(d->om, "installed", G_CALLBACK(Private::onInstalled), d.get());
    g_signal_connect(d->om, "objects-changed", G_CALLBACK(Private::onObjectsChanged), d.get());
    g_signal_connect(d->om, "object-added", G_CALLBACK(Private::onObjectAdded), d.get());
    g_signal_connect(d->core, "disconnected", G_CALLBACK(Private::onDisconnected), d.get());
    if (!wp_core_connect(d->core)) {
        qCDebug(lcMicrophone) << "no PipeWire to connect to; retrying";
        m_retry.start(retryMs, this);
        return;
    }
    wp_core_install_object_manager(d->core, d->om);
}

void MicrophoneStatus::disconnectFromPipeWire()
{
    if (!d) {
        return;
    }
    if (d->om) {
        d->forEachStream([this](WpNode *node) {
            g_signal_handlers_disconnect_by_data(node, d.get());
        });
        g_signal_handlers_disconnect_by_data(d->om, d.get());
        g_clear_object(&d->om);
    }
    if (d->core) {
        g_signal_handlers_disconnect_by_data(d->core, d.get());
        wp_core_disconnect(d->core);
        g_clear_object(&d->core);
    }
    d.reset();
}

void MicrophoneStatus::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == m_retry.timerId()) {
        m_retry.stop();
        disconnectFromPipeWire();
        connectToPipeWire();
        return;
    }
    QObject::timerEvent(event);
}

void MicrophoneStatus::refresh()
{
    const bool available = d && d->installed;
    QStringList apps;
    if (available) {
        d->forEachStream([&apps](WpNode *node) {
            if (wp_node_get_state(node, nullptr) != WP_NODE_STATE_RUNNING) {
                return;
            }
            auto *obj = WP_PIPEWIRE_OBJECT(node);
            if (const gchar *monitor = wp_pipewire_object_get_property(obj, "stream.monitor"); monitor && g_strcmp0(monitor, "true") == 0) {
                return;
            }
            QString name;
            for (const char *key : {"application.name", "node.name"}) {
                if (const gchar *s = wp_pipewire_object_get_property(obj, key); s && *s) {
                    name = QString::fromUtf8(s);
                    break;
                }
            }
            if (!apps.contains(name)) {
                apps << name;
            }
        });
        std::sort(apps.begin(), apps.end());
    }
    if (available == m_available && apps == m_apps) {
        return;
    }
    qCDebug(lcMicrophone) << "microphone" << (available ? "" : "(no PipeWire)") << apps;
    m_available = available;
    m_apps = apps;
    Q_EMIT changed();
}
