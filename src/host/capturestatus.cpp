// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "capturestatus.h"

#include <QLoggingCategory>
#include <QTimerEvent>

#include <wp/wp.h>

#include <algorithm>

Q_LOGGING_CATEGORY(lcCapture, "org.ticktock.timepiece.capture", QtWarningMsg)

namespace Capture
{
QString sourceKind(const QMap<QString, QString> &p)
{
    const QString api = p.value(QStringLiteral("device.api"));
    if (api == QLatin1String("v4l2") || api == QLatin1String("libcamera") || p.value(QStringLiteral("media.role")) == QLatin1String("Camera")) {
        return QStringLiteral("camera");
    }
    return QStringLiteral("screen");
}

Users users(const QList<Stream> &streams, const QList<QPair<quint32, quint32>> &links, const QHash<quint32, QMap<QString, QString>> &sources)
{
    Users out;
    for (const Stream &s : streams) {
        if (!s.running) {
            continue;
        }
        for (const auto &[from, to] : links) {
            if (to != s.id || !sources.contains(from)) {
                continue;
            }
            QStringList &list = sourceKind(sources.value(from)) == QLatin1String("camera") ? out.camera : out.screen;
            if (!list.contains(s.app)) {
                list << s.app;
            }
        }
    }
    std::sort(out.camera.begin(), out.camera.end());
    std::sort(out.screen.begin(), out.screen.end());
    return out;
}
}

namespace
{
constexpr int retryMs = 2000;

QMap<QString, QString> properties(WpPipewireObject *obj)
{
    QMap<QString, QString> out;
    WpProperties *props = wp_pipewire_object_get_properties(obj);
    if (!props) {
        return out;
    }
    WpIterator *it = wp_properties_new_iterator(props);
    GValue item = G_VALUE_INIT;
    while (wp_iterator_next(it, &item)) {
        auto *p = static_cast<WpPropertiesItem *>(g_value_get_boxed(&item));
        out.insert(QString::fromUtf8(wp_properties_item_get_key(p)), QString::fromUtf8(wp_properties_item_get_value(p)));
        g_value_unset(&item);
    }
    wp_iterator_unref(it);
    wp_properties_unref(props);
    return out;
}
}

struct CaptureStatus::Private {
    CaptureStatus *q = nullptr;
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
        if (WP_IS_NODE(object)) {
            g_signal_connect(object, "state-changed", G_CALLBACK(onStateChanged), data);
        }
    }
    static void onDisconnected(WpCore *, gpointer data)
    {
        auto *self = static_cast<Private *>(data);
        QMetaObject::invokeMethod(self->q, [q = self->q] {
            q->disconnectFromPipeWire();
            q->refresh();
            q->m_retry.start(retryMs, q);
        }, Qt::QueuedConnection);
    }

    template<typename F>
    void forEach(F f) const
    {
        WpIterator *it = wp_object_manager_new_iterator(om);
        GValue item = G_VALUE_INIT;
        while (wp_iterator_next(it, &item)) {
            f(static_cast<GObject *>(g_value_get_object(&item)));
            g_value_unset(&item);
        }
        wp_iterator_unref(it);
    }
};

CaptureStatus::CaptureStatus(QObject *parent)
    : QObject(parent)
{
    static const bool initialised = [] {
        // As the microphone's: GLib's log writer is set by tick-tock-controls.
        wp_init(static_cast<WpInitFlags>(WP_INIT_ALL & ~WP_INIT_SET_GLIB_LOG));
        return true;
    }();
    (void)initialised;
    connectToPipeWire();
}

CaptureStatus::~CaptureStatus()
{
    disconnectFromPipeWire();
}

void CaptureStatus::connectToPipeWire()
{
    d = std::make_unique<Private>();
    d->q = this;
    d->core = wp_core_new(nullptr, nullptr, nullptr);
    d->om = wp_object_manager_new();
    // Apps' video capture streams, the video sources and the links between.
    wp_object_manager_add_interest(d->om, WP_TYPE_NODE, WP_CONSTRAINT_TYPE_PW_PROPERTY, "media.class", "=s", "Stream/Input/Video", nullptr);
    wp_object_manager_add_interest(d->om, WP_TYPE_NODE, WP_CONSTRAINT_TYPE_PW_PROPERTY, "media.class", "=s", "Video/Source", nullptr);
    wp_object_manager_add_interest(d->om, WP_TYPE_LINK, nullptr);
    wp_object_manager_request_object_features(d->om, WP_TYPE_NODE, WP_PIPEWIRE_OBJECT_FEATURES_MINIMAL);
    wp_object_manager_request_object_features(d->om, WP_TYPE_LINK, WP_PIPEWIRE_OBJECT_FEATURES_MINIMAL);
    g_signal_connect(d->om, "installed", G_CALLBACK(Private::onInstalled), d.get());
    g_signal_connect(d->om, "objects-changed", G_CALLBACK(Private::onObjectsChanged), d.get());
    g_signal_connect(d->om, "object-added", G_CALLBACK(Private::onObjectAdded), d.get());
    g_signal_connect(d->core, "disconnected", G_CALLBACK(Private::onDisconnected), d.get());
    if (!wp_core_connect(d->core)) {
        m_retry.start(retryMs, this);
        return;
    }
    wp_core_install_object_manager(d->core, d->om);
}

void CaptureStatus::disconnectFromPipeWire()
{
    if (!d) {
        return;
    }
    if (d->om) {
        d->forEach([this](GObject *o) {
            g_signal_handlers_disconnect_by_data(o, d.get());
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

void CaptureStatus::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == m_retry.timerId()) {
        m_retry.stop();
        disconnectFromPipeWire();
        connectToPipeWire();
        return;
    }
    QObject::timerEvent(event);
}

void CaptureStatus::refresh()
{
    const bool available = d && d->installed;
    Capture::Users users;
    if (available) {
        QList<Capture::Stream> streams;
        QList<QPair<quint32, quint32>> links;
        QHash<quint32, QMap<QString, QString>> sources;
        d->forEach([&](GObject *o) {
            if (WP_IS_LINK(o)) {
                guint32 outNode = 0;
                guint32 outPort = 0;
                guint32 inNode = 0;
                guint32 inPort = 0;
                wp_link_get_linked_object_ids(WP_LINK(o), &outNode, &outPort, &inNode, &inPort);
                links.append({outNode, inNode});
                return;
            }
            auto *obj = WP_PIPEWIRE_OBJECT(o);
            const QMap<QString, QString> p = properties(obj);
            const quint32 id = wp_proxy_get_bound_id(WP_PROXY(o));
            if (p.value(QStringLiteral("media.class")) == QLatin1String("Video/Source")) {
                sources.insert(id, p);
                return;
            }
            Capture::Stream s;
            s.id = id;
            s.app = p.value(QStringLiteral("application.name"), p.value(QStringLiteral("node.name")));
            s.running = wp_node_get_state(WP_NODE(o), nullptr) == WP_NODE_STATE_RUNNING;
            streams << s;
        });
        users = Capture::users(streams, links, sources);
    }
    if (available == m_available && users.camera == m_users.camera && users.screen == m_users.screen) {
        return;
    }
    qCDebug(lcCapture) << "camera" << users.camera << "screen" << users.screen << (available ? "" : "(no PipeWire)");
    m_available = available;
    m_users = users;
    Q_EMIT changed();
}
