// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "audiodevices.h"

#include "outputkind.h"

#include <QLoggingCategory>
#include <QTimerEvent>

#include <gio/gio.h>
#include <spa/param/route.h>
#include <spa/pod/iter.h>
#include <spa/pod/parser.h>
#include <wp/wp.h>

#include <algorithm>
#include <chrono>
#include <memory>

Q_LOGGING_CATEGORY(lcAudio, "org.ticktock.timepiece.audio", QtWarningMsg)

namespace
{
constexpr int retryMs = 2000;
constexpr guint32 noNode = G_MAXUINT32;
// A default device that WirePlumber names but that cannot be read yet: read
// again after 100 ms, doubling up to 30 s; every sixth try connects afresh (a
// new core, mixer and default-nodes API), since a node the mixer's own object
// manager failed to activate never reaches it again. A cause is logged once
// it has lasted three tries (some 700 ms): a device that comes and goes
// passes through these states for a moment.
constexpr int firstRereadMs = 100;
constexpr int maxRereadMs = 30000;
constexpr int reconnectEvery = 6;
constexpr int warnAfter = 3;
// A default output that changed node: read once more shortly after, in case
// the read caught the old node on its way out.
constexpr int confirmMs = 250;
}

#ifdef TICKTOCK_TIMEPIECE_AUDIO_FAULTS
namespace ticktock::timepiece::testing
{
// Tests only (timepiece_audiodevices_test): reads that get no volume from the
// mixer until then, as while its object manager lags; and connections whose
// mixer never gives one, as when its object manager dropped the node.
std::chrono::steady_clock::time_point audioMissedUntil;
int audioBlindConnections = 0;
} // namespace ticktock::timepiece::testing
#endif

