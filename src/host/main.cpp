// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// tick-tock-timepiece: The Timepiece on a layer-shell surface (milestone M4).
// The surface covers The Timepiece's screen on the top layer, with no
// exclusive zone (there is no panel to make room for), and takes pointer input
// only where The Timepiece is: its input region follows Timepiece.qml's
// inputRegion, and grows to the whole screen while one of its pies is open.
// Behind a fullscreen app the surface is unmapped altogether (rule 4.20).
//
// A D-Bus object (org.ticktock.Timepiece at /Timepiece) reports the state, for
// the end-to-end tests and for other components.
//
// The recall button's count and clicks belong to tick-tock-notifications: the
// host reads Waiting from org.ticktock.Notifications (and its WaitingChanged
// signal), and a click calls its ToggleRecall, a right-click its OpenHistory.
//
// PLACEHOLDERS: it shows on the primary screen only (one Timepiece per
// session; which screen it follows is an open point); the chosen slices are
// logged, not run (the home pie belongs to tick-tock-home-search).
//
// The status pie's live values (rule 4.13) are bindings: tick-tock-controls'
// OutputVolume and ScreenBrightness (QML module org.ticktock.controls.desktop,
// created here when it is installed) and statusbindings.h's Do not disturb
// and Night light, plus PowerStatus for Battery's power profiles.

#ifdef TICKTOCK_TIMEPIECE_HAVE_FORMLAYOUTS
#include "formlayouts.h"
#endif
#include "homelink.h"
#include "homemusic.h"
#include "windowslink.h"
#include "mediawatcher.h"
#include "statusbindings.h"
#include "statussources.h"
#include "keyboardlayouts.h"
#include "onscreenkeyboard.h"
#include "vaults.h"
#ifdef TICKTOCK_TIMEPIECE_HAVE_PRINTING
#include "printjobs.h"
#endif
#ifdef TICKTOCK_TIMEPIECE_HAVE_MICROPHONE
#include "audiodevices.h"
#include "microphonestatus.h"
#include "capturestatus.h"
#endif
#ifdef TICKTOCK_TIMEPIECE_HAVE_DEVICES
#include "removabledevices.h"
#endif
#ifdef TICKTOCK_TIMEPIECE_HAVE_DISPLAY
#include "displaylayout.h"
#endif
#include "outputorder.h"
#include "plasmatime.h"
#include "plasmatray.h"
#include "trayhost.h"
#include "lockoverlay.h"
#include "unlockarrival.h"
#include "windowwatcher.h"

#include <QCommandLineParser>
#ifdef TICKTOCK_TIMEPIECE_HAS_KCRASH
#include <KCrash>
#endif

#ifdef TICKTOCK_TIMEPIECE_HAS_KCRASH
#include <KCrash>
#endif

#include <QThread>
#include <QDir>
#include <QDateTime>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QProcess>
#include <QStandardPaths>
#ifdef TICKTOCK_TIMEPIECE_HAS_CRASHGUARD
#include <crashguard.h>
#endif
#include <QGuiApplication>
#include <QIcon>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickImageProvider>
#include <QLoggingCategory>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlListReference>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegion>
#include <QScreen>
#include <QSocketNotifier>
#include <QTimer>
#include <QPainter>
#include <QRasterWindow>
#include <QKeyEvent>
#include <QtMath>

#include <cmath>
#include <csignal>
#include <memory>
#include <unistd.h>
#ifdef Q_OS_LINUX
#include <sys/prctl.h>
#endif
#include <atomic>
#include <functional>
#include <utility>

#include <KConfig>
#include <KConfigGroup>
#include <KConfigWatcher>
#include <KSharedConfig>
#include <LayerShellQt/Window>

#include "animationspeed.h"
#include "timepiecesettings.h"
#ifdef TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE
#include <qpa/qplatformnativeinterface.h>
#include <wayland-client-protocol.h>

#include <QtWaylandClient/QWaylandClientExtension>

#include "qwayland-kde-lockscreen-overlay-v1.h"
#endif

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcTimepiece, "org.ticktock.timepiece.host", QtInfoMsg)

namespace
{
/// The person's picture while The Timepiece arrives with it, and at no other
/// time ("image://icon/unlock-picture/<n>").
QImage unlockPicture;

/// Plasma's kde_lockscreen_overlay_v1: KWin shows a surface allowed with it
/// over the lock screen. KWin 6.8 hands it to every program outside a
/// sandbox; older ones to those whose desktop file names it.
class LockscreenOverlayV1 : public QWaylandClientExtensionTemplate<LockscreenOverlayV1>, public QtWayland::kde_lockscreen_overlay_v1
{
public:
    LockscreenOverlayV1()
        : QWaylandClientExtensionTemplate<LockscreenOverlayV1>(1)
    {
        initialize();
    }
    ~LockscreenOverlayV1() override
    {
        if (isActive()) {
            destroy();
        }
    }
};

QString rectString(const QRectF &r)
{
    return u"%1,%2,%3,%4"_s.arg(qRound(r.x())).arg(qRound(r.y())).arg(qRound(r.width())).arg(qRound(r.height()));
}

// "image://icon/<name>": tray icons from the icon theme, or "tray-pixmap/<n>"
// for an app that sends only pixmaps (TrayHost::pixmap).
class IconProvider : public QQuickImageProvider
{
public:
    IconProvider()
        : QQuickImageProvider(QQuickImageProvider::Pixmap)
    {
    }
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requested) override
    {
        if (id.startsWith("unlock-picture/"_L1)) {
            if (size) {
                *size = unlockPicture.size();
            }
            return QPixmap::fromImage(unlockPicture);
        }
        const QSize s = requested.isValid() ? requested : QSize(22, 22);
        if (size) {
            *size = s;
        }
        const QImage own = TrayHost::pixmap(id);
        if (!own.isNull()) {
            return QPixmap::fromImage(own.scaled(s, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        }
        const QIcon icon = QIcon::fromTheme(id);
        return icon.isNull() ? QPixmap() : icon.pixmap(s);
    }
};

// Where The Timepiece's own settings are kept between sessions: placement
// (Move), clock face and Always show (rule 4.15). PLACEHOLDER file and keys
// until the settings of every component are designed (milestone M6).
/// The test-only state commit (see TimepieceHost::commitStateForTests), for any of its surfaces.
void commitWindowStateForTests(QWindow *window)
{
#ifdef TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE
    static const bool on = qEnvironmentVariableIntValue("TICKTOCK_TIMEPIECE_COMMIT_STATE") == 1;
    if (!on || !window->isVisible()) {
        return;
    }
    auto *native = QGuiApplication::platformNativeInterface();
    if (auto *surface = static_cast<wl_surface *>(native ? native->nativeResourceForWindow("surface", window) : nullptr)) {
        wl_surface_commit(surface);
        if (auto *display = static_cast<wl_display *>(native->nativeResourceForIntegration("wl_display"))) {
            wl_display_flush(display);
        }
    }
#else
    Q_UNUSED(window)
#endif
}

/// The Timepiece's settings: [Timepiece] in ticktockrc (maintainer decision
/// 18, 2026-12-01; timepiecesettings.kcfg). Created after migrateSettings().
TimepieceSettings &timepieceSettings()
{
    static TimepieceSettings settings;
    return settings;
}

/// The Tray pie became the Timepiece pie (rule 4.15): its stored arrangement,
/// [Layouts] timepiece-tray, moves to [Layouts] timepiece. A layout already
/// under the new key wins.
void migratePieLayout()
{
    KConfigGroup group(timepieceSettings().sharedConfig(), u"Layouts"_s);
    if (!group.hasKey("timepiece-tray")) {
        return;
    }
    if (!group.hasKey("timepiece")) {
        group.writeEntry("timepiece", group.readEntry("timepiece-tray", QStringList()));
    }
    group.deleteEntry("timepiece-tray");
    if (!group.sync()) {
        qCWarning(lcTimepiece) << "could not move the layout timepiece-tray to timepiece in ticktockrc";
    }
}

/// The stored arrangements of The Timepiece's static pies: [Layouts] in
/// ticktockrc, written only by System Settings.
QVariantMap pieLayouts()
{
    const KConfigGroup group(timepieceSettings().sharedConfig(), u"Layouts"_s);
    QVariantMap out;
    for (const QString &id : {u"timepiece-status"_s, u"timepiece"_s}) {
        if (group.hasKey(id)) {
            out.insert(id, group.readEntry(id, QStringList()));
        }
    }
    return out;
}

/// The file The Timepiece used before decision 18.
QString olderSettingsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/ticktock-timepiecerc"_s;
}

/// The clock's zoom moved from [Timepiece] Zoom in ticktock-timepiecerc to the
/// pie engine's remembered zoom ([Pie][Zoom] timepiece/clock in ticktockrc),
/// so a settings page finds every element's zoom in one place (integration
/// decision, 2026-12-01). Copied once, before the QML loads, as saved (not
/// clamped). It is an accessibility setting, so it is never lost: the old
/// entry goes only once the new one is on disk; a value already under the new
/// key wins.
void migrateClockZoom()
{
    if (!QFile::exists(olderSettingsFile())) {
        return;
    }
    KConfig olderFile(olderSettingsFile(), KConfig::SimpleConfig);
    KConfigGroup old = olderFile.group(u"Timepiece"_s);
    if (!old.hasKey("Zoom")) {
        return;
    }
    const QString key = u"timepiece/clock"_s;
    const auto zoomGroup = [](KConfig &rc) {
        return rc.group(u"Pie"_s).group(u"Zoom"_s);
    };
    {
        KConfig rc(u"ticktockrc"_s, KConfig::SimpleConfig);
        KConfigGroup zoom = zoomGroup(rc);
        if (!zoom.hasKey(key)) {
            zoom.writeEntry(key, old.readEntry("Zoom", QString()));
            if (!rc.sync()) {
                qCWarning(lcTimepiece) << "could not move the clock's zoom to ticktockrc; kept in ticktock-timepiecerc";
                return;
            }
        }
    }
    // Read back from disk before letting go of the old entry.
    KConfig check(u"ticktockrc"_s, KConfig::SimpleConfig);
    if (!zoomGroup(check).hasKey(key)) {
        qCWarning(lcTimepiece) << "the clock's zoom did not reach ticktockrc; kept in ticktock-timepiecerc";
        return;
    }
    old.deleteEntry("Zoom");
    olderFile.sync();
    qCInfo(lcTimepiece) << "moved the clock's zoom to [Pie][Zoom]" << key << "in ticktockrc";
}

/// Decision 18: ticktock-timepiecerc moves into [Timepiece] of ticktockrc, as
/// tick-tock-themes' settings conventions say: copied once, while that group
/// is still empty, then the older file is renamed to
/// ticktock-timepiecerc.migrated, never deleted. Its [TrayApps][<app>] become
/// [Timepiece][TrayApps][<app>]. Runs after migrateClockZoom(), and keeps the
/// older file while the clock's zoom is still in it.
void migrateSettings()
{
    const QString path = olderSettingsFile();
    if (!QFile::exists(path)) {
        return;
    }
    QStringList keys; // "app/key" for tray apps, "key" for [Timepiece]
    {
        KConfig older(path, KConfig::SimpleConfig);
        const KConfigGroup timepiece = older.group(u"Timepiece"_s);
        if (timepiece.hasKey("Zoom")) {
            qCWarning(lcTimepiece) << "the clock's zoom has not moved yet; ticktock-timepiecerc is kept for the next start";
            return;
        }
        const KConfigGroup trayApps = older.group(u"TrayApps"_s);
        KConfig rc(u"ticktockrc"_s, KConfig::SimpleConfig);
        KConfigGroup group = rc.group(u"Timepiece"_s);
        if (group.keyList().isEmpty() && group.groupList().isEmpty()) {
            for (const QString &key : timepiece.keyList()) {
                group.writeEntry(key, timepiece.readEntry(key, QString()));
                keys << key;
            }
            for (const QString &app : trayApps.groupList()) {
                const KConfigGroup from = trayApps.group(app);
                KConfigGroup to = group.group(u"TrayApps"_s).group(app);
                for (const QString &key : from.keyList()) {
                    to.writeEntry(key, from.readEntry(key, QString()));
                    keys << app + u'/' + key;
                }
            }
            if (!rc.sync()) {
                qCWarning(lcTimepiece) << "could not copy ticktock-timepiecerc into ticktockrc; kept for the next start";
                return;
            }
        } else {
            qCInfo(lcTimepiece) << "ticktockrc already holds [Timepiece]; it wins over ticktock-timepiecerc";
        }
    }
    // Read back from disk before setting the older file aside.
    if (!keys.isEmpty()) {
        KConfig check(u"ticktockrc"_s, KConfig::SimpleConfig);
        const KConfigGroup group = check.group(u"Timepiece"_s);
        for (const QString &k : std::as_const(keys)) {
            const bool there = k.contains(u'/') ? group.group(u"TrayApps"_s).group(k.section(u'/', 0, -2)).hasKey(k.section(u'/', -1))
                                                : group.hasKey(k);
            if (!there) {
                qCWarning(lcTimepiece) << "the setting" << k << "did not reach ticktockrc; ticktock-timepiecerc is kept";
                return;
            }
        }
    }
    const QString aside = path + u".migrated"_s;
    QFile::remove(aside); // an older copy set aside earlier
    if (!QFile::rename(path, aside)) {
        qCWarning(lcTimepiece) << "could not rename ticktock-timepiecerc to ticktock-timepiecerc.migrated";
        return;
    }
    qCInfo(lcTimepiece) << "moved" << keys.size() << "settings from ticktock-timepiecerc to [Timepiece] in ticktockrc";
}

/// Per tray app (rule 4.15; maintainer decision 40), by the app's stable key
/// (Timepiece.trayKey), in [Timepiece][TrayApps][<key>] of ticktockrc:
///   Visibility=always|attention|never   (absent: attention)
///   FullScreen=true                     (peeks over full-screen apps)
///   Screens=DP-1,eDP-1                  (absent: every screen; empty: none)
///   Schedule=Mon,Tue 09:00-17:00; ...   (absent: no schedule; tray.h)
/// Keyed by app, so outside the KConfigXT class, through its config.
KConfigGroup traySettings()
{
    return KConfigGroup(timepieceSettings().sharedConfig(), u"Timepiece"_s).group(u"TrayApps"_s);
}

/// A QML `var` property as a map.
QVariantMap mapProperty(const QObject *o, const char *name)
{
    const QVariant v = o->property(name);
    return v.canConvert<QJSValue>() && !v.canConvert<QVariantMap>() ? v.value<QJSValue>().toVariant().toMap() : v.toMap();
}

/// Puts [Timepiece][TrayApps] (ticktockrc) on the Timepiece: read at start
/// and again when another process (the Tray apps page of System Settings)
/// changes it. Only a changed value is set. The Timepiece never writes it.
void applyTraySettings(QObject *timepiece)
{
    QVariantMap visibility, fullScreen, screens, schedule;
    const KConfigGroup tray = traySettings();
    for (const QString &key : tray.groupList()) {
        const KConfigGroup app = tray.group(key);
        if (app.hasKey("Visibility")) {
            visibility[key] = app.readEntry("Visibility");
        }
        if (app.readEntry("FullScreen", false)) {
            fullScreen[key] = true;
        }
        if (app.hasKey("Screens")) {
            screens[key] = app.readEntry("Screens", QStringList());
        }
        if (app.hasKey("Schedule")) {
            schedule[key] = app.readEntry("Schedule");
        }
    }
    const auto set = [timepiece](const char *name, const QVariantMap &value) {
        if (mapProperty(timepiece, name) != value) {
            timepiece->setProperty(name, value);
        }
    };
    set("trayVisibility", visibility);
    set("trayFullScreen", fullScreen);
    set("trayScreens", screens);
    set("traySchedule", schedule);
}
} // namespace

