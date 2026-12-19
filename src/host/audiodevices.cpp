// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "audiodevices.h"

#include "outputkind.h"

#include <QLoggingCategory>
#include <QTimerEvent>

#include <gio/gio.h>
#include <wp/wp.h>

#include <algorithm>
#include <memory>

Q_LOGGING_CATEGORY(lcAudio, "org.ticktock.timepiece.audio", QtWarningMsg)

namespace
{
constexpr int retryMs = 2000;
constexpr guint32 noNode = G_MAXUINT32;
}

struct AudioDevices::Private {
    AudioDevices *q = nullptr;
    WpCore *core = nullptr;
    WpObjectManager *om = nullptr;
    WpPlugin *defaults = nullptr;
    WpPlugin *mixer = nullptr;
    GCancellable *cancellable = nullptr; ///< Cancelled by disconnectFromPipeWire(): a load that ends later must not touch this.
    int loading = 2;
    bool installed = false;

    /// What a module-load callback gets in place of `Private *`, which may be
    /// gone by then. It owns a reference of the cancellable, and is deleted
    /// by the callback (GTask always calls back, also when cancelled).
    struct LoadContext {
        Private *self;
        GCancellable *cancellable;
    };

    static void onChanged(gpointer, gpointer data)
    {
        static_cast<Private *>(data)->q->refresh();
    }
    static void onMixerChanged(WpPlugin *, guint, gpointer data)
    {
        static_cast<Private *>(data)->q->refresh();
    }
    static void onInstalled(WpObjectManager *, gpointer data)
    {
        auto *self = static_cast<Private *>(data);
        self->installed = true;
        self->q->refresh();
    }
    static void onLoaded(GObject *object, GAsyncResult *result, gpointer data)
    {
        // `Private` may be gone with a disconnect, and a cancelled or an
        // already finished load still calls back: look at it only when the
        // cancellable says nothing was disconnected since.
        std::unique_ptr<LoadContext> context(static_cast<LoadContext *>(data));
        const bool cancelled = g_cancellable_is_cancelled(context->cancellable);
        Private *const self = context->self;
        g_clear_object(&context->cancellable);
        GError *error = nullptr;
        const bool loaded = wp_core_load_component_finish(WP_CORE(object), result, &error);
        if (cancelled || (error && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))) {
            g_clear_error(&error);
            return;
        }
        if (!loaded) {
            qCWarning(lcAudio) << "cannot load a WirePlumber module:" << (error ? error->message : "");
            g_clear_error(&error);
            return;
        }
        if (--self->loading > 0) {
            return;
        }
        self->defaults = wp_plugin_find(self->core, "default-nodes-api");
        self->mixer = wp_plugin_find(self->core, "mixer-api");
        if (!self->defaults || !self->mixer) {
            return;
        }
        g_object_set(self->mixer, "scale", 1 /* cubic, as volume sliders */, nullptr);
        for (WpPlugin *plugin : {self->defaults, self->mixer}) {
            wp_object_activate(WP_OBJECT(plugin), WP_PLUGIN_FEATURE_ENABLED, nullptr, nullptr, nullptr);
        }
        g_signal_connect(self->defaults, "changed", G_CALLBACK(onChanged), self);
        g_signal_connect(self->mixer, "changed", G_CALLBACK(onMixerChanged), self);
        wp_core_install_object_manager(self->core, self->om);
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

    guint32 defaultNode(const char *mediaClass) const
    {
        guint32 id = noNode;
        g_signal_emit_by_name(defaults, "get-default-node", mediaClass, &id);
        return id;
    }
    bool muted(guint32 id, bool *ok) const
    {
        GVariant *v = nullptr;
        if (id != noNode) {
            g_signal_emit_by_name(mixer, "get-volume", id, &v);
        }
        gboolean mute = FALSE;
        *ok = v != nullptr;
        if (v) {
            g_variant_lookup(v, "mute", "b", &mute);
            g_variant_unref(v);
        }
        return mute;
    }
};

AudioDevices::AudioDevices(QObject *parent)
    : QObject(parent)
{
    static const bool initialised = [] {
        // As MicrophoneStatus: GLib aborts when its log writer is set twice.
        wp_init(static_cast<WpInitFlags>(WP_INIT_ALL & ~WP_INIT_SET_GLIB_LOG));
        return true;
    }();
    (void)initialised;
    connectToPipeWire();
}

AudioDevices::~AudioDevices()
{
    disconnectFromPipeWire();
}