struct AudioDevices::Private {
    AudioDevices *q = nullptr;
    WpCore *core = nullptr;
    WpObjectManager *om = nullptr;
    WpPlugin *defaults = nullptr;
    WpPlugin *mixer = nullptr;
    GCancellable *cancellable = nullptr; ///< Cancelled by disconnectFromPipeWire(): a load that ends later must not touch this.
    int loading = 2;
    bool installed = false;
    bool blind = false; // tests only (TICKTOCK_TIMEPIECE_AUDIO_FAULTS)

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
    static void onObjectAdded(WpObjectManager *, gpointer object, gpointer data)
    {
        // A card says through its routes what is plugged in.
        if (WP_IS_DEVICE(object)) {
            g_signal_connect(object, "params-changed", G_CALLBACK(onParamsChanged), data);
        }
    }
    static void onObjectRemoved(WpObjectManager *, gpointer object, gpointer data)
    {
        g_signal_handlers_disconnect_by_data(object, data);
    }
    static void onParamsChanged(WpPipewireObject *, const gchar *, gpointer data)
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
    /// WirePlumber names a default device of this kind (the "default"
    /// metadata), whether or not its node is known here yet.
    bool defaultNamed(const char *key) const
    {
        auto *metadata = static_cast<WpMetadata *>(wp_object_manager_lookup(om, WP_TYPE_METADATA, nullptr));
        if (!metadata) {
            return false;
        }
        const gchar *value = wp_metadata_find(metadata, 0, key, nullptr);
        const bool named = value && *value;
        g_object_unref(metadata);
        return named;
    }
    /// Something is plugged into this output, or nobody can tell: WirePlumber's
    /// own rule (lutils.haveAvailableRoutes), which passes over an output
    /// without it, also one picked as the default. Its card's active route for
    /// the output decides, else any route that leads to it; without a card or
    /// a route (Bluetooth, network and virtual outputs, Pro Audio) it is.
    /// (Plasma's own list hides an output whose only port is unavailable.)
    bool pluggedIn(WpPipewireObject *node) const
    {
        const gchar *deviceId = wp_pipewire_object_get_property(node, "device.id");
        const gchar *profileDevice = wp_pipewire_object_get_property(node, "card.profile.device");
        if (!deviceId || !profileDevice) {
            return true;
        }
        g_autoptr(WpPipewireObject) card = static_cast<WpPipewireObject *>(wp_object_manager_lookup(
            om, WP_TYPE_DEVICE, WP_CONSTRAINT_TYPE_G_PROPERTY, "bound-id", "=u", guint32(g_ascii_strtoull(deviceId, nullptr, 10)), nullptr));
        if (!card) {
            return true;
        }
        const int32_t wanted = int32_t(g_ascii_strtoll(profileDevice, nullptr, 10));
        bool found = false;
        for (const char *param : {"Route", "EnumRoute"}) {
            g_autoptr(WpIterator) it = wp_pipewire_object_enum_params_sync(card, param, nullptr);
            if (!it) {
                continue;
            }
            const bool active = param[0] == 'R';
            g_auto(GValue) item = G_VALUE_INIT;
            for (; wp_iterator_next(it, &item); g_value_unset(&item)) {
                const spa_pod *route = wp_spa_pod_get_spa_pod(static_cast<WpSpaPod *>(g_value_get_boxed(&item)));
                uint32_t available = SPA_PARAM_AVAILABILITY_unknown;
                int32_t device = -1;
                const spa_pod *devices = nullptr;
                if (spa_pod_parse_object(route, SPA_TYPE_OBJECT_ParamRoute, nullptr, SPA_PARAM_ROUTE_available, SPA_POD_OPT_Id(&available),
                                         SPA_PARAM_ROUTE_device, SPA_POD_OPT_Int(&device), SPA_PARAM_ROUTE_devices, SPA_POD_OPT_Pod(&devices))
                    < 0) {
                    continue;
                }
                if (active) {
                    if (device == wanted) {
                        return available != SPA_PARAM_AVAILABILITY_no;
                    }
                    continue;
                }
                if (!devices || !spa_pod_is_array(devices) || SPA_POD_ARRAY_VALUE_TYPE(devices) != SPA_TYPE_Int) {
                    continue;
                }
                const auto *ids = static_cast<const int32_t *>(SPA_POD_ARRAY_VALUES(devices));
                if (std::find(ids, ids + SPA_POD_ARRAY_N_VALUES(devices), wanted) != ids + SPA_POD_ARRAY_N_VALUES(devices)) {
                    if (available != SPA_PARAM_AVAILABILITY_no) {
                        return true;
                    }
                    found = true;
                }
            }
        }
        return !found;
    }
    bool muted(guint32 id, bool *ok) const
    {
        GVariant *v = nullptr;
        if (id != noNode) {
            g_signal_emit_by_name(mixer, "get-volume", id, &v);
        }
#ifdef TICKTOCK_TIMEPIECE_AUDIO_FAULTS
        if (v && (blind || std::chrono::steady_clock::now() < ticktock::timepiece::testing::audioMissedUntil)) {
            g_variant_unref(v);
            v = nullptr;
        }
#endif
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
    // And the cards, for what is plugged in (pluggedIn()).
    wp_object_manager_add_interest(d->om, WP_TYPE_DEVICE, WP_CONSTRAINT_TYPE_PW_PROPERTY, "media.class", "=s", "Audio/Device", nullptr);
    wp_object_manager_request_object_features(d->om, WP_TYPE_DEVICE, WP_PIPEWIRE_OBJECT_FEATURES_MINIMAL | WP_PIPEWIRE_OBJECT_FEATURE_PARAM_ROUTE);
    // And WirePlumber's "default" metadata: whether it names a default
    // device, for telling "none" from "not readable yet" (refresh()).
    wp_object_manager_add_interest(d->om, WP_TYPE_METADATA, WP_CONSTRAINT_TYPE_PW_GLOBAL_PROPERTY, "metadata.name", "=s", "default", nullptr);
    wp_object_manager_request_object_features(d->om, WP_TYPE_METADATA, WP_OBJECT_FEATURES_ALL);
#ifdef TICKTOCK_TIMEPIECE_AUDIO_FAULTS
    if (ticktock::timepiece::testing::audioBlindConnections > 0) {
        --ticktock::timepiece::testing::audioBlindConnections;
        d->blind = true;
    }
#endif
    g_signal_connect(d->om, "installed", G_CALLBACK(Private::onInstalled), d.get());
    g_signal_connect(d->om, "object-added", G_CALLBACK(Private::onObjectAdded), d.get());
    g_signal_connect(d->om, "object-removed", G_CALLBACK(Private::onObjectRemoved), d.get());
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
    if (d->om) {
        g_autoptr(WpIterator) it = wp_object_manager_new_filtered_iterator(d->om, WP_TYPE_DEVICE, nullptr);
        g_auto(GValue) item = G_VALUE_INIT;
        for (; wp_iterator_next(it, &item); g_value_unset(&item)) {
            g_signal_handlers_disconnect_by_data(g_value_get_object(&item), d.get());
        }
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
    if (event->timerId() == m_reread.timerId()) {
        m_reread.stop();
        if (!m_unreadable.isEmpty() && ++m_rereadAttempt % reconnectEvery == 0) {
            qCWarning(lcAudio).nospace() << "the default audio devices are still not readable after " << m_rereadAttempt
                                         << " tries; connecting to PipeWire afresh";
            disconnectFromPipeWire();
            connectToPipeWire();
            return;
        }
        refresh();
        return;
    }
    QObject::timerEvent(event);
}

void AudioDevices::unreadable(const QString &cause)
{
    if (cause.isEmpty()) {
        if (!m_warned.isEmpty()) {
            qCWarning(lcAudio).nospace() << "the default audio devices are readable again (after " << m_rereadAttempt << " tries)";
        }
        m_reread.stop();
        m_unreadable.clear();
        m_warned.clear();
        m_rereadAttempt = 0;
        return;
    }
    if (cause != m_unreadable) {
        qCDebug(lcAudio).noquote() << "not readable:" << cause;
        m_unreadable = cause;
    }
    // Each cause once, when it lasts, until all is readable again: a
    // warning, so the journal shows a case that does not recover by itself.
    if (m_rereadAttempt >= warnAfter && cause != m_warned) {
        qCWarning(lcAudio).noquote() << cause + QLatin1String("; trying again");
        m_warned = cause;
    }
    // Already due: events in between do not push it back.
    if (!m_reread.isActive()) {
        m_reread.start(std::min(firstRereadMs << std::min(m_rereadAttempt, 16), maxRereadMs), this);
    }
}

void AudioDevices::refresh()
{
    const bool available = d && d->installed && d->defaults && d->mixer;
    QVariantList outputs;
    bool hasOutput = false;
    bool outputMuted = false;
    bool hasInput = false;
    bool inputMuted = false;
    guint32 sink = noNode;
    if (!available) {
        m_reread.stop(); // connecting (again): its own "installed" reads it
    } else {
        sink = d->defaultNode("Audio/Sink");
        outputMuted = d->muted(sink, &hasOutput);
        const guint32 source = d->defaultNode("Audio/Source");
        inputMuted = d->muted(source, &hasInput);
        // A default named but not known yet (its node not in the default-
        // nodes API's object manager), or known with no volume (not in the
        // mixer's): neither need announce itself when it changes (WirePlumber
        // 0.5's default-nodes API signals only its metadata; the mixer only a
        // node it has), so read again until it can be read. No default is not
        // a fault.
        const auto cause = [this](guint32 id, bool read, const char *key, const char *device) {
            if (id != noNode) {
                return read ? QString() : QStringLiteral("WirePlumber's mixer has no mute for the default %1 (node %2)").arg(QLatin1String(device)).arg(id);
            }
            return d->defaultNamed(key) ? QStringLiteral("WirePlumber names a default %1, but its node is not known here").arg(QLatin1String(device)) : QString();
        };
        const QString output = cause(sink, hasOutput, "default.audio.sink", "output");
        unreadable(!output.isEmpty() ? output : cause(source, hasInput, "default.audio.source", "input"));
        if (hasOutput && sink != m_lastSink && !m_reread.isActive()) {
            // A new node for the default output: confirm it shortly, in case
            // this read caught the old one on its way out.
            m_reread.start(confirmMs, this);
        }
        m_lastSink = hasOutput ? sink : noNode;
        WpIterator *it = wp_object_manager_new_filtered_iterator(d->om, WP_TYPE_NODE, nullptr);
        GValue item = G_VALUE_INIT;
        while (wp_iterator_next(it, &item)) {
            auto *obj = WP_PIPEWIRE_OBJECT(g_value_get_object(&item));
            const auto property = [obj](const char *key) {
                return QString::fromUtf8(wp_pipewire_object_get_property(obj, key));
            };
            // The one in use is listed whatever its card says.
            const bool inUse = wp_proxy_get_bound_id(WP_PROXY(obj)) == sink;
            if (property("media.class") == QLatin1String("Audio/Sink") && (inUse || d->pluggedIn(obj))) {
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
                                       {QStringLiteral("current"), inUse}};
            }
            g_value_unset(&item);
        }
        wp_iterator_unref(it);
        std::sort(outputs.begin(), outputs.end(), [](const QVariant &a, const QVariant &b) {
            return a.toMap().value(QStringLiteral("label")).toString() < b.toMap().value(QStringLiteral("label")).toString();
        });
    }
    if (available == m_available && outputs == m_outputs && hasOutput == m_hasOutput && outputMuted == m_outputMuted && hasInput == m_hasInput
        && inputMuted == m_inputMuted) {
        return;
    }
    m_available = available;
    m_outputs = outputs;
    m_hasOutput = hasOutput;
    m_outputMuted = outputMuted;
    m_hasInput = hasInput;
    m_inputMuted = inputMuted;
    qCDebug(lcAudio) << "audio" << m_available << m_outputs << "output" << m_hasOutput << m_outputMuted << "input" << m_hasInput << m_inputMuted;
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