/// Runs a function on a QML signal: a connection by signature takes no
/// lambda. The relay lives as long as the sender.
class SignalRelay : public QObject
{
    Q_OBJECT

public:
    SignalRelay(QObject *sender, const char *signal, std::function<void()> run)
        : QObject(sender)
        , m_run(std::move(run))
    {
        connect(sender, signal, this, SLOT(relay()));
    }

private Q_SLOTS:
    void relay()
    {
        m_run();
    }

private:
    std::function<void()> m_run;
};

/// The output a layer surface is bound to: LayerShellQt's screen from 6.6
/// on, before that the window's own (which LayerShellQt then follows).
static QScreen *boundScreen(QWindow *window)
{
#ifdef TICKTOCK_TIMEPIECE_LAYERSHELL_SCREEN
    return LayerShellQt::Window::get(window)->screen();
#else
    return window->screen();
#endif
}

/// Puts a layer surface on `screen`'s output. A layer surface is bound to
/// its output when it is created and cannot move, and on Wayland every
/// screen is part of one virtual desktop, so QWindow::setScreen alone never
/// recreates a mapped one: it is bound explicitly (LayerShellQt's screen) and
/// a mapped surface is unmapped and mapped again there (audit of the
/// fractional-scale workstation, 2026-12-13). `fill`: the surface covers the
/// screen (else it keeps its size at the screen's corner); its geometry is
/// set before it is made, since Qt picks a new surface's output from it.
/// Returns whether a shown surface was made anew there.
static bool bindToScreen(QWindow *window, QScreen *screen, bool fill = true)
{
    if (!window || !screen) {
        return false;
    }
    if (boundScreen(window) == screen && window->screen() == screen) {
        return false;
    }
    const bool shown = window->isVisible();
    // A fresh platform window, not only hidden: one shown again keeps the
    // old surface's fractional scale (1.25 drawn on a scale 1 output, or 1
    // on a 1.25 one, which the compositor then resizes).
    if (window->handle()) {
        window->destroy();
    }
    window->setScreen(screen);
    window->setGeometry(fill ? screen->geometry() : QRect(screen->geometry().topLeft(), window->size()));
#ifdef TICKTOCK_TIMEPIECE_LAYERSHELL_SCREEN
    LayerShellQt::Window::get(window)->setScreen(screen);
#endif
    if (shown) {
        window->show();
    }
    return shown;
}

/// Logs the output a surface is on and the device pixel ratio it draws at,
/// each time either changes while it is shown: 1.25 on a 1.25 output, where
/// Qt uses wp_fractional_scale_v1 with a viewport (never the output's whole
/// buffer scale of 2, drawn at 2x and shrunk).
class SurfaceLog : public QObject
{
public:
    /// `onRatio` hears the ratio each time it changes (the renderer's
    /// devicePixelRatio, which puts edges on whole device pixels).
    SurfaceLog(QWindow *window, const QString &name, std::function<void(qreal)> onRatio = {})
        : QObject(window)
        , m_window(window)
        , m_name(name)
        , m_onRatio(std::move(onRatio))
    {
        window->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() == QEvent::Expose || e->type() == QEvent::DevicePixelRatioChange || e->type() == QEvent::Show) {
            QTimer::singleShot(0, this, &SurfaceLog::report);
        }
        return false;
    }

private:
    void report()
    {
        if (!m_window->isExposed()) {
            return;
        }
        const QString screen = m_window->screen() ? m_window->screen()->name() : QString();
        const qreal dpr = m_window->devicePixelRatio();
        if (screen == m_screen && qFuzzyCompare(dpr, m_dpr)) {
            return;
        }
        const bool ratioChanged = !qFuzzyCompare(dpr, m_dpr);
        m_screen = screen;
        m_dpr = dpr;
        qCInfo(lcTimepiece).noquote() << m_name << "on" << screen << "at device pixel ratio" << dpr;
        if (ratioChanged && m_onRatio) {
            m_onRatio(dpr);
        }
    }
    QWindow *m_window;
    QString m_name;
    std::function<void(qreal)> m_onRatio;
    QString m_screen;
    qreal m_dpr = 0;
};

/// The keyboard for The Timepiece (rule 1.11 for its pies; maintainer
/// decision 2026-12-01 for the clock's zoom keys): a 1 x 1 transparent layer
/// surface of its own, mapped with exclusive keyboard only while a pie is open
/// or the pointer is over the clock, and unmapped as soon as neither holds.
/// Unmapping is what hands the keyboard back: KWin keeps it on a surface that
/// stays mapped and only drops its interactivity (docs/status.md, the KWin
/// patch). It takes no pointer input; every key goes to `target()`.
class KeyCatcher : public QRasterWindow
{
public:
    std::function<QObject *()> target;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(QRect(QPoint(), size()), Qt::transparent);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        forward(e);
    }
    void keyReleaseEvent(QKeyEvent *e) override
    {
        forward(e);
    }

private:
    void forward(QKeyEvent *e)
    {
        if (QObject *t = target ? target() : nullptr) {
            std::unique_ptr<QEvent> copy(e->clone());
            QCoreApplication::sendEvent(t, copy.get());
        }
    }
};

class TimepieceHost : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Timepiece")
    Q_PROPERTY(QString Presence READ presence)
    Q_PROPERTY(QString Placement READ placement)
    /// The move in progress or just started (notifications#72): its
    /// duration in ms, the effects speed applied (0: at once), and its
    /// easing ("InOutCubic", or "OutQuad" for a flicked bead). Presence,
    /// Placement, Footprint, ClockRect, RecallRect, MoveMs and MoveEasing
    /// are announced with org.freedesktop.DBus.Properties.PropertiesChanged:
    /// at most one signal per frame, what changed since the last one, and
    /// always the move's MoveMs and MoveEasing with it (notifications#73).
    Q_PROPERTY(int MoveMs READ moveMs)
    Q_PROPERTY(QString MoveEasing READ moveEasing)
    Q_PROPERTY(QString Reason READ reason)
    Q_PROPERTY(bool Revealed READ revealed)
    Q_PROPERTY(QString Footprint READ footprint)
    /// The output The Timepiece is on, as QScreen::name() gives it (the
    /// Wayland output's name, e.g. "DP-1"); "" while unknown. Its rectangles
    /// are in that screen's coordinates. tick-tock-notifications puts its
    /// surface on the same output (maintainer decision 19, 2026-12-01).
    Q_PROPERTY(QString Screen READ screenName)
    Q_PROPERTY(double DevicePixelRatio READ devicePixelRatio)
    Q_PROPERTY(QString ClockRect READ clockRect)
    /// One frame of a transition as drawn now, mid-move too, for tests that
    /// sample it: "<clock centre x>,<y>,<width>,<height>|<body opacity>|<unfold>"
    /// (the body's opacity: the fades into and out of behind and a new
    /// surface's entrance; unfold: 1 shown, 0 folded into the clock).
    Q_PROPERTY(QString Frame READ frame)
    Q_PROPERTY(bool Morphing READ morphing)
    /// The arrival after unlocking as drawn now (tests): "<t>|<the picture's
    /// x,y,w,h>|<the left half's>|<the right half's>", "fade" while it only
    /// fades in, "" while there is none.
    Q_PROPERTY(QString Arrival READ arrival)
    /// The other output an arrival sets out from, while its surface is mapped
    /// there (tests).
    Q_PROPERTY(QString ArrivalScreen READ arrivalScreen)
    /// The picture and the halves over the lock screen (tests): "<output>|<its
    /// input region>" while that surface is mapped, else "". OverlayNote: what
    /// became of the last call's ("shown", "refused: <why>", "ended: <why>,
    /// after <n> ms").
    Q_PROPERTY(QString Overlay READ overlay)
    Q_PROPERTY(QString OverlayNote READ overlayNote)
    /// How many frames The Timepiece has drawn since it started (tests: what
    /// it costs while nothing happens).
    Q_PROPERTY(int FramesDrawn READ framesDrawn)
    Q_PROPERTY(QString StatusBandRect READ statusBandRect)
    Q_PROPERTY(QString RecallRect READ recallRect)
    /// The overview button (tests): where it is, whether tick-tock-windows
    /// offers the overview (else dimmed), and whether it is lit.
    Q_PROPERTY(QString OverviewRect READ overviewRect)
    Q_PROPERTY(bool OverviewAvailable READ overviewAvailable)
    Q_PROPERTY(bool OverviewLit READ overviewLit)
    /// The Timepiece's zoom (rule 1.15), and the open fan's level (tests):
    /// "form spanStart x,y radius", or "".
    Q_PROPERTY(double Zoom READ zoom)
    /// The controls' speed from tick-tock-controls' AnimationSpeed (tests).
    Q_PROPERTY(double ControlsMotionScale READ controlsMotionScale)
    /// The Timepiece's own speed (motionScale; tests).
    Q_PROPERTY(double MotionScale READ motionScale)
    /// The size and icon order in effect (tests).
    Q_PROPERTY(QString Size READ sizeName)
    Q_PROPERTY(QString IconOrder READ iconOrder)
    Q_PROPERTY(QString FanLevel READ fanLevel)
    /// What the open music control covers, its pills and orbits included, as
    /// "left top right bottom", in the surface's coordinates; "" without one
    /// (tests).
    Q_PROPERTY(QString MusicArea READ musicArea)
    /// How many fans have opened since the start (tests).
    Q_PROPERTY(int FansOpened READ fansOpened)
    /// The clock holds the keyboard (the pointer over it; tests).
    Q_PROPERTY(bool ClockKeyboard READ clockKeyboard)
    Q_PROPERTY(int RecallCount READ recallCount)
    Q_PROPERTY(QString InputRegion READ inputRegion)
    Q_PROPERTY(bool Mapped READ mapped)
    Q_PROPERTY(bool PieOpen READ pieOpen)
    Q_PROPERTY(QString OpenPie READ openPie)
    Q_PROPERTY(QString PieShape READ pieShape)
    Q_PROPERTY(QString Slices READ slices)
    /// The newest level's slice descriptions, "|"-separated, in the order of Slices.
    Q_PROPERTY(QString SliceDescriptions READ sliceDescriptions)
    Q_PROPERTY(QString LastActivated READ lastActivated)
    Q_PROPERTY(QString Windows READ windowsText)
    Q_PROPERTY(QString Players READ playersText)
    Q_PROPERTY(QString TrayItems READ trayText)
    Q_PROPERTY(QString Face READ face)
    Q_PROPERTY(QString AlwaysShown READ alwaysShown)
    Q_PROPERTY(QString DefaultPlacement READ defaultPlacement)
    Q_PROPERTY(QString LastTrayActivated READ lastTrayActivated)
    Q_PROPERTY(QString HubLabel READ hubLabel)
    Q_PROPERTY(QString HubDescription READ hubDescription)
    /// The hub's name and the line under it, "name: line" (tests).
    Q_PROPERTY(QString HubText READ hubText)
    /// The aimed slice of the newest level, "<label>@<drawn centre>" ("-@-"
    /// with none), and the clock's aim hand, "<angle>" while it aims, else
    /// "-": "label@c|hand" (tests).
    Q_PROPERTY(QString Aim READ aim)
    /// The newest level's item indices in the drawn order, ","-joined (tests).
    Q_PROPERTY(QString SliceOrder READ sliceOrder)
    /// The newest level's dimmed slices, which take no aim, "|"-joined (tests).
    Q_PROPERTY(QString DimmedSlices READ dimmedSlices)
    /// The newest level's slices, "<id>@<drawn centre>[ on][ dim]",
    /// "|"-joined (tests).
    Q_PROPERTY(QString SliceStates READ sliceStates)
    /// The control open in the pie's place ("dial", "reel"), or "".
    Q_PROPERTY(QString ActiveControl READ activeControl)
    /// "bindingId=value[ toggled]" per status binding, "; "-separated.
    Q_PROPERTY(QString StatusValues READ statusValues)
    Q_PROPERTY(QString PowerProfile READ powerProfile)
    /// The last home pie was opened by tick-tock-home (rule 4.2), not here.
    Q_PROPERTY(bool HomeExternal READ homeExternal)
    /// Where the open home pie's menu came from: "tick-tock-home" or "placeholder".
    Q_PROPERTY(QString HomeSource READ homeSource)
    /// The tray peek's surface is mapped (decision 39).
    Q_PROPERTY(bool PeekShowing READ peekShowing)
    /// The tray ids peeking (not fading), "|"-separated.
    Q_PROPERTY(QString PeekIcons READ peekIcons)
    /// The tray apps that should peek now (Timepiece.peekItems), by id, "|"-separated.
    Q_PROPERTY(QString PeekCandidates READ peekCandidates)
    /// The first peeking icon's rectangle, "x,y,w,h".
    Q_PROPERTY(QString PeekRect READ peekRect)
    /// "meta" or "alt": what moves The Timepiece with a press-drag.
    Q_PROPERTY(QString MoveModifier READ moveModifierName)
    /// Which reader translates tray app menus: "tick-tock-context-pies" or "own" (tests).
    Q_PROPERTY(QString TrayMenuReader READ trayMenuReader CONSTANT)
    /// The time the clock shows, "HH:mm" (tests).
    Q_PROPERTY(QString ClockTime READ clockTime)
    /// The same as the clock writes it, 12 or 24 hours ("9:05 AM"; tests).
    Q_PROPERTY(QString ClockText READ clockText)
    /// "key=visibility[ full-screen]" per tray app with settings, "; "-separated
    /// (read-only; what the Timepiece has applied from [Timepiece][TrayApps]).
    Q_PROPERTY(QString TraySettings READ traySettingsText)
    /// The status glyphs showing, by id, "|"-separated (rule 4.12).
    Q_PROPERTY(QString StatusGlyphs READ statusGlyphs)
    /// The tray apps in the bands now, by key ("|"-joined; tests).
    Q_PROPERTY(QString BandTray READ bandTray)
    /// The name at an open reel's marker, or "".
    Q_PROPERTY(QString ReelMarker READ reelMarker)