void AudioDevices::connectToPipeWire()
{
    d = std::make_unique<Private>();
    d->q = this;
    d->core = wp_core_new(nullptr, nullptr, nullptr);
    d->om = wp_object_manager_new();
    for (const char *mediaClass : {"Audio/Sink", "Audio/Source"}) {
        wp_object_manager_add_interest(d->om, WP_TYPE_NODE, WP_CONSTRAINT_TYPE_PW_PROPERTY, "media.class", "=s", mediaClass, nullptr);
    }
    wp_object_manager_request_object_features(d->om, WP_TYPE_GLOBAL_PROXY, WP_PIPEWIRE_OBJECT_FEATURES_MINIMAL);
    g_signal_connect(d->om, "installed", G_CALLBACK(Private::onInstalled), d.get());
    g_signal_connect(d->om, "objects-changed", G_CALLBACK(Private::onChanged), d.get());
    g_signal_connect(d->core, "disconnected", G_CALLBACK(Private::onDisconnected), d.get());
    d->cancellable = g_cancellable_new();
    for (const char *module : {"libwireplumber-module-default-nodes-api", "libwireplumber-module-mixer-api"}) {
        auto *context = new Private::LoadContext{d.get(), G_CANCELLABLE(g_object_ref(d->cancellable))};
        wp_core_load_component(d->core, module, "module", nullptr, nullptr, d->cancellable, Private::onLoaded, context);
    }
    if (!wp_core_connect(d->core)) {
        m_retry.start(retryMs, this);
    }
}

void AudioDevices::disconnectFromPipeWire()
{
    if (!d) {
        return;
    }
    // Loads still on their way end in onLoaded() with this set; they leave `d` alone.
    if (d->cancellable) {
        g_cancellable_cancel(d->cancellable);
        g_clear_object(&d->cancellable);
    }
    for (gpointer object : {gpointer(d->mixer), gpointer(d->defaults), gpointer(d->om), gpointer(d->core)}) {
        if (object) {
            g_signal_handlers_disconnect_by_data(object, d.get());
        }
    }
    g_clear_object(&d->mixer);
    g_clear_object(&d->defaults);
    g_clear_object(&d->om);
    if (d->core) {
        wp_core_disconnect(d->core);
        g_clear_object(&d->core);
    }
    d.reset();
}

void AudioDevices::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == m_retry.timerId()) {
        m_retry.stop();
        disconnectFromPipeWire();
        connectToPipeWire();
        return;
    }
    QObject::timerEvent(event);
}

void AudioDevices::refresh()
{
    const bool available = d && d->installed && d->defaults && d->mixer;
    QVariantList outputs;
    bool outputMuted = false;
    bool hasInput = false;
    bool inputMuted = false;
    if (available) {
        const guint32 sink = d->defaultNode("Audio/Sink");
        bool ok = false;
        outputMuted = d->muted(sink, &ok);
        inputMuted = d->muted(d->defaultNode("Audio/Source"), &hasInput);
        WpIterator *it = wp_object_manager_new_iterator(d->om);
        GValue item = G_VALUE_INIT;
        while (wp_iterator_next(it, &item)) {
            auto *obj = WP_PIPEWIRE_OBJECT(g_value_get_object(&item));
            const auto property = [obj](const char *key) {
                return QString::fromUtf8(wp_pipewire_object_get_property(obj, key));
            };
            if (property("media.class") == QLatin1String("Audio/Sink")) {
                QString label = property("node.description");
                const QString name = property("node.name");
                if (label.isEmpty()) {
                    label = name;
                }
                outputs << QVariantMap{{QStringLiteral("name"), name},
                                       {QStringLiteral("label"), label},
                                       {QStringLiteral("headphones"),
                                        ticktock::timepiece::isHeadphones(property("device.form-factor").toStdString(),
                                                                          property("device.icon-name").toStdString(), name.toStdString())},
                                       {QStringLiteral("current"), wp_proxy_get_bound_id(WP_PROXY(obj)) == sink}};
            }
            g_value_unset(&item);
        }
        wp_iterator_unref(it);
        std::sort(outputs.begin(), outputs.end(), [](const QVariant &a, const QVariant &b) {
            return a.toMap().value(QStringLiteral("label")).toString() < b.toMap().value(QStringLiteral("label")).toString();
        });
    }
    if (available == m_available && outputs == m_outputs && outputMuted == m_outputMuted && hasInput == m_hasInput && inputMuted == m_inputMuted) {
        return;
    }
    m_available = available;
    m_outputs = outputs;
    m_outputMuted = outputMuted;
    m_hasInput = hasInput;
    m_inputMuted = inputMuted;
    qCDebug(lcAudio) << "audio" << m_available << m_outputs << "muted" << m_outputMuted << "input" << m_hasInput << m_inputMuted;
    Q_EMIT changed();
}

void AudioDevices::setOutput(const QString &name)
{
    if (!m_available) {
        return;
    }
    gboolean ok = FALSE;
    g_signal_emit_by_name(d->defaults, "set-default-configured-node-name", "Audio/Sink", name.toUtf8().constData(), &ok);
    if (!ok) {
        qCWarning(lcAudio) << "cannot make" << name << "the default output";
    }
}

void AudioDevices::setMuted(const char *mediaClass, bool muted)
{
    if (!m_available) {
        return;
    }
    const guint32 id = d->defaultNode(mediaClass);
    if (id == noNode) {
        return;
    }
    GVariantBuilder b = G_VARIANT_BUILDER_INIT(G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&b, "{sv}", "mute", g_variant_new_boolean(muted));
    gboolean ok = FALSE;
    g_signal_emit_by_name(d->mixer, "set-volume", id, g_variant_builder_end(&b), &ok);
}

void AudioDevices::setOutputMuted(bool muted)
{
    setMuted("Audio/Sink", muted);
}

void AudioDevices::setInputMuted(bool muted)
{
    setMuted("Audio/Source", muted);
}