public:
    TimepieceHost(QQuickWindow *window, MediaWatcher *media, WindowWatcher *watcher, TrayHost *tray)
        : m_window(window)
        , m_root(window->property("timepiece").value<QQuickItem *>())
        , m_controller(window->property("controller").value<QObject *>())
        , m_pie(m_root->property("pie").value<QObject *>())
        , m_controls(m_root->property("controls").value<QObject *>())
        , m_media(media)
        , m_watcher(watcher)
        , m_tray(tray)
    {
        // The key catcher: see KeyCatcher.
        m_keys = std::make_unique<KeyCatcher>();
        QSurfaceFormat format = m_keys->format();
        format.setAlphaBufferSize(8);
        m_keys->setFormat(format);
        m_keys->setFlags(Qt::FramelessWindowHint);
        m_keys->resize(1, 1);
        m_keys->setMask(QRegion(-1, -1, 1, 1)); // no pointer input
        auto *keysLayer = LayerShellQt::Window::get(m_keys.get());
        keysLayer->setCloseOnDismissed(false); // an output gone: mapped again on the next (bindToScreen)
        bindToScreen(m_keys.get(), m_window->screen(), false);
        keysLayer->setLayer(LayerShellQt::Window::LayerTop);
        keysLayer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorBottom | LayerShellQt::Window::AnchorLeft));
        keysLayer->setExclusiveZone(0);
        keysLayer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
        // A dock too: taking the keyboard on hover must not end "show desktop".
        keysLayer->setScope(u"dock"_s);
        m_keys->target = [this]() -> QObject * {
            return m_root->findChild<QQuickItem *>(pieOpen() ? u"pieInput"_s : u"clockZoomInput"_s);
        };
        connect(m_window, &QWindow::screenChanged, this, [this] {
            Q_EMIT ScreenChanged(screenName());
        });
        connect(m_root, SIGNAL(notificationSettingsRequested()), this, SLOT(openNotificationSettings()));
        connect(m_root, SIGNAL(goneChanged()), this, SLOT(applyPresence()));
        connect(m_root, SIGNAL(settingsRequested(QString)), this, SLOT(openSettings(QString)));
        m_shown = shownSettings(); // as loaded: only later changes are saved
        connect(m_root, SIGNAL(trayActivated(QString)), this, SLOT(onTrayActivated(QString)));
        // Keep what people chose (rule 4.15).
        connect(m_root, SIGNAL(faceChanged()), this, SLOT(saveSettings()));
        // The clock's zoom is the person's setting (an accessibility one,
        // maintainer 2026-11-30): the renderer keeps it in the pie engine's
        // remembered zoom, key "timepiece/clock" (migrateClockZoom()).
        connect(m_root, SIGNAL(alwaysShownChanged()), this, SLOT(saveSettings()));
        connect(m_root, SIGNAL(sizeChanged()), this, SLOT(saveSettings()));
        connect(m_root, SIGNAL(iconOrderChanged()), this, SLOT(saveSettings()));
        connect(m_root, SIGNAL(configureRequested()), this, SLOT(openTraySettings()));
        connect(m_controller, SIGNAL(changed()), this, SLOT(saveSettings()));
        connect(m_root, SIGNAL(inputRegionChanged()), this, SLOT(applyInputRegion()));
        connect(m_controller, SIGNAL(changed()), this, SLOT(applyPresence()));
        // Presence, placement, the rectangles and the move announced as they
        // change, so others (notifications#72, #73) follow without polling.
        m_announce.setSingleShot(true);
        m_announce.setTimerType(Qt::PreciseTimer);
        connect(&m_announce, &QTimer::timeout, this, &TimepieceHost::announceMotion);
        connect(m_controller, SIGNAL(changed()), this, SLOT(scheduleAnnounce())); // Footprint too
        for (const char *changed : {SIGNAL(clockRectChanged()), SIGNAL(recallRectChanged()), SIGNAL(lastMoveMsChanged()), SIGNAL(lastMoveEasingChanged())}) {
            connect(m_root, changed, this, SLOT(scheduleAnnounce()));
        }
        connect(m_root, SIGNAL(pieOpenChanged()), this, SLOT(applyKeyboard()));
        connect(m_root, SIGNAL(wantsClockKeyboardChanged()), this, SLOT(applyKeyboard()));
        connect(m_root, SIGNAL(pressingChanged()), this, SLOT(applyKeyboard()));
        // The pointer leaving the surface gives the clock's keyboard back
        // even when Qt Quick's hover has not caught up (it can lag after the
        // clock is resized under the pointer by a zoom).
        m_window->installEventFilter(this);
        // On the render thread; only counted there.
        connect(m_window, &QQuickWindow::frameSwapped, this, [this] { ++m_framesDrawn; }, Qt::DirectConnection);
        // Any focus loss while the clock holds the keyboard gives it back for
        // good, until the pointer leaves the clock and comes back.
        connect(m_keys.get(), &QWindow::activeChanged, this, [this] {
            if (!m_keys->isActive() && m_keys->isVisible() && !pieOpen() && m_root->property("wantsClockKeyboard").toBool()) {
                m_root->setProperty("clockKeyboardRevoked", true);
            }
        });
        connect(m_root, SIGNAL(activated(QString, QVariant, QString, QVariant)), this, SLOT(onActivated(QString, QVariant, QString, QVariant)));
        connect(m_watcher, &WindowWatcher::changed, this, &TimepieceHost::pushWindows);
        connect(m_root, SIGNAL(recallClicked()), this, SLOT(onRecallClicked()));
        connect(m_root, SIGNAL(recallMenuRequested()), this, SLOT(onRecallMenu()));
        // The recall button's count, from tick-tock-notifications.
        auto bus = QDBusConnection::sessionBus();
        bus.connect(QString(), u"/Notifications"_s, u"org.ticktock.Notifications"_s, u"WaitingChanged"_s, this, SLOT(onWaitingChanged(int)));
        m_notifications = new QDBusServiceWatcher(u"org.ticktock.Notifications"_s, bus,
                                                  QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration, this);
        connect(m_notifications, &QDBusServiceWatcher::serviceRegistered, this, &TimepieceHost::readRecallCount);
        connect(m_notifications, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
            setRecallCount(0);
        });
        readRecallCount();
        pushWindows();
        applyInputRegion();
        // Arriving after unlocking.
        m_picture.setSingleShot(true);
        m_picture.setInterval(30);
        connect(&m_picture, &QTimer::timeout, this, &TimepieceHost::getReady);
        connect(&m_unlock, &UnlockArrival::coming, this, &TimepieceHost::onUnlockComing);
        connect(&m_unlock, &UnlockArrival::picture, this, &TimepieceHost::onUnlockPicture);
        connect(&m_unlock, &UnlockArrival::arrived, this, &TimepieceHost::onUnlocked);
        connect(&m_unlock, &UnlockArrival::calledOff, this, &TimepieceHost::onUnlockCalledOff);
        connect(m_root, SIGNAL(arrivingChanged()), this, SLOT(onArrivingChanged()));
        // Over the lock screen until the arrival's first frame.
        m_unlock.setScreens([](const QString &name) -> std::optional<LockScreenSpace> {
            for (QScreen *s : QGuiApplication::screens()) {
                if (s->name() == name) {
                    return LockScreenSpace{s->size(), s->devicePixelRatio()};
                }
            }
            return std::nullopt;
        });
        connect(&m_unlock, &UnlockArrival::overlay, this, &TimepieceHost::onOverlay);
        connect(&m_unlock, &UnlockArrival::overlayEnded, this, &TimepieceHost::onOverlayEnded);
        // Its surfaces are made, empty, as the lock begins: a new one would
        // be too late for the greeter's last frame.
        connect(&m_unlock, &UnlockArrival::lockBegan, this, [this] {
            m_lockOverlay.hide();
            if (!LockOverlay::possible() || !m_overlayProtocol.isActive() || m_root->property("motionScale").toDouble() <= 0) {
                return;
            }
            for (QScreen *s : QGuiApplication::screens()) {
                m_lockOverlay.prepare(s, UnlockCall::areas({s->size(), s->devicePixelRatio()}));
            }
        });
        connect(&m_unlock, &UnlockArrival::lockEnded, this, [this] {
            if (!m_unlock.overlaid()) {
                m_lockOverlay.hide();
            }
        });
        connect(&m_lockOverlay, &LockOverlay::allDrawn, this, [this] {
            // On the screen before The Timepiece's own surface takes its turn.
            qCInfo(lcTimepiece) << "over the lock screen: drawn" << m_unlock.overlayAge() << "ms after the call";
            m_overlayPending = false;
            if (m_gettingReady) {
                getReady();
            }
        });
        connect(m_window, &QQuickWindow::frameSwapped, this, &TimepieceHost::handOver, Qt::QueuedConnection);
    }

    QString presence() const
    {
        return m_controller->property("presence").toString();
    }
    QString placement() const
    {
        return m_controller->property("placement").toString();
    }
    int moveMs() const
    {
        return m_root->property("lastMoveMs").toInt();
    }
    QString moveEasing() const
    {
        return m_root->property("lastMoveEasing").toString();
    }
    QString reason() const
    {
        return m_controller->property("reason").toString();
    }
    bool revealed() const
    {
        return m_controller->property("revealed").toBool();
    }
    int fansOpened() const
    {
        return m_root->property("fansOpened").toInt();
    }
    QString sizeName() const
    {
        return m_root->property("sizeName").toString();
    }
    QString iconOrder() const
    {
        return m_root->property("iconOrder").toStringList().join(u'|');
    }
    double motionScale() const
    {
        return m_root->property("motionScale").toDouble();
    }
    double controlsMotionScale() const
    {
        return m_root->property("controlsMotionScale").toDouble();
    }
    QString screenName() const
    {
        return m_window->screen() ? m_window->screen()->name() : QString();
    }
    QString footprint() const
    {
        return rectString(m_controller->property("footprint").toRectF());
    }
    QString frame() const
    {
        const QRectF c = m_root->property("drawnClockRect").toRectF();
        const auto *body = m_root->findChild<QQuickItem *>(u"body"_s);
        return u"%1,%2,%3,%4|%5|%6"_s.arg(c.center().x(), 0, 'f', 1)
            .arg(c.center().y(), 0, 'f', 1)
            .arg(c.width(), 0, 'f', 1)
            .arg(c.height(), 0, 'f', 1)
            .arg(body ? body->opacity() : 1.0, 0, 'f', 3)
            .arg(m_root->property("unfold").toDouble(), 0, 'f', 3);
    }
    QString overlay() const
    {
        return m_lockOverlay.state();
    }
    QString overlayNote() const
    {
        return m_unlock.overlayNote();
    }
    QString arrivalScreen() const
    {
        const auto *w = m_window->property("arrivalWindow").value<QWindow *>();
        return w && w->isVisible() && w->screen() ? w->screen()->name() : QString();
    }
    QString arrival() const
    {
        if (!m_root->property("arriving").toBool()) {
            return {};
        }
        if (!m_root->property("arrivalMoves").toBool()) {
            return u"fade"_s;
        }
        const auto half = [this](bool low) {
            QVariant r;
            QMetaObject::invokeMethod(m_root, "arrivalHalfRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, low));
            return rectString(r.toRectF());
        };
        return u"%1|%2|%3|%4"_s.arg(m_root->property("arrivalT").toDouble(), 0, 'f', 3)
            .arg(rectString(m_root->property("arrivalDisc").toRectF()), half(true), half(false));
    }
    bool morphing() const
    {
        return m_root->property("morphing").toBool();
    }
    QString clockRect() const
    {
        return rectString(m_root->property("clockRect").toRectF());
    }
    QString statusBandRect() const
    {
        return rectString(m_root->property("statusBandRect").toRectF());
    }
    QString recallRect() const
    {
        return rectString(m_root->property("recallRect").toRectF());
    }
    QString overviewRect() const
    {
        return rectString(m_root->property("overviewRect").toRectF());
    }
    int framesDrawn() const
    {
        return m_framesDrawn;
    }
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        // Whether anyone can see the surface: not while it is unmapped, nor
        // while the compositor asks for no frames (the screen is off).
        if (watched == m_window && (event->type() == QEvent::Expose || event->type() == QEvent::Hide)) {
            QTimer::singleShot(0, this, [this] {
                m_root->setProperty("exposed", m_window->isExposed());
            });
        }
        // The keyboard moving to our own key surface is not a deactivation:
        // Qt Quick would cancel a press in progress (a drag, a pie's stroke,
        // rule 4.2) on the main surface.
        if (watched == m_window && (event->type() == QEvent::WindowDeactivate || event->type() == QEvent::FocusOut)
            && QGuiApplication::focusWindow() == m_keys.get()) {
            return true;
        }
        // A press means The Timepiece as it belongs: there before Qt Quick
        // looks for what is under it.
        if (watched == m_window
            && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::TouchBegin || event->type() == QEvent::TabletPress
                || event->type() == QEvent::Wheel)) {
            QMetaObject::invokeMethod(m_root, "endArrival");
        }
        if (watched == m_window && event->type() == QEvent::Leave) {
            if (clockKeyboard()) {
                m_root->setProperty("clockKeyboardRevoked", true);
            }
        }
        return QObject::eventFilter(watched, event);
    }
    bool clockKeyboard() const
    {
        return !pieOpen() && m_root->property("wantsClockKeyboard").toBool();
    }
    double zoom() const
    {
        return m_root->property("zoomScale").toDouble();
    }
    QString fanLevel() const
    {
        const QVariantList levels = m_pie->property("levels").toList();
        if (levels.isEmpty()) {
            return {};
        }
        const QVariantMap l = levels.first().toMap();
        return u"%1 %2 %3,%4 %5"_s.arg(l.value(u"form"_s).toInt())
            .arg(l.value(u"spanStart"_s).toDouble())
            .arg(qRound(l.value(u"x"_s).toDouble()))
            .arg(qRound(l.value(u"y"_s).toDouble()))
            .arg(qRound(l.value(u"radius"_s).toDouble()));
    }
    QString musicArea() const
    {
        const auto *music = m_controls ? m_controls->property("music").value<QObject *>() : nullptr;
        const double zoom = music ? music->property("zoom").toDouble() : 0;
        if (zoom <= 0) {
            return {};
        }
        const double scale = m_controls->property("shownZoom").toDouble() / zoom;
        const QPointF c = m_controls->property("shownCenter").toPointF();
        const QRectF room = music->property("room").toRectF();
        return u"%1 %2 %3 %4"_s.arg(c.x() + room.left() * scale, 0, 'f', 1)
            .arg(c.y() + room.top() * scale, 0, 'f', 1)
            .arg(c.x() + room.right() * scale, 0, 'f', 1)
            .arg(c.y() + room.bottom() * scale, 0, 'f', 1);
    }
    bool overviewAvailable() const
    {
        const auto *w = m_root->property("windows").value<QObject *>();
        return w && w->property("available").toBool();
    }
    bool overviewLit() const
    {
        const auto *w = m_root->property("windows").value<QObject *>();
        return w && w->property("overviewOpen").toBool();
    }
    int recallCount() const
    {
        return m_root->property("recallCount").toInt();
    }
    QString inputRegion() const
    {
        return rectString(m_root->property("inputRegion").toRectF());
    }
    bool mapped() const
    {
        return m_window->isVisible();
    }
    bool pieOpen() const
    {
        return m_pie->property("open").toBool();
    }
    QString activeControl() const
    {
        return m_controls ? m_controls->property("activeType").toString() : QString();
    }
    QString statusValues() const
    {
        QStringList out;
        const QQmlListReference bindings(m_controls, "bindings");
        for (qsizetype i = 0; i < bindings.count(); ++i) {
            QObject *b = bindings.at(i);
            QString line = u"%1=%2"_s.arg(b->property("bindingId").toString()).arg(b->property("value").toDouble(), 0, 'f', 2);
            if (!b->property("available").toBool()) {
                line += u" unavailable"_s;
            } else if (b->property("hasToggle").toBool() && b->property("toggled").toBool()) {
                line += u" toggled"_s;
            }
            out << line;
        }
        return out.join(u"; "_s);
    }
    QString bandTray() const
    {
        QStringList out;
        for (const QVariant &v : m_root->property("visibleTray").toList()) {
            out << v.toMap().value(u"key"_s).toString();
        }
        return out.join(u'|');
    }
    QString statusGlyphs() const
    {
        QStringList out;
        for (const QVariant &v : m_root->property("visibleStatus").toList()) {
            out << v.toMap().value(u"id"_s).toString();
        }
        return out.join(u'|');
    }
    QString reelMarker() const
    {
        const auto *reel = m_controls ? m_controls->property("reel").value<QObject *>() : nullptr;
        return reel ? reel->property("markerLabel").toString() : QString();
    }
    QString homeSource() const
    {
        return m_root->property("homeSource").toString();
    }
    bool homeExternal() const
    {
        return m_root->property("homeExternal").toBool();
    }
    bool peekShowing() const
    {
        const auto *w = m_window->property("peekWindow").value<QWindow *>();
        return w && w->isVisible();
    }
    QString peekIcons() const
    {
        const auto *peek = m_window->property("peek").value<QObject *>();
        return peek ? peek->property("ids").toStringList().join(u'|') : QString();
    }
    QString peekCandidates() const
    {
        QStringList out;
        for (const QVariant &v : m_root->property("peekItems").toList()) {
            out << v.toMap().value(u"id"_s).toString();
        }
        return out.join(u'|');
    }
    QString peekRect() const
    {
        const auto *peek = m_window->property("peek").value<QObject *>();
        // The icon's spot in the band (the disc is centred on it).
        const QVariantList spots = peek ? peek->property("spots").toList() : QVariantList();
        return spots.isEmpty() ? QString() : rectString(spots.first().toRectF());
    }
    QString trayMenuReader() const
    {
#ifdef TICKTOCK_TIMEPIECE_HAVE_CONTEXTPIES
        return u"tick-tock-context-pies"_s;
#else
        return u"own"_s;
#endif
    }
    QString moveModifierName() const
    {
        return m_root->property("moveModifier").toInt() == int(Qt::AltModifier) ? u"alt"_s : u"meta"_s;
    }
    QString clockText() const
    {
        return m_root->property("timeText").toString();
    }
    QString clockTime() const
    {
        return m_root->property("now").toDateTime().toString(u"HH:mm"_s);
    }
    QString traySettingsText() const
    {
        const QVariantMap visibility = mapProperty(m_root, "trayVisibility");
        const QVariantMap fullScreen = mapProperty(m_root, "trayFullScreen");
        const QVariantMap screens = mapProperty(m_root, "trayScreens");
        const QVariantMap schedule = mapProperty(m_root, "traySchedule");
        QStringList keys = visibility.keys() + fullScreen.keys() + screens.keys() + schedule.keys();
        keys.removeDuplicates();
        keys.sort();
        QStringList out;
        for (const QString &k : keys) {
            QString line = k + u'=' + visibility.value(k, u"attention"_s).toString() + (fullScreen.value(k).toBool() ? u" full-screen"_s : QString());
            if (screens.contains(k)) {
                line += u" screens[" + screens.value(k).toStringList().join(u',') + u']';
            }
            if (schedule.contains(k)) {
                line += u" schedule[" + schedule.value(k).toString() + u']';
            }
            out << line;
        }
        return out.join(u"; "_s);
    }
    QString powerProfile() const
    {
        const auto *power = m_root->property("power").value<QObject *>();
        return power ? power->property("activeProfile").toString() : QString();
    }
    QString openPie() const
    {
        return m_root->property("openPie").toString();
    }
    /// "form spanStart apexX,apexY hubless" of the newest level.
    QString pieShape() const
    {
        const QVariantList levels = m_pie->property("levels").toList();
        if (levels.isEmpty()) {
            return {};
        }
        const QVariantMap l = levels.last().toMap();
        static const char *forms[] = {"full", "edge-fan", "corner-fan", "list", "reel", "control"};
        const int form = l.value(u"form"_s).toInt();
        return u"%1 %2 %3,%4 %5"_s.arg(QString::fromLatin1(forms[qBound(0, form, 5)]))
            .arg(l.value(u"spanStart"_s).toDouble())
            .arg(qRound(l.value(u"x"_s).toDouble()))
            .arg(qRound(l.value(u"y"_s).toDouble()))
            .arg(l.value(u"hubless"_s).toBool() ? u"hubless"_s : u"hub"_s);
    }
    QString slices() const
    {
        const QVariantList levels = m_pie->property("levels").toList();
        QStringList labels;
        if (!levels.isEmpty()) {
            for (const QVariant &s : levels.last().toMap().value(u"slices"_s).toList()) {
                labels << s.toMap().value(u"label"_s).toString();
            }
        }
        return labels.join(u'|');
    }
    QString sliceDescriptions() const
    {
        const QVariantList levels = m_pie->property("levels").toList();
        QStringList out;
        if (!levels.isEmpty()) {
            for (const QVariant &s : levels.last().toMap().value(u"slices"_s).toList()) {
                out << s.toMap().value(u"description"_s).toString();
            }
        }
        return out.join(u'|');
    }
    QString lastActivated() const
    {
        return m_lastActivated;
    }
    QString windowsText() const
    {
        return m_watcher->describe().join(u"; "_s);
    }
    QString playersText() const
    {
        return m_media->describe().join(u"; "_s);
    }
    QString trayText() const
    {
        return m_tray->describe().join(u"; "_s);
    }
    QString face() const
    {
        return m_root->property("face").toString();
    }
    QString alwaysShown() const
    {
        return m_root->property("alwaysShown").toStringList().join(u',');
    }
    QString defaultPlacement() const
    {
        return m_controller->property("defaultPlacement").toString();
    }
    QString lastTrayActivated() const
    {
        return m_lastTrayActivated;
    }
    QString hubText() const
    {
        return m_pie->property("hubLabel").toString() + u": "_s + m_pie->property("hubDescription").toString();
    }
    QString hubLabel() const
    {
        return m_pie->property("hubLabel").toString();
    }
    QString hubDescription() const
    {
        return m_pie->property("hubDescription").toString();
    }
    QString aim() const
    {
        QVariant slice;
        QMetaObject::invokeMethod(m_root, "aimedSlice", Q_RETURN_ARG(QVariant, slice));
        // A JS object comes back as a QJSValue or, converted, as a map.
        const QVariantMap s = slice.metaType() == QMetaType::fromType<QJSValue>() ? slice.value<QJSValue>().toVariant().toMap() : slice.toMap();
        const auto *clock = m_root->findChild<QObject *>(u"clock"_s);
        const QString hand = clock && clock->property("aiming").toBool() ? QString::number(clock->property("aimAngle").toDouble(), 'f', 1) : u"-"_s;
        if (s.isEmpty()) {
            return u"-@-|"_s + hand;
        }
        return u"%1@%2|%3"_s.arg(s.value(u"label"_s).toString(), QString::number(s.value(u"center"_s).toDouble(), 'f', 1), hand);
    }
    QString dimmedSlices() const
    {
        const QVariantList levels = m_pie->property("levels").toList();
        QStringList labels;
        if (!levels.isEmpty()) {
            for (const QVariant &v : levels.last().toMap().value(u"slices"_s).toList()) {
                const QVariantMap s = v.toMap();
                if (!s.value(u"enabled"_s, true).toBool()) {
                    labels << s.value(u"label"_s).toString();
                }
            }
        }
        return labels.join(u'|');
    }
    QString sliceStates() const
    {
        const QVariantList levels = m_pie->property("levels").toList();
        QStringList out;
        if (!levels.isEmpty()) {
            for (const QVariant &v : levels.last().toMap().value(u"slices"_s).toList()) {
                const QVariantMap s = v.toMap();
                out << s.value(u"id"_s).toString() + u'@' + QString::number(qRound(s.value(u"center"_s).toDouble()))
                        + (s.value(u"checked"_s).toBool() ? u" on"_s : QString()) + (s.value(u"enabled"_s, true).toBool() ? QString() : u" dim"_s);
            }
        }
        return out.join(u'|');
    }
    QString sliceOrder() const
    {
        const QVariantList levels = m_pie->property("levels").toList();
        QStringList order;
        if (!levels.isEmpty()) {
            for (const QVariant &s : levels.last().toMap().value(u"slices"_s).toList()) {
                order << QString::number(s.toMap().value(u"index"_s).toInt());
            }
        }
        return order.join(u',');
    }

    /// A display change moved the primary screen: the key surface follows the
    /// window (TP-18).
    void followScreen(QScreen *screen)
    {
        bindToScreen(m_keys.get(), screen, false);
    }
    /// The main surface's device pixel ratio (tests): 1.25 on a 1.25 output.
    double devicePixelRatio() const
    {
        return m_window->devicePixelRatio();
    }

public Q_SLOTS:
    /// The tray apps the Tray apps page of System Settings lists (read-only),
    /// as a JSON array in the order the old Tray settings window had: the
    /// hardware status glyphs ("status:<id>") first, then the tray apps
    /// running now, then those with settings kept. Each element is
    /// {"key": s, "label": s, "icon": s (an icon name, or ""), "running": b,
    /// "status": b, "defaultVisibility": s, "defaultSource": s}. See docs/dbus.md.
    QString TrayApps() const
    {
        const QVariant list = m_root->property("trayAppList");
        const QVariantList apps = list.canConvert<QJSValue>() ? list.value<QJSValue>().toVariant().toList() : list.toList();
        QJsonArray out;
        for (const QVariant &v : apps) {
            const QVariantMap a = v.toMap();
            out.append(QJsonObject{{u"key"_s, a.value(u"key"_s).toString()},
                                   {u"label"_s, a.value(u"label"_s).toString()},
                                   {u"icon"_s, a.value(u"icon"_s).toString()},
                                   {u"running"_s, a.value(u"running"_s).toBool()},
                                   {u"status"_s, a.value(u"status"_s).toBool()},
                                   {u"defaultVisibility"_s, a.value(u"defaultVisibility"_s).toString()},
                                   {u"defaultSource"_s, a.value(u"defaultSource"_s).toString()}});
        }
        return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
    }
    /// The names of the outputs the Screens choice offers (connected now).
    QStringList Screens() const
    {
        QStringList names;
        for (const QScreen *screen : QGuiApplication::screens()) {
            names << screen->name();
        }
        return names;
    }
    /// The lock screen, as it is about to end: where it has the person's
    /// picture and the halves of the band (unlockarrival.h; tick-tock-shell's
    /// docs/lock-screen.md, "The handover"). The Timepiece arrives from there
    /// when the lock ends.
    void UnlockFrom(const QString &json)
    {
        m_unlock.take(json, calledFromDBus() ? message().service() : QString());
    }
    /// For tests only (TICKTOCK_TIMEPIECE_TEST_CRASH set): a real fault, as a
    /// crash is; a signal sent with kill is not, and a crash handler may
    /// return from that.
    void CrashForTests()
    {
        if (qEnvironmentVariableIsSet("TICKTOCK_TIMEPIECE_TEST_CRASH")) {
#ifdef Q_OS_LINUX
            // No core dump: systemd-coredump would hand it to DrKonqi's
            // launcher in the logged-in session, outside the test's own bus,
            // and post "closed unexpectedly" there (LW-32). KCrash's restart
            // does not need the dump.
            prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
#endif
            volatile int *nothing = nullptr;
            *nothing = 1;
        }
    }
    /// Move in the Tray pie, or a drag, would call this (rules 4.8, 4.15).
    bool SetDefaultPlacement(const QString &name)
    {
        m_controller->setProperty("defaultPlacement", name);
        return m_controller->property("defaultPlacement").toString() == name;
    }
    /// Where a band icon is ("x,y,w,h"), by its id (a tray app's "service/path").
    QString IconRect(const QString &id)
    {
        QVariant r;
        QMetaObject::invokeMethod(m_root, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, id));
        return rectString(r.toRectF());
    }
    /// A point that aims the slice named `label` in the newest open level
    /// ("x,y"), or "": the middle of its sector for a pie or fan, its row for a list.
    QString SlicePoint(const QString &label)
    {
        const QVariantList levels = m_pie->property("levels").toList();
        if (levels.isEmpty()) {
            return {};
        }
        const QVariantMap l = levels.last().toMap();
        const QVariantList slices = l.value(u"slices"_s).toList();
        for (int i = 0; i < slices.size(); ++i) {
            const QVariantMap sl = slices.at(i).toMap();
            if (sl.value(u"label"_s).toString() != label) {
                continue;
            }
            const double x = l.value(u"x"_s).toDouble(), y = l.value(u"y"_s).toDouble();
            if (l.value(u"form"_s).toInt() == 3) { // a list
                return u"%1,%2"_s.arg(qRound(x + 20)).arg(qRound(y + l.value(u"rowHeight"_s).toDouble() * (i + 0.5)));
            }
            const double r = (l.value(u"innerRadius"_s).toDouble() + l.value(u"radius"_s).toDouble()) / 2;
            const double a = qDegreesToRadians(sl.value(u"center"_s).toDouble());
            return u"%1,%2"_s.arg(qRound(x + r * std::sin(a))).arg(qRound(y - r * std::cos(a)));
        }
        return {};
    }
    /// The icon of the slice named `label` in the newest level (tests).
    QString SliceIcon(const QString &label)
    {
        const QVariantList levels = m_pie->property("levels").toList();
        const QVariantList slices = levels.isEmpty() ? QVariantList() : levels.last().toMap().value(u"slices"_s).toList();
        for (const QVariant &v : slices) {
            if (v.toMap().value(u"label"_s).toString() == label) {
                return v.toMap().value(u"icon"_s).toString();
            }
        }
        return {};
    }
    /// Two points inside the slice named `label` of the newest level, off
    /// its middle: a quarter of its arc in, halfway out, and three quarters
    /// in, near its outer edge ("x,y x,y"; tests).
    QString AimPoints(const QString &label)
    {
        const QVariantList levels = m_pie->property("levels").toList();
        if (levels.isEmpty()) {
            return {};
        }
        const QVariantMap l = levels.last().toMap();
        for (const QVariant &v : l.value(u"slices"_s).toList()) {
            const QVariantMap sl = v.toMap();
            if (sl.value(u"label"_s).toString() != label || l.value(u"form"_s).toInt() == 3) {
                continue;
            }
            const double x = l.value(u"x"_s).toDouble(), y = l.value(u"y"_s).toDouble();
            const double inner = l.value(u"innerRadius"_s).toDouble(), outer = l.value(u"radius"_s).toDouble();
            double from = sl.value(u"from"_s).toDouble(), to = sl.value(u"to"_s).toDouble();
            if (to < from) {
                to += 360;
            }
            QStringList out;
            for (const auto &[af, rf] : {std::pair{0.25, 0.5}, std::pair{0.75, 0.8}}) {
                const double a = qDegreesToRadians(from + af * (to - from));
                const double r = inner + rf * (outer - inner);
                out << u"%1,%2"_s.arg(qRound(x + r * std::sin(a))).arg(qRound(y - r * std::cos(a)));
            }
            return out.join(u' ');
        }
        return {};
    }
    /// The first tray item's id whose title is `title`, or "".
    /// A tray item's icon: "<icon> <width>x<height> <center colour>" for one
    /// the app sent as a pixmap, otherwise its icon name (tests).
    QString TrayIcon(const QString &id)
    {
        for (const QVariant &v : m_tray->items()) {
            const QVariantMap item = v.toMap();
            if (item.value(u"id"_s).toString() == id) {
                const QString icon = item.value(u"icon"_s).toString();
                const QImage image = TrayHost::pixmap(icon);
                if (image.isNull()) {
                    return icon;
                }
                return u"%1 %2x%3 %4"_s.arg(icon).arg(image.width()).arg(image.height()).arg(image.pixelColor(image.width() / 2, image.height() / 2).name());
            }
        }
        return {};
    }
    QString TrayItemId(const QString &title)
    {
        for (const QVariant &v : m_tray->items()) {
            if (v.toMap().value(u"title"_s).toString() == title) {
                return v.toMap().value(u"id"_s).toString();
            }
        }
        return {};
    }
    /// Stops the clock at `iso` (an ISO 8601 date and time; tests): the time
    /// no longer follows Plasma's clock in this run.
    void SetNow(const QString &iso)
    {
        // Not `now` itself: the host binds it to Plasma's clock, which would
        // put the hands back at the next minute (a flaky handaa).
        m_root->setProperty("nowOverride", QDateTime::fromString(iso, Qt::ISODate));
    }
    /// The bead's next release has this velocity (px/s), once (tests): a
    /// flick that does not depend on how fast the machine handles the moves.
    void SetReleaseVelocity(double x, double y)
    {
        m_root->setProperty("releaseVelocityOverride", QPointF(x, y));
    }
    /// Replaces the placeholder home menu (a menu document; tests). The
    /// home pie from tick-tock-home, when it runs, still comes first.
    void SetHomeMenu(const QString &json)
    {
        m_root->setProperty("homeMenu", json);
    }
    /// Sets The Timepiece's zoom (tests and the Dell check).
    void SetZoom(double zoom)
    {
        m_root->setProperty("zoom", zoom);
    }
    /// Sets the remembered zoom of one of The Timepiece's fans ("home",
    /// "status", "tray"; tests and the Dell check).
    void SetFanZoom(const QString &kind, double zoom)
    {
        QMetaObject::invokeMethod(m_root, "setFanZoom", Q_ARG(QVariant, kind), Q_ARG(QVariant, zoom));
    }
    /// Opens one of The Timepiece's fans, "home", "status" or "tray", as a
    /// click would, with the keyboard (the key surface takes it while a pie
    /// is open). tick-tock-input's shortcut for the status pie calls
    /// OpenFan("status") (TP-15, maintainer decision); tests and the Dell
    /// check use it too.
    bool OpenFan(const QString &kind)
    {
        QVariant ok;
        // All five of openFan's arguments: a QML function is invoked only with its exact count.
        QMetaObject::invokeMethod(m_root, "openFan", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, kind), Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()),
                                  Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()));
        return ok.toBool();
    }
    /// Saves what The Timepiece draws to a PNG file (tests, plate comparison).
    bool Snapshot(const QString &path)
    {
        return m_window->isVisible() && m_window->grabWindow().save(path);
    }

private Q_SLOTS:
    /// Announces once per frame at most: at the end of this event loop pass
    /// (by then the move has started, so its MoveMs goes with the rectangles
    /// it is for), or a frame after the last signal.
    void scheduleAnnounce()
    {
        if (m_announce.isActive()) {
            return;
        }
        const QScreen *screen = m_window->screen();
        const double hz = screen && screen->refreshRate() > 0 ? screen->refreshRate() : 60;
        const int frame = qCeil(1000 / hz);
        m_announce.start(m_announced.isValid() ? int(qBound(qint64(0), qint64(frame - m_announced.elapsed()), qint64(frame))) : 0);
    }
    void announceMotion()
    {
        QVariantMap changed;
        const auto note = [&](const QString &name, const QVariant &now, QVariant &last) {
            if (now != last) {
                last = now;
                changed.insert(name, now);
            }
        };
        note(u"Presence"_s, presence(), m_lastPresence);
        note(u"Placement"_s, placement(), m_lastPlacement);
        note(u"Footprint"_s, footprint(), m_lastFootprint);
        note(u"ClockRect"_s, clockRect(), m_lastClockRect);
        note(u"RecallRect"_s, recallRect(), m_lastRecallRect);
        note(u"MoveMs"_s, moveMs(), m_lastMoveMs);
        note(u"MoveEasing"_s, moveEasing(), m_lastMoveEasing);
        if (changed.isEmpty()) {
            return;
        }
        changed.insert(u"MoveMs"_s, moveMs());
        changed.insert(u"MoveEasing"_s, moveEasing());
        m_announced.start();
        QDBusMessage signal = QDBusMessage::createSignal(u"/Timepiece"_s, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
        signal << u"org.ticktock.Timepiece"_s << changed << QStringList();
        QDBusConnection::sessionBus().send(signal);
    }
    void setRecallCount(int count)
    {
        m_root->setProperty("recallCount", count);
    }
    void onWaitingChanged(int count)
    {
        ++m_recallGeneration; // newer than any Get still on its way
        setRecallCount(count);
    }
    /// Reads Waiting without blocking: tick-tock-notifications may be slow or
    /// hung, and The Timepiece must not wait on it (also at start). A reply
    /// older than a WaitingChanged signal is dropped.
    void readRecallCount()
    {
        QDBusMessage get = QDBusMessage::createMethodCall(u"org.ticktock.Notifications"_s, u"/Notifications"_s, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
        get << u"org.ticktock.Notifications"_s << u"Waiting"_s;
        const quint64 generation = ++m_recallGeneration;
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(get, 2000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, generation](QDBusPendingCallWatcher *call) {
            call->deleteLater();
            if (generation != m_recallGeneration) {
                return;
            }
            const QDBusPendingReply<QDBusVariant> reply = *call;
            setRecallCount(reply.isError() ? 0 : reply.value().variant().toInt());
        });
    }
    void onRecallClicked()
    {
        callNotifications(u"ToggleRecall"_s);
    }
    void onRecallMenu()
    {
        callNotifications(u"OpenHistory"_s);
    }
    void pushWindows()
    {
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, m_watcher->windows()));
    }

    void applyInputRegion()
    {
        const QRect r = m_root->property("inputRegion").toRectF().toAlignedRect();
        if (r.isEmpty()) {
            return; // behind: the surface is unmapped (applyPresence)
        }
        // A mask equal to the whole window means no mask: everything takes input.
        m_window->setMask(r == QRect(QPoint(), m_window->size()) ? QRegion() : QRegion(r));
        qCDebug(lcTimepiece) << "input region" << r << "window" << m_window->size();
        commitStateForTests();
    }

    // TEST-ONLY WORKAROUND (TICKTOCK_TIMEPIECE_COMMIT_STATE=1, set by the
    // end-to-end tests). The input region and keyboard interactivity are
    // double-buffered Wayland state that Qt sends with the next frame. In the
    // lab's nested KWin there is no render device, so KWin never composites,
    // never sends frame callbacks, and Qt never draws a second frame: the new
    // state would never apply. This commits the surface's pending state
    // without a new buffer. On a real session the next frame does it; never
    // set this there (it could commit between the render thread's attach and
    // its own commit).
    void commitStateForTests()
    {
        commitWindowStateForTests(m_window);
    }

    void applyPresence()
    {
        // Behind a fullscreen app: nothing of The Timepiece shows, so the
        // surface is not mapped at all (rule 4.20).
        const bool behind = presence() == u"behind"_s;
        // One line per change, so a live session's log shows dodge, bead,
        // sliver and behind with their reasons.
        if (const QString line = u"%1 %2 (%3)"_s.arg(presence(), placement(), reason()); line != m_presenceLine) {
            m_presenceLine = line;
            qCInfo(lcTimepiece).noquote() << "presence" << line;
        }
        // The fade to behind runs first; goneChanged comes back here.
        if (behind && m_window->isVisible() && m_root->property("gone").toBool()) {
            m_window->hide();
        } else if (!behind && !m_window->isVisible() && !m_gettingReady) {
            m_window->show();
            applyInputRegion();
        }
    }

    // ---- Arriving after unlocking. While the screen is locked KWin sends
    // this surface no frame callbacks, so Qt can draw one more frame on it, or
    // none where one was drawn since the lock (the minute changed): the first
    // picture of the desktop would be The Timepiece as it was. So the surface
    // is unmapped as the call comes, which takes no frame, and mapped again:
    // the one frame a new surface always draws is the arrival's first. Nobody
    // sees any of it; The Timepiece is late by a frame or two at worst.
    void onUnlockComing(const UnlockCall &call)
    {
        if (!m_window->isVisible() || !screenOf(call)) {
            return;
        }
        m_coming = call;
        m_gettingReady = true;
        m_prepared = false;
        // Unmapping it waits for its render thread: after the overlay's first
        // frame (which is no later than the lock's end).
        if (m_overlayPending) {
            m_hideLater = true;
        } else {
            m_window->hide();
        }
        m_picture.start(); // not waited for longer than this
    }
    void onUnlockPicture(const QImage &image)
    {
        unlockPicture = image;
        if (m_gettingReady) {
            getReady();
        } else if (m_root->property("arriving").toBool()) {
            showUnlockPicture();
        }
    }
    void getReady()
    {
        m_picture.stop();
        if (!m_gettingReady || (m_overlayPending && m_unlock.overlaid())) {
            return; // the overlay's first frame first
        }
        if (std::exchange(m_hideLater, false)) {
            m_window->hide();
        }
        if (!std::exchange(m_prepared, true)) {
            prepareArrival(m_coming);
            if (m_unlock.overlaid() && !m_root->property("arrivalMoves").toBool()) {
                m_unlock.endOverlay(u"no arrival to hand over to"_s); // maps it
                return;
            }
        }
        m_gettingReady = false;
        m_prepared = false;
        m_framesAtReady = m_framesDrawn;
        applyPresence(); // maps it
    }
    void onUnlocked(const UnlockCall &call)
    {
        if (m_gettingReady) {
            getReady();
        } else if (!m_root->property("arriving").toBool()) {
            prepareArrival(call); // not known to be locked when the call came
        }
        if (m_unlock.overlaid()) {
            // Not a step before the overlay is gone: two pictures would show.
            m_holding = true;
            handOver();
            return;
        }
        QMetaObject::invokeMethod(m_root, "playArrival");
    }

    // ---- Over the lock screen. KWin draws black between the greeter's window
    // and the desktop's first frame, and The Timepiece's own surface is not
    // drawn while the screen is locked: so from the lock screen's call the
    // picture and the halves are on a surface of their own over it, where the
    // call says, until the arrival's first frame is on the desktop. Its rules
    // are UnlockArrival's (considerOverlay); it takes no input of any kind (no
    // keyboard interactivity, an input region of one pixel off the surface),
    // and is gone after UnlockArrival::overlayFor ms at the latest.
    void onOverlay(const UnlockCall &call, const QImage &picture)
    {
        QScreen *from = screenOf(call);
        // Moving, and on its way from the first frame: The Timepiece was there
        // to arrive (not behind a fullscreen app), and with animations (else
        // the fade). Whether there is a clock to arrive at, prepareArrival says.
        if (!m_overlayProtocol.isActive() || !LockOverlay::possible()) {
            return m_unlock.endOverlay(u"KWin offers no lock screen overlay"_s);
        }
        if (!from || !m_window->isVisible() || m_root->property("motionScale").toDouble() <= 0) {
            return m_unlock.endOverlay(u"no arrival to hand over to"_s);
        }
        const QObject *colors = m_window->property("themeColors").value<QObject *>();
        const auto color = [colors](const char *name) {
            return colors ? colors->property(name).value<QColor>() : QColor(Qt::gray);
        };
        OverlayLook look;
        look.middle = call.middle;
        look.diameter = call.diameter;
        look.picture = picture;
        look.left = call.left;
        look.right = call.right;
        look.accent = color("accent");
        look.raised = color("raised");
        look.text = color("text");
        look.window = color("window");
        look.windowText = color("windowText");
        look.font = QGuiApplication::font();
        m_overlayPending = true;
        const bool shown = m_lockOverlay.show(call.screen, look, [this, from](OverlayLook &l) {
            // The glyphs as the arrival's halves have them (ArrivalHalf.qml).
            const qreal side = 22 * l.left.height() / 48 * from->devicePixelRatio();
            for (const QString &name : m_root->property("arrivalGlyphs").toStringList()) {
                l.leftGlyphs << glyph(name, side, l.windowText);
            }
            l.battery = m_root->property("arrivalBattery").toString();
            if (!l.battery.isEmpty()) {
                QVariant name;
                QMetaObject::invokeMethod(m_root, "batteryGlyph", Q_RETURN_ARG(QVariant, name), Q_ARG(QVariant, m_root->property("power")));
                l.batteryGlyph = glyph(name.toString(), 22 * l.right.height() / 48 * from->devicePixelRatio(), l.windowText);
            }
        });
        if (!shown) {
            m_unlock.endOverlay(u"no surfaces were made for it"_s);
        }
    }
    /// An icon as ThemeIcon draws it, `side` pixels across.
    QImage glyph(const QString &name, qreal side, const QColor &color)
    {
        if (name.isEmpty()) {
            return {};
        }
        if (!m_glyphs) {
            m_glyphs = new QQmlComponent(qmlEngine(m_root), this);
            m_glyphs->setData("import org.ticktock.themes\nThemeIcon {}", QUrl());
        }
        std::unique_ptr<QObject> icon(m_glyphs->create());
        if (!icon) {
            return {};
        }
        icon->setProperty("width", std::round(side));
        icon->setProperty("height", std::round(side));
        icon->setProperty("color", color);
        icon->setProperty("name", name);
        QImage image;
        QMetaObject::invokeMethod(icon.get(), "picture", Q_RETURN_ARG(QImage, image));
        return image;
    }
    void onOverlayEnded()
    {
        m_lockOverlay.hide();
        m_overlayPending = false;
        if (m_gettingReady) {
            getReady();
        }
        if (std::exchange(m_holding, false)) {
            QMetaObject::invokeMethod(m_root, "playArrival");
        }
    }
    /// The overlay goes when the arrival's first frame is on the desktop: when
    /// the frame after it has been drawn, since Qt draws that only once KWin
    /// has shown the one before (its frame callback). Both stand still.
    void handOver()
    {
        if (!m_holding) {
            return;
        }
        if (m_framesDrawn - m_framesAtReady >= 2) {
            m_unlock.endOverlay(u"handed over to the arrival"_s);
        } else {
            m_window->update();
        }
    }
    void onUnlockCalledOff()
    {
        const bool unseen = m_unlock.locked() && m_window->isVisible() && m_root->property("arriving").toBool();
        m_picture.stop();
        m_gettingReady = false;
        m_prepared = false;
        m_hideLater = false;
        if (unseen) {
            m_window->hide(); // for its one frame, as above
        }
        QMetaObject::invokeMethod(m_root, "endArrival");
        applyPresence();
    }
    void onArrivingChanged()
    {
        if (!m_root->property("arriving").toBool()) {
            unlockPicture = {};
            if (!m_preparing) {
                m_unlock.endOverlay(u"the arrival ended"_s);
            }
        }
    }

    void applyKeyboard()
    {
        // Keys reach an open pie (Esc, the arrows; rule 1.11), and the clock's
        // zoom keys while the pointer is over it (maintainer decision,
        // 2026-12-01). Both through the key catcher, a surface of its own that
        // is unmapped when neither holds, so the keyboard goes back to the app.
        // The Timepiece's own surface never takes the keyboard.
        qCDebug(lcTimepiece) << "pie open" << pieOpen() << openPie();
        // Also through a press or a drag: losing the key surface's focus in
        // the middle of one would cancel it (Qt cancels the press when the
        // application loses keyboard focus).
        const bool want = pieOpen() || m_root->property("wantsClockKeyboard").toBool() || m_root->property("pressing").toBool();
        if (want && !m_keys->isVisible()) {
            m_keys->show();
        } else if (!want && m_keys->isVisible()) {
            m_keys->hide();
        }
        applyInputRegion(); // commits the new interactivity too, in tests
    }

    void onTrayActivated(const QString &id)
    {
        m_lastTrayActivated = id;
    }

    /// Configure… in the Timepiece pie (rule 4.15): the Timepiece page of
    /// System Settings, at its Tray apps sub-page (tick-tock-themes'
    /// kcm_ticktock_timepiece, which pushes it when its arguments hold
    /// "tray-apps"); else the page alone in kcmshell6. Both take the module
    /// arguments as one space-separated `--args` value before the module.
    void openTraySettings()
    {
        const QStringList args{u"--args"_s, u"tray-apps"_s, u"kcm_ticktock_timepiece"_s};
        if (!QProcess::startDetached(u"systemsettings"_s, args) && !QProcess::startDetached(u"kcmshell6"_s, args)) {
            qCWarning(lcTimepiece) << "cannot open the tray settings: no systemsettings or kcmshell6";
        }
    }

    /// System Settings at Plasma's Notifications page (Tick-Tock
    /// Notifications has its own beside it), else the page alone in kcmshell6.
    void openNotificationSettings()
    {
        const QString page = u"kcm_notifications"_s;
        if (!QProcess::startDetached(u"systemsettings"_s, {page}) && !QProcess::startDetached(u"kcmshell6"_s, {page})) {
            qCWarning(lcTimepiece) << "cannot open the notification settings: no systemsettings or kcmshell6";
        }
    }

    /// A System Settings page an indicator pie asks for.
    void openSettings(const QString &page)
    {
        if (!QProcess::startDetached(u"systemsettings"_s, {page}) && !QProcess::startDetached(u"kcmshell6"_s, {page})) {
            qCWarning(lcTimepiece) << "cannot open" << page << ": no systemsettings or kcmshell6";
        }
    }

    /// Writes only what changed in The Timepiece itself (Move, Clock face,
    /// Always show, Size, Order). Writing everything it shows put values back
    /// over ones System Settings had just written and not yet been heard.
    void saveSettings()
    {
        const QVariantMap now = shownSettings();
        const QVariantMap before = std::exchange(m_shown, now);
        // Settings being applied from the file are not written back.
        if (m_root->property("applyingSettings").toBool() || now == before) {
            return;
        }
        TimepieceSettings &s = timepieceSettings();
        s.load();
        const auto changed = [&](const QString &key) {
            return now.value(key) != before.value(key);
        };
        if (changed(u"placement"_s)) {
            s.setPlacement(now.value(u"placement"_s).toString());
        }
        if (changed(u"face"_s)) {
            s.setFace(now.value(u"face"_s).toString());
        }
        if (changed(u"alwaysShow"_s)) {
            s.setAlwaysShow(now.value(u"alwaysShow"_s).toStringList());
        }
        if (changed(u"size"_s)) {
            s.setSize(now.value(u"size"_s).toString());
        }
        if (changed(u"iconOrder"_s)) {
            s.setIconOrder(now.value(u"iconOrder"_s).toStringList());
        }
        if (s.isSaveNeeded()) {
            s.save();
        }
    }

    QVariantMap shownSettings() const
    {
        return {{u"placement"_s, defaultPlacement()},
                {u"face"_s, face()},
                {u"alwaysShow"_s, m_root->property("alwaysShown").toStringList()},
                {u"size"_s, m_root->property("size").toString()},
                {u"iconOrder"_s, m_root->property("iconOrder").toStringList()}};
    }

Q_SIGNALS:
    /// Screen changed: The Timepiece moved to another output.
    void ScreenChanged(const QString &screen);

private Q_SLOTS:
    void onActivated(const QString &pie, const QVariant &path, const QString &actionType, const QVariant &args)
    {
        // PLACEHOLDER: logged, not run.
        m_lastActivated = u"%1:%2:%3"_s.arg(pie, path.toStringList().join(u'/'), actionType);
        // The action type at info; the path and args (network names, device
        // paths) only at debug.
        qCInfo(lcTimepiece).noquote() << "chosen" << pie << actionType;
        qCDebug(lcTimepiece).noquote() << "chosen" << m_lastActivated << args.toMap();
    }

private:
    /// The screen the call is about; none where it does not fit on it.
    static QScreen *screenOf(const UnlockCall &call)
    {
        for (QScreen *s : QGuiApplication::screens()) {
            if (s->name() == call.screen) {
                return call.fits(s->size()) ? s : nullptr;
            }
        }
        return nullptr;
    }
    void prepareArrival(const UnlockCall &call)
    {
        QScreen *from = screenOf(call);
        const QScreen *own = m_window->screen();
        if (!from || !own) {
            qCInfo(lcTimepiece) << "no arrival: the lock screen's places are on no screen here";
            return;
        }
        const QPointF corner = from->geometry().topLeft() - own->geometry().topLeft();
        const bool elsewhere = from != own;
        if (elsewhere) {
            auto *other = m_window->property("arrivalWindow").value<QQuickWindow *>();
            bindToScreen(other, from);
            other->setGeometry(from->geometry());
        }
        const QPointF middle = call.middle + corner;
        const QVariantMap start{{u"picture"_s, QVariantMap{{u"x"_s, middle.x()}, {u"y"_s, middle.y()}, {u"d"_s, call.diameter}}},
                                {u"left"_s, call.left.translated(corner)},
                                {u"right"_s, call.right.translated(corner)},
                                {u"still"_s, call.still},
                                {u"elsewhere"_s, elsewhere},
                                {u"corner"_s, corner}};
        const QImage image = unlockPicture; // an arrival this one takes over from lets go of its own
        QVariant ok;
        m_preparing = true; // that one ending is not this one's
        QMetaObject::invokeMethod(m_root, "prepareArrival", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, start));
        m_preparing = false;
        qCInfo(lcTimepiece) << "arriving from the lock screen on" << call.screen << (ok.toBool() ? "" : "left out: no clock to arrive at");
        if (ok.toBool()) {
            unlockPicture = image;
            showUnlockPicture();
        }
    }
    void showUnlockPicture()
    {
        m_root->setProperty("arrivalPicture", unlockPicture.isNull() ? QString() : u"image://icon/unlock-picture/%1"_s.arg(++m_pictures));
    }

    UnlockArrival m_unlock;
    UnlockCall m_coming; ///< What it gets ready for.
    QTimer m_picture; ///< How long the person's picture is waited for.
    bool m_gettingReady = false; ///< Unmapped until the arrival's first frame can be drawn.
    bool m_prepared = false; ///< prepareArrival() is done for it.
    bool m_preparing = false;
    LockscreenOverlayV1 m_overlayProtocol;
    LockOverlay m_lockOverlay{[this](wl_surface *surface) {
        m_overlayProtocol.allow(surface);
    }};
    bool m_overlayPending = false; ///< The overlay's first frame is not drawn yet.
    bool m_hideLater = false; ///< Unmapped for the arrival once the overlay is drawn.
    QQmlComponent *m_glyphs = nullptr;
    bool m_holding = false; ///< Unlocked, the arrival waits for the overlay to go.
    int m_framesAtReady = 0; ///< m_framesDrawn as the surface was mapped for the arrival.
    int m_pictures = 0;
    std::unique_ptr<KeyCatcher> m_keys;
    QQuickWindow *m_window;
    QQuickItem *m_root;
    QObject *m_controller;
    QObject *m_pie;
    QObject *m_controls;
    MediaWatcher *m_media;
    QVariant m_lastPresence, m_lastPlacement, m_lastFootprint, m_lastClockRect, m_lastRecallRect, m_lastMoveMs, m_lastMoveEasing; ///< As last announced.
    QTimer m_announce; ///< Coalesces the changes of one frame (scheduleAnnounce).
    QElapsedTimer m_announced; ///< Since the last announcement.
    WindowWatcher *m_watcher;
    TrayHost *m_tray;
    std::atomic_int m_framesDrawn = 0;
    QString m_presenceLine; ///< The last presence logged.
    QString m_lastActivated;
    QDBusServiceWatcher *m_notifications = nullptr;

    void callNotifications(const QString &method)
    {
        // Not waiting for the answer: tick-tock-notifications may not run,
        // and a QDBusInterface would block on introspecting it.
        const QDBusMessage call = QDBusMessage::createMethodCall(u"org.ticktock.Notifications"_s, u"/Notifications"_s, u"org.ticktock.Notifications"_s, method);
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [method](QDBusPendingCallWatcher *pending) {
            pending->deleteLater();
            if (pending->isError()) {
                qCInfo(lcTimepiece) << "recall:" << method << "not answered by tick-tock-notifications:" << pending->error().name();
            }
        });
    }
    QString m_lastTrayActivated;
    QVariantMap m_shown; ///< The settings as last seen in The Timepiece.
    quint64 m_recallGeneration = 0;
};

static int quitPipe[2] = {-1, -1};

static void onQuitSignal(int)
{
    const char byte = 1;
    [[maybe_unused]] const ssize_t written = ::write(quitPipe[1], &byte, 1);
}

/// Turns SIGTERM and SIGINT into QCoreApplication::quit() (the self-pipe way).
static void installQuitSignals()
{
    if (::pipe(quitPipe) != 0) {
        return;
    }
    auto *notifier = new QSocketNotifier(quitPipe[0], QSocketNotifier::Read, qApp);
    QObject::connect(notifier, &QSocketNotifier::activated, qApp, [] {
        qCInfo(lcTimepiece) << "quit signal received";
        QCoreApplication::quit();
    });
    struct sigaction action = {};
    action.sa_handler = onQuitSignal;
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
}

int main(int argc, char **argv)
{
    // --version and --help need no session (a check over SSH): without this,
    // Qt aborts for want of a display before the options are read.
    for (int i = 1; i < argc; ++i) {
        const QByteArrayView a(argv[i]);
        if (a == "--version" || a == "-v" || a == "--help" || a == "-h" || a == "--help-all") {
            qputenv("QT_QPA_PLATFORM", "offscreen");
        }
    }
    // Every surface here is translucent, composited over whatever is below:
    // text must not use subpixel anti-aliasing, whose colour fringes show on
    // the amber badge and over light windows (TP-13). Qt Quick's
    // distance-field text (Text.QtRendering) is subpixel by default; gray
    // here, for The Timepiece's own text and the pies' alike. A value set
    // in the environment wins.
    if (!qEnvironmentVariableIsSet("QSG_DISTANCEFIELD_ANTIALIASING")) {
        qputenv("QSG_DISTANCEFIELD_ANTIALIASING", "gray");
    }
    QGuiApplication app(argc, argv);
    app.setApplicationVersion(QStringLiteral(TICKTOCK_TIMEPIECE_VERSION));
    app.setApplicationName(u"tick-tock-timepiece"_s);
    app.setDesktopFileName(u"org.ticktock.Timepiece"_s);
    app.setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption placement(u"placement"_s, u"Default placement, for example bottom-center (rule 4.8); otherwise the saved one."_s, u"name"_s);
    QCommandLineOption rebead(u"rebead-ms"_s, u"How long an opened bead waits before folding back (tests)."_s, u"ms"_s);
    QCommandLineOption motion(u"motion"_s,
                              u"Effects speed, over the saved one: 1 is the standard look, 0 no animation (tests)."_s, u"scale"_s);
    QCommandLineOption moveModifier(u"move-modifier"_s,
                                    u"The modifier that moves The Timepiece with a press-drag (maintainer decision 35): meta or alt."_s, u"key"_s);
    parser.addOptions({placement, rebead, motion, moveModifier});
    parser.process(app);
#ifdef TICKTOCK_TIMEPIECE_HAS_KCRASH
    // Restarted after a crash, as tick-tock-home and plasmashell are (the
    // autostart unit has Restart=no). The placement and face are in
    // ticktockrc; the windows are read again at start. KCrash does not
    // restart a process that crashes at once after starting (no loop), and
    // DrKonqi still reports.
    // KCrash alone restarts for ever: after 3 restarts within 60 s this run
    // starts without AutoRestart, so the next crash stays down (DrKonqi still
    // reports). The restart times are kept in $XDG_RUNTIME_DIR/tick-tock/
    // tick-tock-timepiece.crashes (gone at logout).
    KCrash::initialize();
#ifdef TICKTOCK_TIMEPIECE_HAS_CRASHGUARD
    // tick-tock-pie-engine's guard, shared by every Tick-Tock program (SH-C2).
    const bool autoRestart = TickTock::CrashGuard::allowAutoRestart(u"timepiece"_s);
    if (!autoRestart) {
        qWarning("tick-tock-timepiece: restarted 3 times within 60 s after crashes: not restarting again");
    }
#else
    // The same rule and file as TickTock::CrashGuard, for a build without
    // tick-tock-pie-engine: never "/tick-tock" when XDG_RUNTIME_DIR is unset.
    bool autoRestart = true;
    if (qEnvironmentVariableIsSet("KCRASH_AUTO_RESTARTED")) {
        QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
        if (runtime.isEmpty()) {
            runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        }
        const QString dir = runtime + u"/tick-tock"_s;
        QDir().mkpath(dir);
        QFile file(dir + u"/tick-tock-timepiece.crashes"_s);
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        QList<qint64> times;
        if (file.open(QIODevice::ReadOnly)) {
            for (const QByteArray &line : file.readAll().split('\n')) {
                if (const qint64 t = line.toLongLong(); t > 0 && now - t < 60) {
                    times << t;
                }
            }
            file.close();
        }
        times << now;
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            for (qint64 t : std::as_const(times)) {
                file.write(QByteArray::number(t) + '\n');
            }
        }
        if (times.size() >= 3) {
            autoRestart = false;
            qWarning("tick-tock-timepiece: restarted %d times within 60 s after crashes: not restarting again", int(times.size()));
        }
    }
#endif
    KCrash::setFlags(autoRestart ? KCrash::AutoRestart : KCrash::CrashFlags());
#endif

    // SIGTERM and SIGINT (the session ending) leave the event loop, so the
    // exit order below runs (TP-17); without a handler the process would just die.
    installQuitSignals();
    // Before the QML: the pie engine's RememberedZoom reads ticktockrc once it is created.
    migrateClockZoom();
    migrateSettings();
    migratePieLayout();
    // Plasma's order of outputs, read before the first surface is made, so
    // it goes straight onto Plasma's primary output.
    OutputOrder outputOrder;
    outputOrder.waitForOrder();
    QQmlApplicationEngine engine;
    engine.addImageProvider(u"icon"_s, new IconProvider);
    engine.load(QUrl(u"qrc:/qt/qml/org/ticktock/timepiecehost/TimepieceSurface.qml"_s));
    if (engine.rootObjects().isEmpty()) {
        qCritical("tick-tock-timepiece: could not load the surface (are org.ticktock.timepiece, org.ticktock.pieengine and org.ticktock.controls installed?)");
        return 1;
    }
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QObject *controller = window->property("controller").value<QObject *>();
    auto *timepiece = window->property("timepiece").value<QQuickItem *>();
    {
        const TimepieceSettings &s = timepieceSettings();
        controller->setProperty("defaultPlacement", parser.isSet(placement) ? parser.value(placement) : s.placement());
        timepiece->setProperty("face", s.face());
        timepiece->setProperty("alwaysShown", s.alwaysShow());
        timepiece->setProperty("size", s.size());
        timepiece->setProperty("iconOrder", s.iconOrder());
        timepiece->setProperty("layouts", pieLayouts());
#ifdef TICKTOCK_TIMEPIECE_HAVE_FORMLAYOUTS
        timepiece->setProperty("formLayouts", QVariant::fromValue<QObject *>(new FormLayouts({}, timepiece)));
#endif
        applyTraySettings(timepiece);
    }
    // A tray app with no setting of its own shows as Plasma's system tray
    // has it (the maintainer, 2026-12-12), read live from Plasma's file.
    {
        auto *plasmaTray = new PlasmaTray(PlasmaTray::defaultPath(), &app);
        const auto give = [timepiece, plasmaTray] {
            const QVariantMap p = plasmaTray->settings();
            qCInfo(lcTimepiece).noquote() << "Plasma's system tray:"
                                << (p.isEmpty() ? u"none"_s
                                                : u"shown %1, hidden %2%3 (%4)"_s.arg(p.value(u"shown"_s).toStringList().size())
                                                      .arg(p.value(u"hidden"_s).toStringList().size())
                                                      .arg(p.value(u"showAll"_s).toBool() ? u", all shown"_s : QString(),
                                                           p.value(u"sources"_s).toStringList().join(u", "_s)));
            timepiece->setProperty("plasmaTray", p);
        };
        give();
        QObject::connect(plasmaTray, &PlasmaTray::changed, timepiece, give);
    }
    // The time as Plasma writes it, 12 or 24 hours (the maintainer,
    // 2026-12-16): its digital clock's own choice, else the region's, live.
    {
        auto *plasmaTime = new PlasmaTime(&app);
        const auto give = [timepiece, plasmaTime] {
            timepiece->setProperty("timeLocale", plasmaTime->locale());
            timepiece->setProperty("hourChoice", plasmaTime->choice());
            qCInfo(lcTimepiece).noquote() << "the time's format:" << plasmaTime->locale().name() << "hours:" << plasmaTime->choice();
        };
        give();
        QObject::connect(plasmaTime, &PlasmaTime::changed, timepiece, give);
    }
    if (parser.isSet(rebead)) {
        controller->setProperty("rebeadDelay", parser.value(rebead).toInt());
    }
    // The Timepiece's speed: [Timepiece] TimepieceSpeed, else the all-effects
    // factor (Plasma's kdeglobals [KDE] AnimationDurationFactor, else the
    // older [Animation] AllEffects in ticktockrc until MovedToPlasma), both
    // followed live; --motion overrides it.
    const bool motionGiven = parser.isSet(motion);
    if (motionGiven) {
        timepiece->setProperty("motionScale", parser.value(motion).toDouble());
        timepiece->setProperty("motionOverride", parser.value(motion).toDouble()); // the pies and controls too (tests)
    }
    // Decision 35, way 2: Meta, unless KWin's own Meta-drag takes the press
    // (docs/status.md records which one works); then Alt.
    const QString givenModifier = parser.isSet(moveModifier) ? parser.value(moveModifier) : QString();
    // Settings written elsewhere (System Settings, a script) apply live: read
    // the file again, apply what differs from what is shown, and save nothing
    // back meanwhile. Returns the properties that moved.
    const bool placementGiven = parser.isSet(placement);
    const auto applySettings = [timepiece, controller, placementGiven, motionGiven, givenModifier] {
        TimepieceSettings &s = timepieceSettings();
        s.load(); // reads the file again
        QStringList moved;
        const auto set = [&moved](QObject *o, const char *name, const QVariant &value, bool same) {
            if (!same) {
                o->setProperty(name, value);
                moved << QString::fromLatin1(name);
            }
        };
        timepiece->setProperty("applyingSettings", true);
        if (!placementGiven) {
            set(controller, "defaultPlacement", s.placement(), controller->property("defaultPlacement").toString() == s.placement());
        }
        set(timepiece, "face", s.face(), timepiece->property("face").toString() == s.face());
        set(timepiece, "alwaysShown", s.alwaysShow(), timepiece->property("alwaysShown").toStringList() == s.alwaysShow());
        set(timepiece, "size", s.size(), timepiece->property("size").toString() == s.size());
        set(timepiece, "iconOrder", s.iconOrder(), timepiece->property("iconOrder").toStringList() == s.iconOrder());
        const QVariantMap layouts = pieLayouts();
        set(timepiece, "layouts", layouts, QJsonObject::fromVariantMap(mapProperty(timepiece, "layouts")) == QJsonObject::fromVariantMap(layouts));
        timepiece->setProperty("applyingSettings", false);
        const QString key = givenModifier.isEmpty() ? s.moveModifier() : givenModifier;
        const int modifier = int(key == u"alt"_s ? Qt::AltModifier : Qt::MetaModifier);
        set(timepiece, "moveModifier", modifier, timepiece->property("moveModifier").toInt() == modifier);
        if (!motionGiven) {
            const QString speed = s.timepieceSpeed();
            const auto plasma = KSharedConfig::openConfig(u"kdeglobals"_s);
            plasma->reparseConfiguration();
            s.sharedConfig()->reparseConfiguration();
            const double scale = AnimationSpeed::effectFactor(speed, *plasma, *s.sharedConfig());
            if (timepiece->property("motionScale").toDouble() != scale) {
                timepiece->setProperty("motionScale", scale);
                moved << u"motionScale"_s;
                qCInfo(lcTimepiece) << "animation speed" << scale;
            }
        }
        return moved;
    };
    applySettings();
    {
        static KConfigWatcher::Ptr watcher = KConfigWatcher::create(timepieceSettings().sharedConfig());
        QObject::connect(watcher.data(), &KConfigWatcher::configChanged, timepiece, [applySettings, timepiece](const KConfigGroup &group) {
            const QString name = group.name();
            if ((name == u"Timepiece"_s && group.parent().name() == u"<default>"_s) || name == u"Layouts"_s || name == u"Animation"_s) {
                applySettings();
            }
            // [Timepiece][TrayApps] (and one app's group in it), written by
            // the Tray apps page of System Settings with Notify.
            if (name == u"TrayApps"_s || group.parent().name() == u"TrayApps"_s) {
                timepieceSettings().sharedConfig()->reparseConfiguration();
                applyTraySettings(timepiece);
            }
        });
    }
    {
        // Plasma's global animation speed, live (kdeglobals [KDE]).
        static KConfigWatcher::Ptr plasmaWatcher = KConfigWatcher::create(KSharedConfig::openConfig(u"kdeglobals"_s));
        QObject::connect(plasmaWatcher.data(), &KConfigWatcher::configChanged, timepiece, [applySettings](const KConfigGroup &group) {
            if (group.name() == u"KDE"_s) {
                applySettings();
            }
        });
    }
    QScreen *screen = outputOrder.preferredScreen();
    auto *layer = LayerShellQt::Window::get(window);
    layer->setCloseOnDismissed(false); // an output gone: mapped again on the next (applyScreen)
    bindToScreen(window, screen);
    window->setGeometry(screen->geometry());
    new SurfaceLog(window, u"The Timepiece"_s, [timepiece](qreal dpr) {
        timepiece->setProperty("devicePixelRatio", dpr);
    });

    layer->setLayer(LayerShellQt::Window::LayerTop);
    layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom | LayerShellQt::Window::AnchorLeft
                                                    | LayerShellQt::Window::AnchorRight));
    layer->setExclusiveZone(-1);
    layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
    // KWin takes the window type from the scope, and "show desktop" (the home
    // pie's Table) hides every window but the desktop and docks.
    layer->setScope(u"dock"_s);

    // The tray peek's surface (maintainer decision 39): the overlay layer,
    // above full-screen apps; the whole screen, taking input only on its
    // icons; never the keyboard.
    if (auto *peekWindow = window->property("peekWindow").value<QQuickWindow *>()) {
        auto *peekLayer = LayerShellQt::Window::get(peekWindow);
        peekLayer->setCloseOnDismissed(false);
        bindToScreen(peekWindow, screen);
        peekWindow->setGeometry(screen->geometry());
        new SurfaceLog(peekWindow, u"The tray peek"_s);
        peekLayer->setLayer(LayerShellQt::Window::LayerOverlay);
        peekLayer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom
                                                            | LayerShellQt::Window::AnchorLeft | LayerShellQt::Window::AnchorRight));
        peekLayer->setExclusiveZone(-1);
        peekLayer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        peekLayer->setScope(u"tick-tock-timepiece-peek"_s);
        QObject *peek = window->property("peek").value<QObject *>();
        const auto applyMask = [peekWindow, peek] {
            QRegion region;
            for (const QVariant &r : peek->property("rects").toList()) {
                region += r.toRectF().toAlignedRect();
            }
            peekWindow->setMask(region.isEmpty() ? QRegion(-1, -1, 1, 1) : region);
            commitWindowStateForTests(peekWindow);
        };
        QObject::connect(peekWindow, &QWindow::visibleChanged, peekWindow, applyMask);
        // When the icons change (after the event that changed them).
        auto *notifier = new QTimer(peekWindow);
        notifier->setSingleShot(true);
        notifier->setInterval(0);
        QObject::connect(notifier, &QTimer::timeout, peekWindow, applyMask);
        const int signal = peek->metaObject()->indexOfSignal("rectsChanged()");
        QObject::connect(peek, peek->metaObject()->method(signal), notifier, notifier->metaObject()->method(notifier->metaObject()->indexOfSlot("start()")));
        applyMask();
    }

    // Arriving after unlocking on another screen: as The Timepiece's own
    // surface, on that screen (bound there when it is needed), and no input.
    if (auto *arrivalWindow = window->property("arrivalWindow").value<QQuickWindow *>()) {
        auto *arrivalLayer = LayerShellQt::Window::get(arrivalWindow);
        arrivalLayer->setCloseOnDismissed(false);
        arrivalLayer->setLayer(LayerShellQt::Window::LayerTop);
        arrivalLayer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom
                                                               | LayerShellQt::Window::AnchorLeft | LayerShellQt::Window::AnchorRight));
        arrivalLayer->setExclusiveZone(-1);
        arrivalLayer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        arrivalLayer->setScope(u"dock"_s); // else KWin's Scale effect opens it
        arrivalWindow->setMask(QRegion(-1, -1, 1, 1));
    }

    MediaWatcher media;
    WindowWatcher watcher(&media);
    watcher.setOrigin(screen->geometry().topLeft());
    TrayHost tray;
    timepiece->setProperty("tray", QVariant::fromValue<QObject *>(&tray));
    // The clock's home pie from tick-tock-home, when it offers it (rule 4.2).
    // The overview button, through tick-tock-windows (rule 4.7).
    WindowsLink windows;
    timepiece->setProperty("windows", QVariant::fromValue<QObject *>(&windows));
    HomeLink home;
    home.setScreen(screen->geometry().topLeft(), screen->name());
    timepiece->setProperty("home", QVariant::fromValue<QObject *>(&home));

    // The status pie's bindings (rule 4.13).
    QList<QObject *> bindings;
    // NightLight: the pair binding for Night light's pad (rule 4.13).
    // InputVolume (controls#81): the microphone glyph's scroll and mute; an
    // older tick-tock-controls has none, and the glyph does not scroll.
    // KeyboardBrightness (missing tools 1, the maintainer approved 2026-12-22):
    // the Battery pie's second dial; an older tick-tock-controls has none.
    for (const char *type : {"OutputVolume", "InputVolume", "ScreenBrightness", "KeyboardBrightness", "NightLight"}) {
        QQmlComponent component(&engine);
        component.setData("import org.ticktock.controls.desktop\n" + QByteArray(type) + " {}\n", QUrl());
        if (QObject *b = component.create()) {
            b->setParent(&app);
            bindings << b;
        } else {
            qCWarning(lcTimepiece) << "no" << type << "binding (is org.ticktock.controls.desktop installed?):" << component.errorString().trimmed();
        }
    }
    // The controls' animation speed (tick-tock-controls' AnimationSpeed,
    // which reads ticktockrc and follows it live), when installed.
    {
        QQmlComponent component(&engine);
        component.setData("import QtQml\nimport org.ticktock.controls.desktop\n"
                          "Binding { property: \"controlsMotionScale\"; value: AnimationSpeed.motionScale }\n",
                          QUrl());
        if (QObject *b = component.createWithInitialProperties({{u"target"_s, QVariant::fromValue<QObject *>(timepiece)}})) {
            b->setParent(&app);
        } else {
            qCWarning(lcTimepiece) << "no AnimationSpeed (tick-tock-controls before #24?); the controls keep the standard speed:"
                                   << component.errorString().trimmed();
        }
    }
    auto *hideDelay = new HideDelayBinding(&app);
    bindings << new DoNotDisturbBinding(&app) << new NightLightSwitch(&app) << hideDelay;
    // The Timepiece pie's Accessibility ring (missing tools 19).
    bindings << new ScreenReaderBinding(&app) << new EffectBinding(u"zoom"_s, u"Zoom"_s, u"zoom"_s, &app)
             << new EffectBinding(u"invert-colors"_s, u"Invert colors"_s, u"invert"_s, &app) << new StickyKeysBinding(&app);
    // KConfig sends its notification asynchronously, and a writer that exits
    // at once (kwriteconfig6 --notify, a script) can lose it
    // (tick-tock-table#117). So each fan reads the file again just before it
    // opens: what it shows, and what a pick in it writes back (Always show,
    // Order), starts from the file, not from a value left stale.
    new SignalRelay(timepiece, SIGNAL(fanOpening(QString)), [applySettings, hideDelay] {
        if (const QStringList moved = applySettings(); !moved.isEmpty()) {
            qCInfo(lcTimepiece).noquote() << "ticktockrc changed with no notification heard:" << moved.join(u' ');
        }
        hideDelay->reread();
    });
    PowerStatus power;
    timepiece->setProperty("power", QVariant::fromValue<QObject *>(&power));
    NetworkStatus network;
    timepiece->setProperty("network", QVariant::fromValue<QObject *>(&network));
    BluetoothStatus bluetooth;
    timepiece->setProperty("bluetooth", QVariant::fromValue<QObject *>(&bluetooth));
    KeyboardLayouts layouts; // the layout glyph (missing tools 5)
    timepiece->setProperty("keyboardLayouts", QVariant::fromValue<QObject *>(&layouts));
    OnScreenKeyboard onScreenKeyboard; // the on-screen keyboard glyph (missing tools 13)
    timepiece->setProperty("onScreenKeyboard", QVariant::fromValue<QObject *>(&onScreenKeyboard));
    Vaults vaults; // the vault glyph (missing tools 18)
    timepiece->setProperty("vaults", QVariant::fromValue<QObject *>(&vaults));
#ifdef TICKTOCK_TIMEPIECE_HAVE_PRINTING
    PrintJobs printJobs; // the printer glyph (missing tools 17)
    timepiece->setProperty("printJobs", QVariant::fromValue<QObject *>(&printJobs));
#endif
#ifdef TICKTOCK_TIMEPIECE_HAVE_MICROPHONE
    MicrophoneStatus microphone;
    AudioDevices audio;
    timepiece->setProperty("audio", QVariant::fromValue<QObject *>(&audio));
    bindings << new MuteBinding(u"output-mute"_s, &audio, false, &audio) << new MuteBinding(u"input-mute"_s, &audio, true, &audio);
    timepiece->setProperty("microphone", QVariant::fromValue<QObject *>(&microphone));
    CaptureStatus capture; // the camera and screen glyphs (missing tools 9, 10)
    timepiece->setProperty("capture", QVariant::fromValue<QObject *>(&capture));
#endif
#ifdef TICKTOCK_TIMEPIECE_HAVE_DISPLAY
    DisplayLayout display; // the Display list on a held Brightness (missing tools 14)
    timepiece->setProperty("display", QVariant::fromValue<QObject *>(&display));
#endif
#ifdef TICKTOCK_TIMEPIECE_HAVE_DEVICES
    RemovableDevices devices; // the devices glyph and pie (the maintainer, 2026-12-22)
    timepiece->setProperty("devices", QVariant::fromValue<QObject *>(&devices));
#endif
    // Keep awake, the Battery pie's flip (missing tools 11).
    bindings << new KeepAwakeBinding(&power, &power);
    // Wi-Fi and Bluetooth are flip slices (maintainer decision 31).
    bindings << new WifiBinding(&network, &network) << new BluetoothBinding(&bluetooth, &bluetooth);
    // Airplane mode and the hotspot, the Network pie's flips (missing tools
    // 6 and 7, the maintainer approved 2026-12-22).
    bindings << new AirplaneBinding(&network, &bluetooth, &network) << new HotspotBinding(&network, &network);
    timepiece->setProperty("bindings", QVariant::fromValue(bindings));
    // Scrolling over the volume glyph steps as Plasma's volume applet does
    // (the maintainer, 2026-12-13): the step and the raised maximum from
    // Plasma's audio settings (plasmaparc, [General] VolumeStep and
    // RaiseMaximumVolume), followed live.
    {
        static KSharedConfig::Ptr parc = KSharedConfig::openConfig(u"plasmaparc"_s);
        const auto applyParc = [timepiece] {
            parc->reparseConfiguration();
            const KConfigGroup general = parc->group(u"General"_s);
            const int step = general.readEntry("VolumeStep", 5);
            timepiece->setProperty("volumeStep", step > 0 && step <= 100 ? step : 5);
            timepiece->setProperty("volumeRaiseMaximum", general.readEntry("RaiseMaximumVolume", false));
        };
        applyParc();
        static KConfigWatcher::Ptr parcWatcher = KConfigWatcher::create(parc);
        QObject::connect(parcWatcher.data(), &KConfigWatcher::configChanged, timepiece, applyParc);
    }

    // The Calendar slice's holidays and events (missing tools 24, decided by
    // the maintainer 2026-12-22): tick-tock-controls' PlasmaCalendarEvents, on
    // the plugins Plasma's Digital Clock shows (its enabledCalendarPlugins),
    // read again as the Timepiece pie opens; with no clock, holidays and KDE
    // PIM's events where installed. An older tick-tock-controls has neither
    // the source nor the calendar: the month then shows without events, or
    // the slice is dimmed.
    if (auto *controls = timepiece->property("controls").value<QObject *>(); controls && controls->metaObject()->indexOfProperty("calendarSource") >= 0) {
        QQmlComponent component(&engine);
        component.setData("import org.ticktock.controls.desktop\nPlasmaCalendarEvents {}\n", QUrl());
        if (QObject *events = component.create()) {
            events->setParent(&app);
            controls->setProperty("calendarSource", QVariant::fromValue(events));
            const auto applyPlugins = [events] {
                const QStringList plugins = PlasmaTime::calendarPlugins(PlasmaTray::defaultPath()).value_or(QStringList{u"holidaysevents"_s, u"pimevents"_s});
                if (const QVariant now = events->property("plugins"); now.isNull() || now.toStringList() != plugins) {
                    events->setProperty("plugins", plugins);
                    qCInfo(lcTimepiece).noquote() << "calendar events from:" << (plugins.isEmpty() ? u"none"_s : plugins.join(u", "_s));
                }
            };
            applyPlugins();
            new SignalRelay(timepiece, SIGNAL(fanOpening(QString)), applyPlugins);
        } else {
            qCInfo(lcTimepiece) << "no calendar events (tick-tock-controls before the calendar?):" << component.errorString().trimmed();
        }
    }

    // Music in the home fan, as in tick-tock-home's pie (homemusic.h). After
    // the bindings, which it adds to.
    HomeMusic homeMusic(&engine, timepiece, &home);

    auto host = std::make_unique<TimepieceHost>(window, &media, &watcher, &tray);

    // A display change (a monitor plugged in beside the laptop, a new primary
    // in Plasma's output order, an unplug) moves the origin of the window
    // rectangles, home's screen and the surfaces' output (TP-18).
    const auto applyScreen = [window, &watcher, &home, hostPtr = host.get()](QScreen *s) {
        if (!s) {
            return;
        }
        if (window->screen() != s || boundScreen(window) != s) {
            // Made anew on another output: The Timepiece takes its place
            // there and fades in, never sliding across (enterSurface).
            if (bindToScreen(window, s)) {
                if (auto *root = window->property("timepiece").value<QQuickItem *>()) {
                    QMetaObject::invokeMethod(root, "enterSurface");
                }
            }
            if (auto *peekWindow = window->property("peekWindow").value<QQuickWindow *>()) {
                bindToScreen(peekWindow, s);
            }
            hostPtr->followScreen(s);
        }
        window->setGeometry(s->geometry());
        if (auto *peekWindow = window->property("peekWindow").value<QQuickWindow *>()) {
            peekWindow->setGeometry(s->geometry());
        }
        watcher.setOrigin(s->geometry().topLeft());
        home.setScreen(s->geometry().topLeft(), s->name());
        qCInfo(lcTimepiece) << "screen" << s->name() << s->geometry();
    };
    const auto applyPreferred = [applyScreen, &outputOrder] {
        applyScreen(outputOrder.preferredScreen());
    };
    const auto watchGeometry = [window, applyPreferred](QScreen *s) {
        QObject::connect(s, &QScreen::geometryChanged, window, applyPreferred);
    };
    for (QScreen *s : QGuiApplication::screens()) {
        watchGeometry(s);
    }
    QObject::connect(&app, &QGuiApplication::screenAdded, window, [watchGeometry, applyPreferred](QScreen *s) {
        watchGeometry(s);
        applyPreferred(); // Plasma's primary may be the one just added
    });
    QObject::connect(&app, &QGuiApplication::screenRemoved, window, applyPreferred);
    QObject::connect(&app, &QGuiApplication::primaryScreenChanged, window, applyPreferred);
    QObject::connect(&outputOrder, &OutputOrder::orderChanged, window, applyPreferred);

    auto bus = QDBusConnection::sessionBus();
    bool registered = bus.registerObject(u"/Timepiece"_s, host.get(), QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSignals);
    // After a crash KCrash starts this run while the crashed one may still own
    // the name for a moment: wait for it to go, up to 10 s.
    for (int i = 0; registered && i < 50 && !bus.registerService(u"org.ticktock.Timepiece"_s); ++i) {
        registered = i < 49;
        QThread::msleep(200);
    }
    if (!registered) {
        qWarning("tick-tock-timepiece: cannot register on the session bus: %s", qPrintable(bus.lastError().message()));
    }

    if (controller->property("presence").toString() != u"behind"_s) {
        window->show();
    }
    const int result = app.exec();

    // Exit order (TP-17): the QML and everything bound to the objects above go
    // first, while those objects still live; the engine is declared before
    // them and would outlive them. The host watches the window: it goes first.
    bus.unregisterObject(u"/Timepiece"_s);
    host.reset();
    qDeleteAll(engine.rootObjects());
    qDeleteAll(bindings);
    return result;
}

#include "main.moc"
