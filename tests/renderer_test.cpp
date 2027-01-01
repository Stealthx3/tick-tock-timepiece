// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Timepiece.qml with windows reported by hand (offscreen): it sits at bottom
// center with the clock in the middle and a status band beside it; the status
// pie and the clock's home fan open from them; a window over it makes it
// dodge, a maximized one makes it a bead.

#include <QAccessible>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainterPath>
#include <QPointer>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlListReference>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtQuickTest/quicktest.h>
#include <QDir>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryFile>
#ifdef TICKTOCK_TIMEPIECE_HAVE_FORMLAYOUTS
#include "formlayouts.h"
#endif
#include <QRegularExpression>
#include <QTest>
#include <QThread>
#include <QTouchEvent>
#include <QtMath>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace
{
QVariantMap window(const QString &id, QRectF r, bool maximized = false)
{
    return {{QStringLiteral("id"), id},
            {QStringLiteral("x"), r.x()},
            {QStringLiteral("y"), r.y()},
            {QStringLiteral("width"), r.width()},
            {QStringLiteral("height"), r.height()},
            {QStringLiteral("maximized"), maximized},
            {QStringLiteral("stacking"), 1}};
}
// The status band beside its icons: a click there opens the status pie, one
// on an icon that indicator's own pie.
QPointF bandPoint(const QRectF &r)
{
    return r.width() >= r.height() ? QPointF(r.x() + 3, r.center().y()) : QPointF(r.center().x(), r.y() + 3);
}
QPointF center(const QRectF &r)
{
    return r.center();
}
// A point that aims the slice named `label` in the newest open level.
QPoint slicePoint(QObject *pie, const QString &label)
{
    const QVariantMap l = pie->property("levels").toList().last().toMap();
    const QVariantList slices = l.value(QStringLiteral("slices")).toList();
    for (int i = 0; i < slices.size(); ++i) {
        const QVariantMap sl = slices.at(i).toMap();
        if (sl.value(QStringLiteral("label")).toString() != label) {
            continue;
        }
        const double x = l.value(QStringLiteral("x")).toDouble(), y = l.value(QStringLiteral("y")).toDouble();
        if (l.value(QStringLiteral("form")).toInt() == 3) {
            return QPoint(int(x + 20), int(y + l.value(QStringLiteral("rowHeight")).toDouble() * (i + 0.5)));
        }
        const double r = (l.value(QStringLiteral("innerRadius")).toDouble() + l.value(QStringLiteral("radius")).toDouble()) / 2;
        const double a = sl.value(QStringLiteral("center")).toDouble() * M_PI / 180;
        return QPoint(int(x + r * std::sin(a)), int(y - r * std::cos(a)));
    }
    return {};
}
// An item by objectName in the visual tree (delegates are not QObject children).
QQuickItem *findItem(QQuickItem *root, const QString &name)
{
    if (!root) {
        return nullptr;
    }
    if (root->objectName() == name) {
        return root;
    }
    for (QQuickItem *child : root->childItems()) {
        if (QQuickItem *found = findItem(child, name)) {
            return found;
        }
    }
    return nullptr;
}
QStringList labels(QObject *pie)
{
    QStringList out;
    for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
        out << v.toMap().value(QStringLiteral("label")).toString();
    }
    return out;
}
// The ink of a Text item's glyphs, in its own coordinates: the bounds of
// their outlines, unhinted, as the distance-field text draws them.
// QFontMetricsF::tightBoundingRect rounds each glyph's box out to whole
// pixels, which at the 4 to 5 px of the smallest clock adds up to 2 px to the
// width and height (Sora's "00:00" at 5 px: 17 x 6 against 15.2 x 3.8).
QRectF inkOf(QQuickItem *text)
{
    QFont font = text->property("font").value<QFont>();
    font.setHintingPreference(QFont::PreferNoHinting);
    QPainterPath outline;
    outline.addText(0, 0, font, text->property("text").toString());
    return outline.boundingRect().translated(0, text->baselineOffset());
}
/// A finger on the window, and a second one.
class Finger
{
public:
    explicit Finger(QQuickWindow *window)
        : m_window(window)
        , m_screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen))
    {
    }
    void press(QPoint p)
    {
        QTest::touchEvent(m_window, m_screen.get()).press(0, p);
        m_at = p;
        QTest::qWait(20);
    }
    void move(QPoint p)
    {
        const QPoint from = m_at;
        for (int i = 1; i <= 6; ++i) {
            m_at = from + (p - from) * i / 6;
            QTest::touchEvent(m_window, m_screen.get()).move(0, m_at);
            QTest::qWait(10);
        }
        QTest::qWait(30); // Qt Quick gives a finger's moves on with the next frame
    }
    void lift()
    {
        QTest::touchEvent(m_window, m_screen.get()).release(0, m_at);
        QTest::qWait(20);
    }
    void tap(QPoint p)
    {
        press(p);
        lift();
    }
    void second(QPoint p)
    {
        QTest::touchEvent(m_window, m_screen.get()).move(0, m_at).press(1, p);
        m_second = p;
        QTest::qWait(20);
    }
    void both(QPoint a, QPoint b)
    {
        QTest::touchEvent(m_window, m_screen.get()).press(0, a).press(1, b);
        m_at = a;
        m_second = b;
        QTest::qWait(20);
    }
    void pinch(QPoint a, QPoint b)
    {
        const QPoint fromA = m_at, fromB = m_second;
        for (int i = 1; i <= 10; ++i) {
            m_at = fromA + (a - fromA) * i / 10;
            m_second = fromB + (b - fromB) * i / 10;
            QTest::touchEvent(m_window, m_screen.get()).move(0, m_at).move(1, m_second);
            QTest::qWait(10);
        }
        QTest::qWait(30);
    }
    void liftBoth()
    {
        QTest::touchEvent(m_window, m_screen.get()).move(0, m_at).release(1, m_second);
        QTest::qWait(20);
        lift();
    }
    /// The compositor takes the touch, as KWin does for a swipe of its own.
    void lose()
    {
        QTouchEvent cancel(QEvent::TouchCancel, m_screen.get());
        QCoreApplication::sendEvent(m_window, &cancel);
        QTest::qWait(20);
    }

private:
    QQuickWindow *m_window;
    std::unique_ptr<QPointingDevice> m_screen;
    QPoint m_at;
    QPoint m_second;
};
} // namespace

/// A picture of the window for the maintainer, when TICKTOCK_TEST_KEEP
/// names a folder: <folder>/renderer/<name>.png. Nothing otherwise.
void keepPicture(QQuickWindow *w, const QString &name)
{
    const QString dir = qEnvironmentVariable("TICKTOCK_TEST_KEEP");
    if (dir.isEmpty() || !w) {
        return;
    }
    QDir().mkpath(dir + QStringLiteral("/renderer"));
    QTest::qWait(300); // the pie's opening has settled
    w->grabWindow().save(dir + QStringLiteral("/renderer/") + name + QStringLiteral(".png"));
}

class RendererTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        // A binding loop leaves values behind that are no longer true (the
        // stale segments of 2026-12-16): any one fails the test it shows in.
        QTest::failOnWarning(QRegularExpression(QStringLiteral("Binding loop detected")));
        m_component.reset(new QQmlComponent(&m_engine));
        m_component->setData(R"(
            import QtQuick
            import org.ticktock.timepiece
            import org.ticktock.controls
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: tp
                property alias view: view
                property alias tray: fakeTray
                property alias power: fakePower
                property alias network: fakeNetwork
                property alias bluetooth: fakeBluetooth
                property alias microphone: fakeMicrophone
                property alias printJobs: fakePrintJobs
                property alias vaults: fakeVaults
                // Print jobs and Plasma Vaults as the host provides them (printjobs.h, vaults.h).
                QtObject {
                    id: fakePrintJobs
                    property bool available: true
                    property var jobs: []
                    property var cancelled: []
                    function cancel(id, printer) { cancelled = cancelled.concat([printer + "/" + id]) }
                }
                QtObject {
                    id: fakeVaults
                    property bool available: true
                    property var vaults: []
                    property var calls: []
                    function open(d) { calls = calls.concat(["open " + d]) }
                    function lock(d) { calls = calls.concat(["lock " + d]) }
                    function lockAll() { calls = calls.concat(["lockAll"]) }
                    function showInFileManager(d) { calls = calls.concat(["files " + d]) }
                }
                property alias display: fakeDisplay
                // The screens' layout as the host provides it (displaylayout.h).
                QtObject {
                    id: fakeDisplay
                    property bool available: true
                    property int screens: 2
                    property string mode: "extend"
                    property bool canRotate: true
                    property bool rotationLocked: false
                    function setMode(m) { mode = m }
                    function setRotationLocked(on) { rotationLocked = on }
                }
                property alias onScreenKeyboard: fakeKeyboard
                // KWin's on-screen keyboard as the host provides it (onscreenkeyboard.h).
                QtObject {
                    id: fakeKeyboard
                    property bool available: true
                    property bool visible: false
                    property int mode: 1
                    property bool tabletMode: false
                    function show() { visible = true }
                    function hide() { visible = false }
                    function setMode(m) { mode = m }
                }
                property alias capture: fakeCapture
                // The camera and the screen as the host provides them (capturestatus.h).
                QtObject {
                    id: fakeCapture
                    property bool available: true
                    property var cameraApps: []
                    property var screenApps: []
                }
                property alias layouts: fakeLayouts
                // KWin's keyboard layouts as the host provides them (keyboardlayouts.h).
                QtObject {
                    id: fakeLayouts
                    property bool available: true
                    property var layouts: [{ code: "us", name: "English" }, { code: "de", name: "German" }]
                    property int current: 0
                    property var chosen: []
                    function setLayout(i) { chosen = chosen.concat([i]); current = i }
                    function next() { current = (current + 1) % layouts.length }
                }
                property alias devices: fakeDevices
                // Removable devices as the host provides them (removabledevices.h).
                QtObject {
                    id: fakeDevices
                    property var devices: []
                    property var calls: []
                    function open(id) { calls = calls.concat(["open " + id]) }
                    function mount(id) { calls = calls.concat(["mount " + id]) }
                    function unmount(id) { calls = calls.concat(["unmount " + id]) }
                    function safelyRemove(id) { calls = calls.concat(["remove " + id]) }
                    function refresh() {}
                }
                // PipeWire capture as the host provides it (microphonestatus.h).
                QtObject {
                    id: fakeMicrophone
                    property bool available: true
                    property bool inUse: false
                    property var apps: []
                }
                // NetworkManager and BlueZ as the host provides them (statussources.h).
                QtObject {
                    id: fakeNetwork
                    property bool available: true
                    property bool wifiEnabled: true
                    property string wifiName: "Home"
                    property bool offline: false
                    property bool vpn: false
                    property string vpnName: ""
                    property bool hasWifi: false
                    property bool hasWired: false
                    property bool wired: false
                    property string lastConnect
                    // scan() empties the list until answerScan() (open point 46).
                    property var networks: []
                    property bool scanning: false
                    property int scans: 0
                    property int wifiStrength: -1
                    function scan() { scans++; scanning = true; networks = [] }
                    function answerScan() {
                        scanning = false
                        networks = [{ ssid: "Home", strength: 80, secured: true, active: true, known: true },
                                    { ssid: "Cafe", strength: 40, secured: false, active: false, known: false }]
                    }
                    function connectTo(ssid) { lastConnect = ssid }
                    // Missing tools 7 and 8: the hotspot and the saved VPNs.
                    property bool hotspot: false
                    property string hotspotName: "Desk-hotspot"
                    property string hotspotPassword: "0123ABCD"
                    property var vpnConnections: []
                    property int vpnReads: 0
                    property string lastActivated
                    function readVpns() { vpnReads++ }
                    function activate(path) { lastActivated = path }
                }
                QtObject {
                    id: fakeBluetooth
                    property bool available: true
                    property bool powered: true
                    property var connected: ["Headset"]
                    property var devices: [{ path: "/org/bluez/hci0/dev_1", name: "Headset", connected: true },
                                           { path: "/org/bluez/hci0/dev_2", name: "Mouse", connected: false }]
                    property string lastToggled
                    function toggleDevice(path) { lastToggled = path }
                }
                // The status pie's bindings as the host provides them (main.cpp).
                property list<QtObject> testBindings: [
                    MemoryBinding { objectName: "volume"; bindingId: "output-volume"; toggleBindingId: "output-mute"; current: 0.5; step: 0.02; page: 0.1; unit: "%"; hasToggle: true },
                    MemoryBinding { objectName: "brightness"; bindingId: "screen-brightness"; current: 0.6; step: 0.05; unit: "%" },
                    MemoryBinding { objectName: "dnd"; bindingId: "do-not-disturb"; current: 0; step: 1 },
                    MemoryBinding { objectName: "nightlight"; bindingId: "night-light-on"; current: 1; step: 1 },
                    MemoryBinding { objectName: "keyboard"; bindingId: "keyboard-brightness"; current: 0.5; step: 0.5; unit: "%"; present: true },
                    MemoryBinding { objectName: "awake"; bindingId: "keep-awake"; current: 0; step: 1 },
                    MemoryBinding { objectName: "airplane"; bindingId: "airplane-mode"; current: 0; step: 1; present: true },
                    MemoryBinding { objectName: "hotspot"; bindingId: "hotspot"; current: 1; step: 1; present: true }
                ]
                // Power profiles as the host provides them (statusbindings.h).
                QtObject {
                    id: fakePower
                    property var profiles: ["power-saver", "balanced", "performance"]
                    property string activeProfile: "balanced"
                    property int percentage: 81
                    property bool charging: false
                    property bool low: false
                    property bool keepAwake: false
                    property var inhibitors: []
                    property int health: -1
                    property var batteries: []
                    property int refreshes: 0
                    function setProfile(p) { activeProfile = p }
                    function setKeepAwake(on) { keepAwake = on }
                    function refresh() { refreshes++ }
                }
                TimepieceController { id: tp }
                Timepiece { id: view; anchors.fill: parent; controller: tp; motionScale: 0; motionOverride: 0; tray: fakeTray }
                // A tray as the host provides it (trayhost.h), with one app asking for attention.
                QtObject {
                    id: fakeTray
                    property var items: [{ id: "app/StatusNotifierItem", title: "App", icon: "", status: "NeedsAttention", itemIsMenu: false }]
                    property string lastActivated
                    property string lastEvent
                    function menuJson(id) {
                        return JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: "app", label: "App", description: "Needs attention", items: [
                            { id: "m1", label: "Open", action: { type: "tray.menu", args: { item: id, id: "1" } } },
                            { id: "m2", label: "Mute", control: { type: "flip" }, checked: false, action: { type: "tray.menu", args: { item: id, id: "2" } } } ] } })
                    }
                    function activate(id, x, y) { lastActivated = id }
                    function menuEvent(id, menuId) { lastEvent = id + ":" + menuId }
                    // An app that changes its menu while its pie is open.
                    signal menuChanged(string id, string json, var slices)
                    property string followed
                    property string switched
                    function followMenu(id) { followed = id }
                    function unfollowMenu() { followed = "" }
                    function menuSwitched(args, checked) { switched = args.id + ":" + checked }
                    // The menu without blocking, as TrayHost reads it (open
                    // point 23): answered on the next pass of the event loop,
                    // or held until answer() when holdAnswer is set.
                    signal menuReady(string id, string json)
                    property bool holdAnswer: false
                    property string noMenuFor
                    property string asked
                    function requestMenu(id) { asked = id; if (!holdAnswer) Qt.callLater(answer) }
                    function answer() { menuReady(asked, asked === noMenuFor ? "" : menuJson(asked)) }
                }
            }
        )", QUrl(QStringLiteral("file:///timepiece_renderer_test.qml")));
        m_root.reset(m_component->create());
        QVERIFY2(m_root, qPrintable(m_component->errorString()));
        m_controller = m_root->property("controller").value<QObject *>();
        m_view = m_root->property("view").value<QQuickItem *>();
        QVERIFY(m_controller && m_view);
        QVERIFY(QTest::qWaitForWindowExposed(qobject_cast<QQuickWindow *>(m_root.data())));
        QTRY_COMPARE(m_view->width(), 1280.0);
    }

    void restsAtBottomCenterWithAStatusBand()
    {
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("placed"));
        QCOMPARE(m_controller->property("placement").toString(), QStringLiteral("bottom-center"));
        const QRectF clock = m_view->property("clockRect").toRectF();
        const QRectF band = m_view->property("statusBandRect").toRectF();
        const QRectF fp = m_controller->property("footprint").toRectF();
        // Centered, the clock is in the middle (rule 4.8), on the bottom edge.
        QCOMPARE(clock.center().x(), 640.0);
        QVERIFY(fp.bottom() <= 800 && fp.bottom() > 780);
        QVERIFY(!band.isEmpty());
        QVERIFY(band.right() <= clock.left());
        QVERIFY(fp.contains(band) && fp.contains(clock));
        // It takes input only where it is.
        QCOMPARE(m_view->property("inputRegion").toRectF(), fp);

        if (const QByteArray out = qgetenv("TICKTOCK_TIMEPIECE_SNAPSHOT"); !out.isEmpty()) {
            auto *w = qobject_cast<QQuickWindow *>(m_root.data());
            QVERIFY(QTest::qWaitForWindowExposed(w));
            QTest::qWait(50);
            QVERIFY(w->grabWindow().save(QString::fromLocal8Bit(out) + QStringLiteral("-rest.png")));
        }
    }

    // tick-tock-pie-engine#35: only one pie is open at a time across the
    // session, so another program's pie closes this one (closed(Dismissed),
    // nothing run), a control open in it too. The Timepiece lets go of
    // everything: the whole-surface input, the held state, the pie's name.
    void closedFromElsewhereLetsGo()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QObject *controls = m_view->property("controls").value<QObject *>();
        const QRectF resting = m_view->property("inputRegion").toRectF();
        QSignalSpy activated(m_view, SIGNAL(activated(QString, QVariant, QString, QVariant)));
        const auto closedElsewhere = [&] {
            QMetaObject::invokeMethod(pie, "dismiss"); // what the engine does for another pie: closed(Dismissed)
            QVERIFY(!pie->property("open").toBool());
            QCOMPARE(m_view->property("openPie").toString(), QString());
            QVERIFY(!m_view->property("pieOpen").toBool());
            QVERIFY(!m_controller->property("held").toBool());
            QVERIFY(!controls->property("controlActive").toBool());
            QCOMPARE(m_view->property("inputRegion").toRectF(), resting);
            QCOMPARE(activated.size(), 0);
        };
        // The home fan, held by a press on the clock.
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mouseMove(w, clock);
        QTest::mousePress(w, Qt::LeftButton, {}, clock);
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(m_view->property("inputRegion").toRectF(), QRectF(0, 0, 1280, 800));
        closedElsewhere();
        QTest::mouseRelease(w, Qt::LeftButton, {}, clock); // the release after it runs nothing
        QVERIFY(!pie->property("open").toBool());
        QCOMPARE(activated.size(), 0);
        // The status fan.
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        QTest::mouseMove(w, band);
        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        QVERIFY(pie->property("open").toBool());
        closedElsewhere();
        // Clicking the band again opens it as usual.
        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("status"));
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // LW-11: in a corner placement, the status fan's eight slices do not fit
    // a quarter at the engine's minimum slice arc (pie-engine#99's
    // fanFormFor), so from the band it opens as the edge's half fan (shifted
    // along the edge to lie whole on screen); the clock's home fan there
    // stays a quarter fan (rule 4.2). Three slices keep the quarter, four
    // (22.5 degrees each, under the engine's 30) take the half fan.
    void cornerBandFanIsAHalfFan()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-right"));
        QTRY_COMPARE(m_controller->property("placement").toString(), QStringLiteral("bottom-right"));
        QVERIFY(QQuickTest::qWaitForPolish(w));
        QTest::mouseClick(w, Qt::LeftButton, {}, bandPoint(m_view->property("statusBandRect").toRectF()).toPoint());
        QVERIFY(pie->property("open").toBool());
        QVariantMap level = pie->property("levels").toList().first().toMap();
        QCOMPARE(level.value(QStringLiteral("slices")).toList().size(), 8);
        QCOMPARE(level.value(QStringLiteral("form")).toInt(), 1); // EdgeFan
        const double radius = level.value(QStringLiteral("radius")).toDouble();
        const double x = level.value(QStringLiteral("x")).toDouble();
        QVERIFY2(x + radius <= w->width() + 0.5, qPrintable(QString::number(x + radius)));
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
        QTest::mouseClick(w, Qt::LeftButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        QVERIFY(pie->property("open").toBool());
        level = pie->property("levels").toList().first().toMap();
        QCOMPARE(level.value(QStringLiteral("form")).toInt(), 2); // CornerFan
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
        // A tray app's menu from its band, with three and then four slices.
        const auto appMenu = [](int n) {
            QJsonArray items;
            for (int i = 0; i < n; ++i) {
                items.append(QJsonObject{{QStringLiteral("id"), QStringLiteral("m%1").arg(i)},
                                         {QStringLiteral("label"), QStringLiteral("Item %1").arg(i)},
                                         {QStringLiteral("action"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tray.menu")},
                                                                                {QStringLiteral("args"), QJsonObject{}}}}});
            }
            const QJsonObject menu{{QStringLiteral("id"), QStringLiteral("app")}, {QStringLiteral("label"), QStringLiteral("App")}, {QStringLiteral("items"), items}};
            return QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("format"), QStringLiteral("org.ticktock.menu")},
                                                               {QStringLiteral("version"), 2},
                                                               {QStringLiteral("menu"), menu}})
                                         .toJson(QJsonDocument::Compact));
        };
        for (const auto &[n, form] : {std::pair{3, 2}, std::pair{4, 1}}) {
            QVariant opened;
            QVERIFY(QMetaObject::invokeMethod(m_view, "openFan", Q_RETURN_ARG(QVariant, opened),
                                              Q_ARG(QVariant, QStringLiteral("app:app/StatusNotifierItem")), Q_ARG(QVariant, false),
                                              Q_ARG(QVariant, m_view->property("statusBandRect")), Q_ARG(QVariant, false),
                                              Q_ARG(QVariant, appMenu(n))));
            QVERIFY(opened.toBool());
            QTRY_VERIFY(pie->property("open").toBool());
            level = pie->property("levels").toList().first().toMap();
            QCOMPARE(level.value(QStringLiteral("slices")).toList().size(), n);
            QVERIFY2(level.value(QStringLiteral("form")).toInt() == form, qPrintable(QStringLiteral("%1 slices").arg(n)));
            pie->metaObject()->invokeMethod(pie, "dismiss");
            QTRY_VERIFY(!pie->property("open").toBool());
        }
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
        QTRY_COMPARE(m_controller->property("placement").toString(), QStringLiteral("bottom-center"));
    }

    // LW-70: every submenu of the Timepiece pie opens as a whole pie on
    // screen, its rim and overhang clear of The Timepiece (band and clock),
    // at bottom center and in a corner (pie-engine#102's hostRect).
    void timepiecePieSubmenusClearOfTheTimepiece()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        auto restore = qScopeGuard([&] {
            if (pie->property("open").toBool()) {
                QMetaObject::invokeMethod(pie, "dismiss");
            }
            m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
        });
        QStringList overlaps;
        for (const QString placement : {QStringLiteral("bottom-center"), QStringLiteral("bottom-right")}) {
            m_controller->setProperty("defaultPlacement", placement);
            QTRY_COMPARE(m_controller->property("placement").toString(), placement);
            QVERIFY(QQuickTest::qWaitForPolish(w));
            const QRectF host = m_view->property("hostRect").toRectF();
            QVERIFY(host.contains(m_view->property("clockRect").toRectF()));
            QVariant opened;
            QVERIFY(QMetaObject::invokeMethod(m_view, "openFan", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QStringLiteral("tray")),
                                              Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()), Q_ARG(QVariant, false),
                                              Q_ARG(QVariant, QVariant())));
            QVERIFY(opened.toBool());
            QTRY_VERIFY(pie->property("open").toBool());
            const QVariantList slices = pie->property("levels").toList().first().toMap().value(QStringLiteral("slices")).toList();
            int submenus = 0;
            for (int i = 0; i < slices.size(); ++i) {
                const QVariantMap slice = slices.at(i).toMap();
                if (!slice.value(QStringLiteral("submenu")).toBool() || !slice.value(QStringLiteral("enabled")).toBool()) {
                    continue;
                }
                ++submenus;
                const QString where = placement + QLatin1Char(' ') + slice.value(QStringLiteral("id")).toString();
                QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, i));
                QTRY_COMPARE(pie->property("levels").toList().size(), 2);
                const QVariantMap child = pie->property("levels").toList().last().toMap();
                const QPointF c(child.value(QStringLiteral("x")).toDouble(), child.value(QStringLiteral("y")).toDouble());
                // The rim and what the look draws past it (the engine's
                // Metrics::rimOverhang, 0.14 of the rim).
                const double reach = 1.14 * child.value(QStringLiteral("radius")).toDouble();
                const bool onScreen = c.x() - reach >= -0.5 && c.y() - reach >= -0.5 && c.x() + reach <= w->width() + 0.5 && c.y() + reach <= w->height() + 0.5;
                const double dx = std::max({host.left() - c.x(), 0.0, c.x() - host.right()});
                const double dy = std::max({host.top() - c.y(), 0.0, c.y() - host.bottom()});
                // A reel or a control (Move's ten placements, more than
                // eight) is held to it too (pie-engine#105).
                const int form = child.value(QStringLiteral("form")).toInt();
                if (!onScreen || std::hypot(dx, dy) < reach - 0.5) {
                    overlaps << QStringLiteral("%1: %2 from The Timepiece, reach %3, on screen %4; form %5 at %6,%7, The Timepiece %8,%9 %10x%11")
                                    .arg(where)
                                    .arg(std::hypot(dx, dy))
                                    .arg(reach)
                                    .arg(onScreen)
                                    .arg(form)
                                    .arg(c.x())
                                    .arg(c.y())
                                    .arg(host.x())
                                    .arg(host.y())
                                    .arg(host.width())
                                    .arg(host.height());
                }
                QMetaObject::invokeMethod(pie, "back");
                QTRY_COMPARE(pie->property("levels").toList().size(), 1);
            }
            QVERIFY2(submenus >= 4, qPrintable(placement)); // Move, Size, Clock face, Always show (and more)
            QMetaObject::invokeMethod(pie, "dismiss");
            QTRY_VERIFY(!pie->property("open").toBool());
        }
        QVERIFY2(overlaps.isEmpty(), qPrintable(overlaps.join(QStringLiteral("\n"))));
    }

    // Rule 4.13: clicking the status band opens the status pie, a fan of
    // eight from the band, left to right.
    void statusPieOpensFromTheBand()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        const QPointF b = center(m_view->property("statusBandRect").toRectF());
        QTest::mouseClick(w, Qt::LeftButton, {}, bandPoint(m_view->property("statusBandRect").toRectF()).toPoint());
        QObject *pie = m_view->property("pie").value<QObject *>();
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("status"));
        const QVariantList levels = pie->property("levels").toList();
        QCOMPARE(levels.size(), 1);
        const QVariantMap level = levels.first().toMap();
        const QVariantList slices = level.value(QStringLiteral("slices")).toList();
        QCOMPARE(slices.size(), 8);
        QCOMPARE(slices.first().toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Wi-Fi"));
        QCOMPARE(slices.last().toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Tray apps"));
        // Icon first (rule 1.13): every status slice has one; the label stays
        // its name. PLACEHOLDER Breeze names.
        QStringList icons;
        for (const QVariant &v : slices) {
            icons << v.toMap().value(QStringLiteral("icon")).toString();
        }
        QVERIFY2(!icons.contains(QString()), qPrintable(icons.join(u'|')));
        QCOMPARE(icons.at(0), QStringLiteral("tt-wifi"));
        QCOMPARE(icons.at(7), QStringLiteral("tt-tray")); // the artbook's, not the Apps grid
        // A fan facing into the screen, apex on the band.
        QCOMPARE(level.value(QStringLiteral("form")).toInt(), 1); // EdgeFan
        // From the band: a hub (plate ct-status).
        QVERIFY(!level.value(QStringLiteral("hubless")).toBool());
        QCOMPARE(level.value(QStringLiteral("spanStart")).toDouble(), 270.0);
        QVERIFY(qAbs(level.value(QStringLiteral("x")).toDouble() - b.x()) < 1);
        QVERIFY(m_controller->property("held").toBool());
        // Input covers the whole surface while it is open.
        QCOMPARE(m_view->property("inputRegion").toRectF(), QRectF(0, 0, 1280, 800));

        if (const QByteArray out = qgetenv("TICKTOCK_TIMEPIECE_SNAPSHOT"); !out.isEmpty()) {
            QTest::mouseMove(w, QPoint(int(b.x()) + 30, 560));
            QTest::qWait(50);
            QVERIFY(w->grabWindow().save(QString::fromLocal8Bit(out) + QStringLiteral("-status.png")));
        }

        // Volume holds one of the two top slots: aim straight up, a little left.
        QSignalSpy activated(m_view, SIGNAL(activated(QString, QVariant, QString, QVariant)));
        QTest::mouseMove(w, QPoint(int(b.x()) - 20, 500));
        QTest::mouseClick(w, Qt::LeftButton, {}, QPoint(int(b.x()) - 20, 500));
        QCOMPARE(activated.size(), 1);
        QCOMPARE(activated.at(0).at(0).toString(), QStringLiteral("status"));
        QCOMPARE(activated.at(0).at(3).toMap().value(QStringLiteral("status")).toString(), QStringLiteral("volume"));
        QVERIFY(!pie->property("open").toBool());
        QVERIFY(!m_controller->property("held").toBool());
    }

    // LW-12: a click on the status band opens its fan and chooses nothing,
    // even when the press point lies on a slice (in a corner the apex is away
    // from it).
    void bandClickChoosesNothing()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QSignalSpy activated(m_view, SIGNAL(activated(QString, QVariant, QString, QVariant)));
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        QTest::mousePress(w, Qt::LeftButton, {}, band);
        QVERIFY(pie->property("open").toBool());
        // As if the press had been on a slice: the release there, unmoved.
        const QPoint on = slicePoint(pie, QStringLiteral("Do not disturb"));
        m_view->setProperty("pressAt", QPointF(on));
        QTest::mouseRelease(w, Qt::LeftButton, {}, on);
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("status"));
        QCOMPARE(pie->property("levels").toList().size(), 1);
        QCOMPARE(activated.size(), 0);
        QVERIFY(!pie->property("held").toBool()); // the press has ended
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
    }

    // Rule 4.2: press on the clock, drag to a slice, release: chosen in one
    // stroke; a click opens it and it stays open.
    void clockOpensTheHomeFan()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        const QPointF c = center(m_view->property("clockRect").toRectF());
        QObject *pie = m_view->property("pie").value<QObject *>();
        QTest::mouseClick(w, Qt::LeftButton, {}, c.toPoint());
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("home"));
        QCOMPARE(pie->property("home").toBool(), true);
        // A second click on the clock closes it (placeholder).
        QTest::mouseClick(w, Qt::LeftButton, {}, c.toPoint());
        QVERIFY(!pie->property("open").toBool());

        QSignalSpy activated(m_view, SIGNAL(activated(QString, QVariant, QString, QVariant)));
        QTest::mousePress(w, Qt::LeftButton, {}, c.toPoint());
        for (int d = 10; d <= 200; d += 10) {
            QTest::mouseMove(w, QPoint(int(c.x()) - d, int(c.y()) - 4)); // toward the far left: the first slice
        }
        QTest::mouseRelease(w, Qt::LeftButton, {}, QPoint(int(c.x()) - 200, int(c.y()) - 4));
        QCOMPARE(activated.size(), 1);
        QCOMPARE(activated.at(0).at(0).toString(), QStringLiteral("home"));
        QCOMPARE(activated.at(0).at(1).toStringList().value(0), QStringLiteral("apps"));
    }

    void dodgesAWindowAndComesBack()
    {
        const int sounds = m_view->property("moveSounds").toInt();
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{window(QStringLiteral("a"), {400, 500, 500, 300})}));
        QCOMPARE(m_controller->property("placement").toString(), QStringLiteral("bottom-right"));
        // Out of the way by itself: the aside sound (maintainer, 2026-12-17).
        QCOMPARE(m_view->property("moveSounds").toInt(), sounds + 1);
        QCOMPARE(m_view->property("lastMoveSound").toString(), QStringLiteral("timepieceDodge"));
        QVERIFY(m_controller->property("dodged").toBool());
        QVERIFY(!m_controller->property("footprint").toRectF().intersects(QRectF(400, 500, 500, 300)));
        // Aligned to the corner: the clock at the corner end.
        const QRectF clock = m_view->property("clockRect").toRectF();
        QVERIFY(clock.right() >= m_controller->property("footprint").toRectF().right() - 1);
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{}));
        QCOMPARE(m_controller->property("placement").toString(), QStringLiteral("bottom-center"));
        QCOMPARE(m_view->property("moveSounds").toInt(), sounds + 2); // and back
        QCOMPARE(m_view->property("lastMoveSound").toString(), QStringLiteral("timepieceWake"));
    }

    void recallButtonCountAndClicks()
    {
        // tick-tock-notifications owns the count and the clicks (rules 6.3, 6.6, 6.7).
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        const QRectF recall = m_view->property("recallRect").toRectF();
        const QRectF clock = m_view->property("clockRect").toRectF();
        QCOMPARE(recall.width(), 32.0 * 48 / 44); // a 48 px clock on 800 px of screen
        QVERIFY(recall.right() <= clock.left() + 0.5); // centered: left of the clock
        QVERIFY(m_controller->property("footprint").toRectF().contains(recall));
        m_view->setProperty("recallCount", 3);
        QCOMPARE(m_view->property("recallCount").toInt(), 3);
        QSignalSpy clicked(m_view, SIGNAL(recallClicked()));
        QSignalSpy menu(m_view, SIGNAL(recallMenuRequested()));
        QTest::mouseClick(w, Qt::LeftButton, {}, recall.center().toPoint());
        QCOMPARE(clicked.count(), 1);
        QTest::mouseClick(w, Qt::RightButton, {}, recall.center().toPoint());
        QCOMPARE(menu.count(), 1);
        QVERIFY(!m_view->property("pieOpen").toBool());
    }

    void beadOverAMaximizedWindow()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        const int sounds = m_view->property("moveSounds").toInt();
        QMetaObject::invokeMethod(m_controller, "setWindows",
                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 800}, true)}));
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
        // Folding for a maximized window sounds too (maintainer, 2026-12-17).
        QCOMPARE(m_view->property("moveSounds").toInt(), sounds + 1);
        QCOMPARE(m_view->property("lastMoveSound").toString(), QStringLiteral("timepieceDodge"));
        const QRectF bead = m_view->property("inputRegion").toRectF();
        QCOMPARE(bead.width(), 36.0); // rule 4.22: 75 %
        // LW-45: a right-click on the bead opens the Timepiece pie, as on the clock.
        QTest::mouseClick(w, Qt::RightButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("tray"));
        QObject *pie = m_view->property("pie").value<QObject *>();
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
        m_controller->setProperty("rebeadDelay", 200);
        QMetaObject::invokeMethod(m_controller, "setWindows",
                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 800}, true)}));
        const int beforeOpening = m_view->property("moveSounds").toInt();
        QTest::mouseClick(w, Qt::LeftButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("open-bead"));
        QCOMPARE(m_view->property("moveSounds").toInt(), beforeOpening); // the person opened it: no sound
        QTRY_COMPARE_WITH_TIMEOUT(m_controller->property("presence").toString(), QStringLiteral("bead"), 2000);
        QCOMPARE(m_view->property("moveSounds").toInt(), beforeOpening + 1); // folding back by itself
        QCOMPARE(m_view->property("lastMoveSound").toString(), QStringLiteral("timepieceDodge"));
    }

    // TP-19 (rule 4.19): the sliver marks a tray app asking for attention
    // in amber, and a swipe in from the edge with a finger brings it back.
    void sliverAttentionAndSwipe()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QVariantMap media = window(QStringLiteral("player"), {0, 0, 1280, 800}, true);
        media.insert(QStringLiteral("playingMedia"), true);
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{media}));
        // Whatever happens below, the next test starts with no windows.
        const auto clear = qScopeGuard([&] {
            QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{}));
        });
        QTRY_COMPARE(m_controller->property("presence").toString(), QStringLiteral("sliver"));
        QVERIFY(!m_controller->property("revealed").toBool());
        QQuickItem *sliver = findItem(w->contentItem(), QStringLiteral("sliver"));
        QVERIFY(sliver && sliver->isVisible());
        QQuickItem *mark = findItem(sliver, QStringLiteral("sliverAttention"));
        QVERIFY(mark && mark->isVisible()); // the fixture's tray app needs attention
        const QRectF line = sliver->mapRectToScene(QRectF(0, 0, sliver->width(), sliver->height()));
        static QPointingDevice *touch = QTest::createTouchDevice();
        const QPoint from = line.center().toPoint();
        QQuickItem *swipe = sliver; // the DragHandler's parent
        QVERIFY(swipe);
        QTest::touchEvent(w, touch).press(0, from);
        QTest::qWait(20);
        for (int i = 1; i <= 8; ++i) {
            QTest::touchEvent(w, touch).move(0, from - QPoint(0, 6 * i)); // in from the bottom edge
            QTest::qWait(10);
        }
        QTest::touchEvent(w, touch).release(0, from - QPoint(0, 48));
        QTRY_VERIFY(m_controller->property("revealed").toBool());
    }

    // Rule 4.2 with tick-tock-home: when it offers the anchored summon, the
    // clock asks it for the home pie instead of opening the placeholder one;
    // when asking fails, the placeholder opens here.
    void homePieFromTickTockHome()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQml
            QtObject {
                property bool available: true
                property string last
                signal summonFailed()
                function summon(x, y, anchor) { last = Math.round(x) + "," + Math.round(y) + " " + anchor; return true }
            }
        )", QUrl(QStringLiteral("file:///fakehome.qml")));
        std::unique_ptr<QObject> home(c.create());
        QVERIFY2(home, qPrintable(c.errorString()));
        m_view->setProperty("home", QVariant::fromValue(home.get()));
        QObject *pie = m_view->property("pie").value<QObject *>();

        const QPointF clock = m_view->property("clockRect").toRectF().center();
        QTest::mouseClick(w, Qt::LeftButton, {}, clock.toPoint());
        QVERIFY(!pie->property("open").toBool());
        QVERIFY(m_view->property("homeExternal").toBool());
        // The anchor is the direction the fan opens: up, from the bottom edge.
        QCOMPARE(home->property("last").toString().section(u' ', 1), QStringLiteral("top"));
        QCOMPARE(home->property("last").toString().section(u',', 0, 0), QString::number(qRound(clock.x())));

        // Asking failed: the placeholder home pie opens here instead.
        QMetaObject::invokeMethod(home.get(), "summonFailed");
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("home"));
        QVERIFY(!m_view->property("homeExternal").toBool());
        pie->metaObject()->invokeMethod(pie, "dismiss");

        // Not offered: the placeholder, as before.
        home->setProperty("available", false);
        QTest::mouseClick(w, Qt::LeftButton, {}, clock.toPoint());
        QVERIFY(pie->property("open").toBool());
        pie->metaObject()->invokeMethod(pie, "dismiss");
        m_view->setProperty("home", QVariant());
    }

    // Integration decision 42: when tick-tock-home offers Menu and Activate,
    // The Timepiece draws home's menu as the clock's fan itself (so a stroke
    // works) and asks home to run the chosen leaf; SummonAnchored is only the
    // fallback.
    void homeMenuDrawnHere()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQml
            QtObject {
                property bool available: true
                property bool menuAvailable: true
                property string summoned
                property string activated
                signal summonFailed()
                function summon(x, y, anchor) { summoned = anchor; return true }
                function menu() {
                    return JSON.stringify({ format: "org.ticktock.menu", version: 2, menu: { id: "home", label: "Home", items: [
                        { id: "apps", label: "Apps", items: [{ id: "app:org.kde.konsole", label: "Konsole", action: { type: "home.app", args: {} } }] },
                        { id: "windows", label: "Windows", action: { type: "home.windows", args: {} } },
                        { id: "power", label: "Power", items: [{ id: "lock", label: "Lock", action: { type: "home.power", args: {} } }] }
                    ] } })
                }
                function activate(path) { activated = path }
            }
        )", QUrl(QStringLiteral("file:///fakehomemenu.qml")));
        std::unique_ptr<QObject> home(c.create());
        QVERIFY2(home, qPrintable(c.errorString()));
        m_view->setProperty("home", QVariant::fromValue(home.get()));
        QObject *pie = m_view->property("pie").value<QObject *>();

        // A click: home's menu, as the clock's fan, here. The pointer rests
        // on the clock (the fan's dead zone) first: Qt Quick sends a hover at
        // its last known position as the scene changes, and one left over a
        // slice by an earlier test would aim it, and hovering opens a
        // submenu (tick-tock-pie-engine#25).
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mouseMove(w, clock + QPoint(1, 0));
        QTest::mouseMove(w, clock);
        QTest::mouseClick(w, Qt::LeftButton, {}, clock);
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(m_view->property("homeSource").toString(), QStringLiteral("tick-tock-home"));
        QCOMPARE(home->property("summoned").toString(), QString()); // not the fallback
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Apps|Windows|Power"));
        QPoint p = slicePoint(pie, QStringLiteral("Power"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        p = slicePoint(pie, QStringLiteral("Lock"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(home->property("activated").toString(), QStringLiteral("power/lock"));
        QVERIFY(!pie->property("open").toBool());

        // Rule 4.2: press on the clock, drag to Windows, release: one stroke.
        QTest::mousePress(w, Qt::LeftButton, {}, clock);
        QVERIFY(pie->property("open").toBool());
        p = slicePoint(pie, QStringLiteral("Windows"));
        for (int i = 1; i <= 8; ++i) {
            QTest::mouseMove(w, clock + (p - clock) * i / 8);
        }
        QTest::mouseRelease(w, Qt::LeftButton, {}, p);
        QCOMPARE(home->property("activated").toString(), QStringLiteral("windows"));

        // The pie navigation rule (tick-tock-pie-engine#39): movement alone
        // never opens a submenu, however far the stroke goes; releasing the
        // held press on Apps opens it, as a new pie where it happened.
        home->setProperty("activated", QString());
        QTest::mouseMove(w, clock + QPoint(1, 0)); // rest on the clock first (see above)
        QTest::mouseMove(w, clock);
        QTest::mousePress(w, Qt::LeftButton, {}, clock);
        QVERIFY(pie->property("open").toBool());
        p = slicePoint(pie, QStringLiteral("Apps"));
        const QPoint far = clock + (p - clock) * 2; // well past the rim
        for (int i = 1; i <= 8; ++i) {
            QTest::mouseMove(w, clock + (far - clock) * i / 8);
        }
        QCOMPARE(pie->property("levels").toList().size(), 1);
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Apps|Windows|Power"));
        for (int i = 1; i <= 4; ++i) {
            QTest::mouseMove(w, far + (p - far) * i / 4);
        }
        QTest::mouseRelease(w, Qt::LeftButton, {}, p);
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Konsole"));
        QCOMPARE(home->property("activated").toString(), QString());
        QMetaObject::invokeMethod(pie, "dismiss");

        // Out to a slice and back to the clock, then let go: it cancels
        // (rule 1.4), and nothing runs.
        QTest::mouseMove(w, clock + QPoint(1, 0));
        QTest::mouseMove(w, clock);
        QTest::mousePress(w, Qt::LeftButton, {}, clock);
        p = slicePoint(pie, QStringLiteral("Power"));
        for (int i = 1; i <= 6; ++i) {
            QTest::mouseMove(w, clock + (p - clock) * i / 6);
        }
        for (int i = 1; i <= 6; ++i) {
            QTest::mouseMove(w, p + (clock - p) * i / 6);
        }
        QTest::mouseRelease(w, Qt::LeftButton, {}, clock);
        QVERIFY(!pie->property("open").toBool());
        QCOMPARE(home->property("activated").toString(), QString());

        // A press released where it began is a click: the fan stays open (rule 4.2).
        QTest::mouseClick(w, Qt::LeftButton, {}, clock);
        QVERIFY(pie->property("open").toBool());
        QMetaObject::invokeMethod(pie, "dismiss");

        // Menu() gives nothing: the fallback, tick-tock-home's own pie.
        home->setProperty("menuAvailable", false);
        QTest::mouseClick(w, Qt::LeftButton, {}, clock);
        QCOMPARE(home->property("summoned").toString(), QStringLiteral("top"));
        QVERIFY(!pie->property("open").toBool());
        m_view->setProperty("home", QVariant());
    }

    // Rule 4.15: press and hold the clock, then drag: The Timepiece follows,
    // and lands at the nearest placement, which becomes the default.
    void dragTheTimepiece()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        m_view->setProperty("holdMs", 150);
        QObject *pie = m_view->property("pie").value<QObject *>();
        const QPoint c = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mousePress(w, Qt::LeftButton, {}, c);
        QVERIFY(pie->property("open").toBool()); // the press opens the home pie (rule 4.2)
        // The clock's ring fills during the hold (plate p. 92).
        QQuickItem *ring = findItem(w->contentItem(), QStringLiteral("holdRing"));
        QVERIFY(ring);
        QTRY_VERIFY(ring->isVisible() && m_view->property("holdProgress").toDouble() > 0);
        QTRY_COMPARE(m_view->property("dragging").toString(), QStringLiteral("timepiece"));
        QVERIFY(!ring->isVisible());
        QVERIFY(!pie->property("open").toBool()); // and the move closes it
        QCOMPARE(m_view->property("inputRegion").toRectF(), QRectF(0, 0, 1280, 800));
        // Carried to the upper left: the clock follows the pointer.
        QPoint p = c;
        for (int i = 1; i <= 10; ++i) {
            p = c + (QPoint(60, 200) - c) * i / 10;
            QTest::mouseMove(w, p);
        }
        QCOMPARE(m_view->property("dropPlacement").toString(), QStringLiteral("left-top"));
        QCOMPARE(m_view->property("dragShiftX").toDouble(), double(p.x() - c.x()));
        // The ten placements as outlines, 400 × 80 px (80 × 400 on a side
        // edge); the nearest is the lit one (plate p. 92).
        QQuickItem *target = findItem(w->contentItem(), QStringLiteral("dropTarget"));
        QVERIFY(target && target->isVisible());
        QCOMPARE(QSizeF(target->width(), target->height()), QSizeF(80, 400));
        QQuickItem *other = findItem(w->contentItem(), QStringLiteral("outline-bottom-center"));
        QVERIFY(other && other->isVisible());
        QCOMPARE(QSizeF(other->width(), other->height()), QSizeF(400, 80));
        for (const char *name : {"bottom-left", "bottom-right", "top-center", "top-left", "top-right", "left-bottom", "right-top", "right-bottom"}) {
            QVERIFY2(findItem(w->contentItem(), QStringLiteral("outline-") + QLatin1String(name)), name);
        }
        QVERIFY(!findItem(w->contentItem(), QStringLiteral("outline-left-top"))); // it is the lit one
        if (const QByteArray out = qgetenv("TICKTOCK_TIMEPIECE_SNAPSHOT"); !out.isEmpty()) {
            QTest::qWait(50);
            QVERIFY(w->grabWindow().save(QString::fromLocal8Bit(out) + QStringLiteral("-carry.png")));
        }
        m_view->setProperty("motionScale", 1.0); // to see the glide's time
        QTest::mouseRelease(w, Qt::LeftButton, {}, p);
        QCOMPARE(m_view->property("dragging").toString(), QString());
        // It glides there in 280 ms (plate p. 92).
        QVERIFY(m_view->property("gliding").toBool());
        QCOMPARE(m_view->property("moveMs").toInt(), 280);
        QTRY_VERIFY(!m_view->property("gliding").toBool());
        m_view->setProperty("motionScale", 0.0);
        QVERIFY(!findItem(w->contentItem(), QStringLiteral("dropTarget")));
        QCOMPARE(m_controller->property("defaultPlacement").toString(), QStringLiteral("left-top"));
        QCOMPARE(m_controller->property("placement").toString(), QStringLiteral("left-top"));
        QVERIFY(m_controller->property("vertical").toBool());
        QVERIFY(!pie->property("open").toBool()); // nothing was chosen
        QTRY_COMPARE(m_view->property("dragShiftX").toDouble(), 0.0);
        if (const QByteArray out = qgetenv("TICKTOCK_TIMEPIECE_SNAPSHOT"); !out.isEmpty()) {
            QTest::qWait(50);
            QVERIFY(w->grabWindow().save(QString::fromLocal8Bit(out) + QStringLiteral("-left-top.png")));
        }

        // A quick stroke is still a stroke into the home pie, not a move.
        const QPoint c2 = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mousePress(w, Qt::LeftButton, {}, c2);
        QTest::mouseMove(w, c2 + QPoint(60, 0));
        QTest::qWait(300);
        QCOMPARE(m_view->property("dragging").toString(), QString());
        QTest::mouseRelease(w, Qt::LeftButton, {}, c2 + QPoint(60, 0));
        QCOMPARE(m_controller->property("defaultPlacement").toString(), QStringLiteral("left-top"));
    }

    // TP-02: a left press on a band that holds only tray icons is refused,
    // and must not start the hold: with no grab, nothing would end the carry,
    // and the whole screen would stay The Timepiece's. Esc puts a carried
    // Timepiece back where it was.
    void trayBandPressAndEscDoNotStrand()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        m_view->setProperty("holdMs", 150);
        const QRectF full(0, 0, w->width(), w->height());
        const QString placement = m_controller->property("placement").toString();
        QVariant r;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("app/StatusNotifierItem")));
        const QRectF icon = r.toRectF();
        QVERIFY(!icon.isEmpty());
        // The band the tray icon is in holds no status glyph.
        QRectF band;
        for (const char *key : {"beforeBandRect", "afterBandRect"}) {
            if (m_view->property(key).toRectF().contains(icon.center())) {
                band = m_view->property(key).toRectF();
            }
        }
        QVERIFY(!band.isEmpty());
        QVERIFY(band != m_view->property("statusBandRect").toRectF());
        // Its padding, clear of the icon, away from the clock.
        const bool outerRight = band.center().x() > m_view->property("clockRect").toRectF().center().x();
        const QPoint pad = QPointF(outerRight ? band.right() - 2 : band.left() + 2, band.center().y()).toPoint();
        QVERIFY(!icon.contains(pad));
        QTest::mousePress(w, Qt::LeftButton, {}, pad);
        QTest::qWait(400); // past the hold
        QCOMPARE(m_view->property("dragging").toString(), QString());
        QVERIFY(!m_view->property("pressing").toBool());
        QVERIFY(m_view->property("inputRegion").toRectF() != full);
        QTest::mouseRelease(w, Qt::LeftButton, {}, pad);

        // A real carry, from the clock; Esc cancels it.
        const QPoint c = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mousePress(w, Qt::LeftButton, {}, c);
        QTRY_COMPARE(m_view->property("dragging").toString(), QStringLiteral("timepiece"));
        QTest::mouseMove(w, c + QPoint(-300, -200));
        QCOMPARE(m_view->property("inputRegion").toRectF(), full);
        QQuickItem *keys = findItem(w->contentItem(), QStringLiteral("clockZoomInput"));
        QVERIFY(keys);
        QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QCoreApplication::sendEvent(keys, &esc);
        QVERIFY(esc.isAccepted());
        QCOMPARE(m_view->property("dragging").toString(), QString());
        QVERIFY(!m_view->property("pressing").toBool());
        QVERIFY(!m_controller->property("held").toBool());
        QVERIFY(m_view->property("inputRegion").toRectF() != full);
        QTest::mouseRelease(w, Qt::LeftButton, {}, c + QPoint(-300, -200));
        QCOMPARE(m_controller->property("placement").toString(), placement); // not moved
        QTRY_COMPARE(m_view->property("dragShiftX").toDouble(), 0.0);
        // Esc with nothing carried is left to the keyboard rows.
        QKeyEvent esc2(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QCoreApplication::sendEvent(keys, &esc2);
        QCOMPARE(m_controller->property("placement").toString(), placement);
    }

    // Maintainer decision 35, way 2: the move modifier with a press-drag
    // moves The Timepiece at once; a plain press still opens the pie, and a
    // plain stroke still chooses.
    void modifierDragMovesAtOnce()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        m_view->setProperty("holdMs", 5000); // no hold: only the modifier moves it
        QObject *pie = m_view->property("pie").value<QObject *>();
        const QPoint c = m_view->property("clockRect").toRectF().center().toPoint();
        for (const Qt::KeyboardModifier mod : {Qt::MetaModifier, Qt::AltModifier}) {
            m_view->setProperty("moveModifier", int(mod));
            m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
            const QPoint from = m_view->property("clockRect").toRectF().center().toPoint();
            QTest::mousePress(w, Qt::LeftButton, mod, from);
            QVERIFY(!pie->property("open").toBool()); // open point 45: no pie under the modifier's press
            QPoint p = from;
            for (int i = 1; i <= 10; ++i) {
                p = from + (QPoint(1200, 200) - from) * i / 10;
                QTest::mouseEvent(QTest::MouseMove, w, Qt::NoButton, mod, p);
            }
            QCOMPARE(m_view->property("dragging").toString(), QStringLiteral("timepiece"));
            QVERIFY(!pie->property("open").toBool());
            QTest::mouseRelease(w, Qt::LeftButton, mod, p);
            QCOMPARE(m_controller->property("defaultPlacement").toString(), QStringLiteral("right-top"));
        }
        // The modifier with a click (no move): the home pie opens, as after a click.
        m_view->setProperty("moveModifier", int(Qt::MetaModifier));
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mousePress(w, Qt::LeftButton, Qt::MetaModifier, clock);
        QVERIFY(!pie->property("open").toBool());
        QTest::mouseRelease(w, Qt::LeftButton, Qt::MetaModifier, clock);
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("home"));
        QCOMPARE(m_controller->property("defaultPlacement").toString(), QStringLiteral("bottom-center"));
        pie->metaObject()->invokeMethod(pie, "dismiss");
        // The other modifier does not move it.
        m_view->setProperty("moveModifier", int(Qt::MetaModifier));
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
        const QPoint from = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mousePress(w, Qt::LeftButton, Qt::AltModifier, from);
        QTest::mouseEvent(QTest::MouseMove, w, Qt::NoButton, Qt::AltModifier, from + QPoint(0, -120));
        QCOMPARE(m_view->property("dragging").toString(), QString());
        QTest::mouseRelease(w, Qt::LeftButton, Qt::AltModifier, from + QPoint(0, -120));
        QCOMPARE(m_controller->property("defaultPlacement").toString(), QStringLiteral("bottom-center"));
        Q_UNUSED(c)
        pie->metaObject()->invokeMethod(pie, "dismiss");
        // Open point 45 (maintainer decision 2026-12-01): a status band takes
        // the keyboard on hover, like the clock, so its press knows the
        // modifier; away from both, it is given back.
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        QTest::mouseMove(w, QPoint(640, 300));
        QTRY_VERIFY(!m_view->property("wantsClockKeyboard").toBool());
        QTest::mouseMove(w, band);
        QTRY_VERIFY(m_view->property("wantsClockKeyboard").toBool());
        QTest::mousePress(w, Qt::LeftButton, Qt::MetaModifier, band);
        QVERIFY(!pie->property("open").toBool()); // no status pie under the modifier's press
        QPoint q = band;
        for (int i = 1; i <= 10; ++i) {
            q = band + (QPoint(80, 200) - band) * i / 10;
            QTest::mouseEvent(QTest::MouseMove, w, Qt::NoButton, Qt::MetaModifier, q);
        }
        QCOMPARE(m_view->property("dragging").toString(), QStringLiteral("timepiece"));
        QVERIFY(!pie->property("open").toBool());
        QTest::mouseRelease(w, Qt::LeftButton, Qt::MetaModifier, q);
        QVERIFY(m_controller->property("defaultPlacement").toString() != QStringLiteral("bottom-center"));
        QTest::mouseMove(w, QPoint(640, 300));
        QTRY_VERIFY(!m_view->property("wantsClockKeyboard").toBool());
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
    }

    // Rule 4.18: click, hold and drag moves the bead to any edge; a click
    // still opens it.
    // Maintainer, 2026-12-04: The Timepiece moves and folds as one object,
    // and the bead is the clock at 75 % (rule 4.22).
    void foldsAsOneObject()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QTRY_VERIFY(!m_view->property("zoomSettling").toBool());
        QVERIFY(!m_view->property("morphing").toBool());
        // Held as QPointers and checked after every wait: an item rebuilt
        // under the test fails it instead of crashing it (the Dell,
        // 2026-12-10, before bandsOutliveIconChanges' fix).
        const QPointer<QQuickItem> clock = findItem(w->contentItem(), QStringLiteral("clock"));
        const QPointer<QQuickItem> band = findItem(w->contentItem(), QStringLiteral("band-before"));
        const QPointer<QQuickItem> recall = findItem(w->contentItem(), QStringLiteral("core-recall"));
        QVERIFY(clock && band && recall);
        const auto mid = [](QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)); };
        const double full = clock->width();
        const double bandAway = mid(clock).x() - mid(band).x();
        const double recallAway = mid(clock).x() - mid(recall).x();
        QVERIFY(bandAway > 0 && recallAway > 0);
        m_view->setProperty("motionScale", 3.0);
        // A window over every placement that is not maximized: the bead folds
        // where The Timepiece is (over a maximized one it would go to a
        // bottom corner, LW-77, and rebuild its bands on the way).
        QMetaObject::invokeMethod(m_controller, "setWindows",
                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 799})}));
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
        // Half way: every part is part way into the clock, together.
        QTRY_VERIFY(m_view->property("morphing").toBool() && m_view->property("poseT").toDouble() > 0.3);
        QVERIFY2(clock && band && recall, "an item was rebuilt while folding");
        const double k = (mid(clock).x() - mid(band).x()) / bandAway;
        QVERIFY2(k > 0 && k < 1, qPrintable(QString::number(k)));
        QVERIFY(qAbs((mid(clock).x() - mid(recall).x()) / recallAway - k) < 0.02);
        QVERIFY(qAbs(mid(band).y() - mid(clock).y()) < 1);
        QVERIFY(band->opacity() > 0 && band->opacity() < 1);
        QCOMPARE(band->opacity(), recall->opacity());
        QVERIFY(clock->width() < full && clock->width() > 0.75 * full);
        QTRY_VERIFY(!m_view->property("morphing").toBool());
        QVERIFY2(clock && band && recall, "an item was rebuilt while folding");
        QCOMPARE(clock->width(), 0.75 * full);
        QCOMPARE(band->opacity(), 0.0);
        QCOMPARE(m_view->property("inputRegion").toRectF().width(), 0.75 * full);
        // And back to the full size as it unfolds.
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{}));
        QTRY_VERIFY(!clock || clock->width() == full);
        QTRY_VERIFY(!band || band->opacity() == 1.0);
        QVERIFY2(clock && band && recall, "an item was rebuilt while unfolding");
    }

    // A band is built once: a glyph that comes or goes, or windows that
    // change, change its icons, never the band itself (a press, a hover or a
    // reference held to it would go with it). The model of the bands'
    // Repeater used to be built from the icon lists.
    void bandsOutliveIconChanges()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        const QPointer<QQuickItem> before = findItem(w->contentItem(), QStringLiteral("band-before"));
        const QPointer<QQuickItem> after = findItem(w->contentItem(), QStringLiteral("band-after"));
        QVERIFY(before && after);
        const QStringList shown = m_view->property("alwaysShown").toStringList();
        auto restore = qScopeGuard([&] {
            m_view->setProperty("alwaysShown", shown);
            QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{}));
        });
        const int icons = m_view->property("icons").toList().size();
        m_view->setProperty("alwaysShown", shown + QStringList{QStringLiteral("battery"), QStringLiteral("network")});
        QTRY_VERIFY(m_view->property("icons").toList().size() > icons);
        // A Repeater drops replaced delegates with deleteLater: let it run.
        QTest::qWait(50);
        QVERIFY2(before && after, "a glyph that came rebuilt the bands");
        QVERIFY(findItem(before, QStringLiteral("icon-battery")) || findItem(after, QStringLiteral("icon-battery")));
        QMetaObject::invokeMethod(m_controller, "setWindows",
                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 799})}));
        QTest::qWait(50);
        QVERIFY2(before && after, "windows that changed rebuilt the bands");
        m_view->setProperty("alwaysShown", shown);
        QTRY_COMPARE(m_view->property("icons").toList().size(), icons);
        QTest::qWait(50);
        QVERIFY2(before && after, "a glyph that went rebuilt the bands");
    }

    // The icons in a band are kept by key (BandIconModel): one icon's state
    // changes that icon in place, and one that comes fades in while the
    // others keep their delegates and stay as they are.
    void iconsKeptByKey()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *microphone = m_root->property("microphone").value<QObject *>();
        QVERIFY(microphone);
        m_view->setProperty("microphone", QVariant::fromValue(microphone));
        // Aligned: every icon in one band, so none moves across the clock.
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-right"));
        QTRY_COMPARE(m_controller->property("placement").toString(), QStringLiteral("bottom-right"));
        QTRY_VERIFY(!m_view->property("centered").toBool());
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume"), QStringLiteral("microphone"), QStringLiteral("network")});
        QTRY_VERIFY(!m_view->property("morphing").toBool());
        QTest::qWait(100);
        const QStringList ids{QStringLiteral("volume"), QStringLiteral("microphone"), QStringLiteral("network")};
        QList<QPointer<QQuickItem>> held;
        for (const QString &id : ids) {
            held << QPointer<QQuickItem>(findItem(w->contentItem(), QStringLiteral("icon-") + id));
            QVERIFY2(held.last(), qPrintable(id));
            QCOMPARE(held.last()->opacity(), 1.0);
        }
        const auto allHeld = [&] { return std::all_of(held.cbegin(), held.cend(), [](const QPointer<QQuickItem> &i) { return !i.isNull(); }); };

        // One icon's state: the microphone goes live in place.
        const QPointer<QQuickItem> liveDisc = findItem(held.at(1), QStringLiteral("live"));
        QVERIFY(liveDisc && !liveDisc->isVisible());
        microphone->setProperty("inUse", true);
        QTRY_VERIFY(!liveDisc || liveDisc->isVisible());
        QTest::qWait(50); // a replaced delegate would go with deleteLater
        QVERIFY2(allHeld() && liveDisc, "an icon's state rebuilt the icons");
        QVERIFY(liveDisc->isVisible());

        // One comes: it fades in; the others keep their delegates and stay.
        m_view->setProperty("motionScale", 3.0);
        m_view->setProperty("alwaysShown", ids + QStringList{QStringLiteral("battery")});
        QPointer<QQuickItem> battery;
        QTRY_VERIFY((battery = findItem(w->contentItem(), QStringLiteral("icon-battery"))));
        double lowest = battery->opacity();
        for (int i = 0; i < 60 && battery && battery->opacity() < 1.0; ++i) {
            for (const QPointer<QQuickItem> &icon : held) {
                QVERIFY2(icon && icon->opacity() == 1.0, "another icon restarted while one came");
            }
            QTest::qWait(20);
            lowest = std::min(lowest, battery ? battery->opacity() : 1.0);
        }
        QVERIFY(battery);
        QVERIFY2(lowest < 0.5, qPrintable(QString::number(lowest)));
        QTRY_COMPARE(battery->opacity(), 1.0);
        QVERIFY2(allHeld(), "an icon that came rebuilt the others");

        // And one goes: the rest stay.
        m_view->setProperty("alwaysShown", ids);
        QTRY_VERIFY(!battery);
        QVERIFY2(allHeld(), "an icon that went rebuilt the others");
        for (const QPointer<QQuickItem> &icon : held) {
            QCOMPARE(icon->opacity(), 1.0);
        }
    }

    // Centered, the icons are split evenly between the bands (rule 4.8), so
    // when one goes another may have to cross the clock. It is the same icon
    // in a new place: its item stays, and it never fades in as if it had just
    // come (the animation gaps of 2026-12-16, "5-tray-leaves"). The same when
    // a dodge to a corner puts all of them in one band, and on the way back.
    void iconsCrossTheClock()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *tray = m_root->property("tray").value<QObject *>();
        const QStringList ids{QStringLiteral("volume"), QStringLiteral("network"), QStringLiteral("bluetooth"), QStringLiteral("battery")};
        m_view->setProperty("alwaysShown", ids);
        const auto item = [&](const QString &id) { return findItem(w->contentItem(), QStringLiteral("icon-") + id); };
        const auto shown = [&] {
            QVariantList out;
            for (const QString &id : ids) {
                QVariant rect;
                QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, rect), Q_ARG(QVariant, id));
                out << rect;
            }
            return out;
        };
        // Where the layout says each icon is, it is drawn (within the whole
        // pixel its row is centred on), in the band it belongs to.
        const auto inPlace = [&] {
            const QVariantList rects = shown();
            for (int i = 0; i < ids.size(); ++i) {
                QQuickItem *icon = item(ids.at(i));
                if (!icon || QLineF(icon->mapRectToItem(m_view, QRectF(0, 0, icon->width(), icon->height())).center(), rects.at(i).toRectF().center()).length() > 1.5) {
                    return false;
                }
            }
            return true;
        };
        QTRY_VERIFY(inPlace());
        QTest::qWait(50);
        QList<QPointer<QQuickItem>> held;
        for (const QString &id : ids) {
            held << QPointer<QQuickItem>(item(id));
            QTRY_COMPARE(held.last()->opacity(), 1.0);
        }
        const auto bandOf = [&](int i) {
            QQuickItem *in = item(ids.at(i));
            while (in && !in->objectName().startsWith(u"band-")) {
                in = in->parentItem();
            }
            return in ? in->objectName() : QString();
        };
        QCOMPARE(bandOf(2), QStringLiteral("band-before")); // five icons with the tray app: three before the clock
        m_view->setProperty("motionScale", 3.0);
        // `crossing`: the one that goes to the other band, which fades across
        // the clock (iconFadesAcrossTheClock): its item stays all the same.
        const auto stay = [&](const char *what, int crossing = -1) {
            for (int frame = 0; frame < 40; ++frame) {
                for (int i = 0; i < held.size(); ++i) {
                    const QPointer<QQuickItem> &icon = held.at(i);
                    QVERIFY2(icon, qPrintable(QStringLiteral("%1: an icon that stayed was made anew").arg(QLatin1String(what))));
                    QVERIFY2(i == crossing || icon->opacity() == 1.0, qPrintable(QStringLiteral("%1: %2 fades").arg(QLatin1String(what), icon->objectName())));
                }
                QTest::qWait(10);
            }
            m_view->setProperty("motionScale", 0.0);
            QTRY_VERIFY2(inPlace(), what);
            for (const QPointer<QQuickItem> &icon : held) {
                QCOMPARE(icon->opacity(), 1.0); // with no motion, at once
            }
            m_view->setProperty("motionScale", 3.0);
        };
        const QVariant apps = tray->property("items");
        tray->setProperty("items", QVariantList{});
        QTRY_COMPARE(bandOf(2), QStringLiteral("band-after")); // two and two
        stay("a tray icon left", 2);
        tray->setProperty("items", apps);
        QTRY_COMPARE(bandOf(2), QStringLiteral("band-before"));
        stay("a tray icon came", 2);
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-right"));
        QTRY_COMPARE(bandOf(0), QStringLiteral("band-after")); // aligned: one band
        stay("to a corner");
        m_controller->setProperty("defaultPlacement", QStringLiteral("right-top"));
        stay("to a side edge");
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
        QTRY_COMPARE(bandOf(0), QStringLiteral("band-before"));
        stay("back to the middle");
        m_view->setProperty("motionScale", 0.0);
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume")});
    }

    // Motion study 5 of 2026-12-16: an icon that leaves fades out where it
    // was (240 ms), and from 120 ms on the others close the gap and the band
    // gets shorter (240 ms, in-out). What the layout says changes at once.
    // Centered at the bottom, in a corner where the band lies the other way,
    // and on a side edge.
    void iconLeaves_data()
    {
        QTest::addColumn<QString>("placement");
        QTest::addColumn<QStringList>("ids"); // in their order
        QTest::addColumn<QString>("leaves");
        QTest::addColumn<QString>("crosses"); // to the other band
        const QStringList four{QStringLiteral("volume"), QStringLiteral("network"), QStringLiteral("bluetooth"), QStringLiteral("battery")};
        const QStringList five = four + QStringList{QStringLiteral("microphone")};
        QTest::newRow("outer-end") << QStringLiteral("bottom-center") << four << QStringLiteral("battery") << QString();
        QTest::newRow("beside-the-clock") << QStringLiteral("bottom-center") << four << QStringLiteral("bluetooth") << QString();
        QTest::newRow("one-crosses") << QStringLiteral("bottom-center") << five << QStringLiteral("battery") << QStringLiteral("?");
        QTest::newRow("left-corner") << QStringLiteral("bottom-left") << four << QStringLiteral("network") << QString();
        QTest::newRow("right-corner") << QStringLiteral("bottom-right") << four << QStringLiteral("network") << QString();
        QTest::newRow("side-edge") << QStringLiteral("right-bottom") << four << QStringLiteral("network") << QString();
    }
    void iconLeaves()
    {
        QFETCH(QString, placement);
        QFETCH(QStringList, ids);
        QFETCH(QString, leaves);
        QFETCH(QString, crosses);
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        m_root->property("tray").value<QObject *>()->setProperty("items", QVariantList{});
        m_controller->setProperty("defaultPlacement", placement);
        m_view->setProperty("alwaysShown", ids);
        QTRY_COMPARE(m_controller->property("placement").toString(), placement);
        QTRY_COMPARE(m_view->property("icons").toList().size(), ids.size());
        QTRY_VERIFY(!m_view->property("iconsSettling").toBool());
        QTest::qWait(50);
        const bool vertical = m_view->property("vertical").toBool();
        const auto item = [&](const QString &id) { return findItem(w->contentItem(), QStringLiteral("icon-") + id); };
        // Along the edge, from the clock's middle.
        const auto along = [&](const QPointF &p) {
            const QPointF c = m_view->property("drawnClockRect").toRectF().center();
            return vertical ? p.y() - c.y() : p.x() - c.x();
        };
        const auto drawnAt = [&](const QString &id) {
            QQuickItem *icon = item(id);
            return icon ? along(icon->mapToItem(m_view, QPointF(icon->width() / 2, icon->height() / 2))) : 1e6;
        };
        const auto reach = [&](const char *name) { // the band as drawn, from the clock
            QQuickItem *pill = findItem(w->contentItem(), QStringLiteral("bandPill-") + QLatin1String(name));
            return pill && pill->isVisible() ? pill->width() : 0.0;
        };
        QHash<QString, double> before;
        for (const QString &id : ids) {
            QTRY_COMPARE(item(id)->opacity(), 1.0);
            before.insert(id, drawnAt(id));
        }
        const double reaches[] = {reach("before"), reach("after")};
        const QPointer<QQuickItem> gone = item(leaves);
        // Is it in what a screen reader is given of the window?
        const auto readable = [&](const QString &id) {
            std::function<bool(QAccessibleInterface *)> holds = [&](QAccessibleInterface *in) {
                for (int i = 0; in && i < in->childCount(); ++i) {
                    QAccessibleInterface *child = in->child(i);
                    if (child && (child->object() == item(id) || holds(child))) {
                        return true;
                    }
                }
                return false;
            };
            return holds(QAccessible::queryAccessibleInterface(w));
        };
        QVERIFY(readable(leaves));

        const double scale = 2; // so that a slow machine still draws enough frames
        m_view->setProperty("motionScale", scale);
        QStringList rest = ids;
        rest.removeAll(leaves);
        m_view->setProperty("alwaysShown", rest);
        QCOMPARE(m_view->property("icons").toList().size(), rest.size()); // the layout: at once
        QVariant rect;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, rect), Q_ARG(QVariant, leaves));
        QCOMPARE(rect.toRectF().width(), 0.0);
        QVERIFY2(gone, "gone in one step");
        QCoreApplication::processEvents(); // the bands' new rectangles (retarget)
        // One that has to cross the clock fades across it, on its own
        // (iconFadesAcrossTheClock).
        QString crossing;
        for (const QString &id : rest) {
            QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, rect), Q_ARG(QVariant, id));
            if (along(rect.toRectF().center()) * before.value(id) < 0) {
                crossing = id;
            }
        }
        QCOMPARE(crossing.isEmpty(), crosses.isEmpty());
        // Nothing has moved yet.
        QCOMPARE(m_view->property("closeT").toDouble(), 0.0);
        for (const QString &id : ids) {
            QVERIFY2(qAbs(drawnAt(id) - before.value(id)) < 0.01, qPrintable(QStringLiteral("%1 jumped from %2 to %3").arg(id).arg(before.value(id)).arg(drawnAt(id))));
        }
        QVERIFY(qAbs(reach("before") - reaches[0]) < 1.01 && qAbs(reach("after") - reaches[1]) < 1.01);
        QVERIFY2(!readable(leaves), "a screen reader still finds it");
        QVERIFY(readable(rest.first()));

        QHash<QString, double> last = before;
        int between = 0, faded = 0;
        double lastT = 0, lastOpacity = 1;
        while (m_view->property("closing").toBool()) {
            const double t = m_view->property("closeT").toDouble();
            if (t == 0 && gone) {
                // The first 120 ms: it fades, and the others wait.
                faded += gone->opacity() < 1;
            }
            between += t > 0 && t < 1;
            QVERIFY(t >= lastT);
            if (gone) {
                QVERIFY2(gone->opacity() <= lastOpacity, "it lights up again");
                lastOpacity = gone->opacity();
                QVERIFY2(qAbs(drawnAt(leaves) - before.value(leaves)) < 0.01, "it moves while it fades");
            }
            for (const QString &id : rest) {
                if (id == crossing) {
                    continue;
                }
                QCOMPARE(item(id)->opacity(), 1.0);
                const double at = drawnAt(id);
                if (at * before.value(id) < 0) {
                    QFAIL(qPrintable(id + QStringLiteral(" crosses the clock")));
                } else if (t == 0) {
                    QVERIFY2(qAbs(at - before.value(id)) < 0.01, qPrintable(id + QStringLiteral(" moves too early")));
                }
                last.insert(id, at);
            }
            lastT = t;
            QTest::qWait(4);
        }
        QVERIFY2(faded > 2 && between > 4, qPrintable(QStringLiteral("%1 frames of the fade, %2 of the slide").arg(faded).arg(between)));
        QTRY_VERIFY(!gone); // its item goes with the fade
        QCOMPARE(m_view->property("leavingAt").toMap().size(), 0);
        QTRY_COMPARE(m_view->property("crossingAt").toMap().size(), 0);
        QTRY_COMPARE(item(crossing.isEmpty() ? rest.first() : crossing)->opacity(), 1.0);
        // Where the layout has them, as with no motion.
        QHash<QString, double> end;
        for (const QString &id : rest) {
            end.insert(id, drawnAt(id));
        }
        const double ends[] = {reach("before"), reach("after")};
        QVERIFY(ends[0] + ends[1] < reaches[0] + reaches[1]);
        m_view->setProperty("motionScale", 0.0);
        m_view->setProperty("alwaysShown", ids);
        QTRY_COMPARE(item(leaves) ? item(leaves)->opacity() : 0.0, 1.0);
        m_view->setProperty("alwaysShown", rest);
        QVERIFY(!m_view->property("closing").toBool());
        QTRY_VERIFY(!item(leaves));
        for (const QString &id : rest) {
            QCOMPARE(drawnAt(id), end.value(id));
        }
        QCOMPARE(reach("before"), ends[0]);
        QCOMPARE(reach("after"), ends[1]);
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume")});
    }

    // Two leave at once, and another while the band closes: each fades, the
    // rest go on from where they are, and nothing is left behind.
    void iconsLeaveTogether()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        m_root->property("tray").value<QObject *>()->setProperty("items", QVariantList{});
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-left"));
        const QStringList ids{QStringLiteral("volume"), QStringLiteral("network"), QStringLiteral("bluetooth"), QStringLiteral("battery"), QStringLiteral("microphone")};
        m_view->setProperty("alwaysShown", ids);
        const auto item = [&](const QString &id) { return findItem(w->contentItem(), QStringLiteral("icon-") + id); };
        QTRY_VERIFY(item(QStringLiteral("battery")) && !m_view->property("iconsSettling").toBool());
        QTest::qWait(50);
        const auto batteryAt = [&] { return item(QStringLiteral("battery"))->mapToItem(m_view, QPointF()).x(); };
        m_view->setProperty("motionScale", 3.0);
        const double start = batteryAt();
        m_view->setProperty("alwaysShown", QStringList{ids.at(2), ids.at(3), ids.at(4)});
        QVERIFY(item(ids.at(0)) && item(ids.at(1)));
        QTRY_VERIFY(m_view->property("closeT").toDouble() > 0.3);
        const double before = batteryAt();
        QVERIFY(before < start);
        m_view->setProperty("alwaysShown", QStringList{ids.at(3), ids.at(4)});
        QCoreApplication::processEvents();
        // The place is worked out again from where the icon was drawn, so it
        // can round up a little: that is no step back.
        const double rounding = 0.01;
        QVERIFY2(batteryAt() <= before + rounding && batteryAt() > before - 3, qPrintable(QStringLiteral("%1 then %2").arg(before, 0, 'g', 17).arg(batteryAt(), 0, 'g', 17)));
        double last = batteryAt();
        while (m_view->property("closing").toBool()) {
            QVERIFY2(batteryAt() <= last + rounding, qPrintable(QStringLiteral("%1 after %2").arg(batteryAt(), 0, 'g', 17).arg(last, 0, 'g', 17)));
            last = batteryAt();
            QTest::qWait(8);
        }
        QTRY_VERIFY(!item(ids.at(0)) && !item(ids.at(1)) && !item(ids.at(2)));
        QCOMPARE(m_view->property("leavingAt").toMap().size(), 0);
        QVariant rect;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, rect), Q_ARG(QVariant, ids.at(3)));
        QVERIFY(qAbs(batteryAt() - rect.toRectF().x()) < 1.5);
        m_view->setProperty("motionScale", 0.0);
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume")});
    }

    // While a tray icon fades it takes no clicks; they go to the band.
    void leavingIconTakesNoClicks()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *tray = m_root->property("tray").value<QObject *>();
        const QString app = QStringLiteral("app/StatusNotifierItem");
        // Volume before the clock, the app after it: the band itself goes.
        QPointer<QQuickItem> icon = findItem(w->contentItem(), QStringLiteral("icon-") + app);
        QVERIFY(icon);
        const QPoint at = icon->mapToItem(m_view, QPointF(icon->width() / 2, icon->height() / 2)).toPoint();
        const QVariant apps = tray->property("items");
        QTest::mouseClick(w, Qt::LeftButton, {}, at);
        QCOMPARE(tray->property("lastActivated").toString(), app);
        tray->setProperty("lastActivated", QString());
        m_view->setProperty("motionScale", 10.0);
        tray->setProperty("items", QVariantList{});
        QTest::qWait(50);
        QVERIFY(icon && icon->isVisible() && icon->opacity() > 0.5);
        QCOMPARE(icon->mapToItem(m_view, QPointF(icon->width() / 2, icon->height() / 2)).toPoint(), at);
        QTest::mouseClick(w, Qt::LeftButton, {}, at);
        QTest::mouseClick(w, Qt::RightButton, {}, at);
        QCOMPARE(tray->property("lastActivated").toString(), QString());
        QVERIFY(m_view->property("openPie").toString() != QStringLiteral("app:") + app);
        // No motion any more: gone at once.
        m_view->setProperty("motionScale", 0.0);
        QVERIFY(!icon || !icon->isVisible());
        tray->setProperty("items", apps);
    }

    // The same icon again before it has faded: the same item, which lights up
    // from where it is, while the others go back.
    void iconComesBackWhileItLeaves()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        m_root->property("tray").value<QObject *>()->setProperty("items", QVariantList{});
        const QStringList ids{QStringLiteral("volume"), QStringLiteral("network"), QStringLiteral("bluetooth"), QStringLiteral("battery")};
        const QStringList rest{ids.at(0), ids.at(1), ids.at(3)};
        m_view->setProperty("alwaysShown", ids);
        QTRY_VERIFY(findItem(w->contentItem(), QStringLiteral("icon-bluetooth")));
        QTest::qWait(100);
        const QPointer<QQuickItem> icon = findItem(w->contentItem(), QStringLiteral("icon-bluetooth"));
        QQuickItem *battery = findItem(w->contentItem(), QStringLiteral("icon-battery"));
        const auto at = [&](QQuickItem *i) { return i->mapToItem(m_view, QPointF()).x(); };
        const double home = at(icon), batteryHome = at(battery);
        const double scale = 4;
        m_view->setProperty("motionScale", scale);
        for (const double until : {0.0, 0.3}) { // in the wait, and in the slide
            m_view->setProperty("alwaysShown", rest);
            QTRY_VERIFY(icon && icon->opacity() < 0.8 && m_view->property("closeT").toDouble() >= until);
            const double opacity = icon->opacity(), from = at(battery);
            QVERIFY(opacity > 0);
            m_view->setProperty("alwaysShown", ids);
            QCoreApplication::processEvents();
            QVERIFY2(icon->opacity() <= opacity + 0.1 && icon->opacity() > 0, "it starts over");
            QVERIFY2(qAbs(at(battery) - from) < 2, "the others jump back");
            QTRY_COMPARE(icon ? icon->opacity() : 0.0, 1.0);
            QTRY_VERIFY(!m_view->property("closing").toBool());
            QTest::qWait(20);
            QVERIFY2(icon, "it was made anew");
            QCOMPARE(at(icon), home);
            QCOMPARE(at(battery), batteryHome);
        }
        m_view->setProperty("motionScale", 0.0);
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume")});
    }

private:
    // A frame of the Timepiece for the record, when WALK_OUT names a folder:
    // the clock and both bands, doubled.
    void shot(const QString &name)
    {
        const QString out = qEnvironmentVariable("WALK_OUT");
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        if (out.isEmpty() || !w) {
            return;
        }
        QRectF area = m_view->property("drawnClockRect").toRectF();
        for (const char *name : {"bandPill-before", "bandPill-after"}) {
            QQuickItem *pill = findItem(w->contentItem(), QLatin1String(name));
            if (pill && pill->isVisible()) {
                area |= pill->mapRectToItem(m_view, QRectF(0, 0, pill->width(), pill->height()));
            }
        }
        if (QQuickItem *tip = findItem(w->contentItem(), QStringLiteral("clockTip")); tip && tip->isVisible()) {
            area |= tip->mapRectToItem(m_view, QRectF(0, 0, tip->width(), tip->height()));
        }
        if (QQuickItem *layer = findItem(w->contentItem(), QStringLiteral("hintLayer"))) {
            for (QQuickItem *tip : layer->childItems()) {
                if (tip->isVisible()) {
                    area |= tip->mapRectToItem(m_view, QRectF(0, 0, tip->width(), tip->height()));
                }
            }
        }
        const QImage frame = w->grabWindow().copy(area.adjusted(-24, -24, 24, 24).toAlignedRect());
        QDir().mkpath(out);
        QVERIFY(frame.scaled(frame.size() * 2, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(out + u'/' + name + QStringLiteral(".png")));
    }

private Q_SLOTS:

    // The maintainer, 2026-12-17 (round 33): an icon that has to go to the
    // other side of the clock, because another left or came, fades out where
    // it was and fades in at its new place once the others have made room.
    // It never slides across the clock, and its item stays.
    void iconFadesAcrossTheClock_data()
    {
        QTest::addColumn<QString>("placement");
        QTest::addColumn<QStringList>("from");
        QTest::addColumn<QStringList>("to");
        // Volume, microphone, network | clock | bluetooth, battery: without
        // battery it is two and two, and network goes over.
        const QStringList four{QStringLiteral("volume"), QStringLiteral("microphone"), QStringLiteral("network"), QStringLiteral("bluetooth")};
        const QStringList five = four + QStringList{QStringLiteral("battery")};
        QTest::newRow("one-leaves") << QStringLiteral("bottom-center") << five << four;
        QTest::newRow("one-arrives") << QStringLiteral("bottom-center") << four << five;
        QTest::newRow("top-one-leaves") << QStringLiteral("top-center") << five << four;
    }
    void iconFadesAcrossTheClock()
    {
        QFETCH(QString, placement);
        QFETCH(QStringList, from);
        QFETCH(QStringList, to);
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        m_root->property("tray").value<QObject *>()->setProperty("items", QVariantList{});
        m_controller->setProperty("defaultPlacement", placement);
        m_view->setProperty("alwaysShown", from);
        QTRY_COMPARE(m_controller->property("placement").toString(), placement);
        QTRY_COMPARE(m_view->property("icons").toList().size(), from.size());
        QTRY_VERIFY(!m_view->property("iconsSettling").toBool() && !m_view->property("morphing").toBool());
        QTest::qWait(50);
        const auto item = [&](const QString &id) { return findItem(w->contentItem(), QStringLiteral("icon-") + id); };
        const auto along = [&](const QPointF &p) {
            const QPointF c = m_view->property("drawnClockRect").toRectF().center();
            return m_view->property("vertical").toBool() ? p.y() - c.y() : p.x() - c.x();
        };
        const auto drawnAt = [&](const QString &id) {
            QQuickItem *icon = item(id);
            return icon ? along(icon->mapToItem(m_view, QPointF(icon->width() / 2, icon->height() / 2))) : 1e6;
        };
        const auto layoutAt = [&](const QString &id) {
            QVariant rect;
            QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, rect), Q_ARG(QVariant, id));
            return along(rect.toRectF().center());
        };
        QHash<QString, double> before;
        for (const QString &id : from) {
            QTRY_COMPARE(item(id)->opacity(), 1.0);
            before.insert(id, drawnAt(id));
        }
        const QString tag = QStringLiteral("cross-") + QString::fromLatin1(QTest::currentDataTag());
        shot(tag + QStringLiteral("-0-before"));

        m_view->setProperty("motionScale", 2.0);
        m_view->setProperty("alwaysShown", to);
        QCOMPARE(m_view->property("icons").toList().size(), to.size());
        QString crossing;
        QStringList stays;
        for (const QString &id : from) {
            if (!to.contains(id)) {
                continue;
            }
            if (layoutAt(id) * before.value(id) < 0) {
                QVERIFY2(crossing.isEmpty(), "two cross");
                crossing = id;
            } else {
                stays << id;
            }
        }
        QVERIFY2(!crossing.isEmpty(), "none crosses the clock");
        const QPointer<QQuickItem> icon = item(crossing);
        const double old = before.value(crossing), end = layoutAt(crossing);
        QCoreApplication::processEvents();

        bool across = false, outShot = false, inShot = false;
        int fadingOut = 0, fadingIn = 0;
        double lowest = 1, lastOpacity = 1;
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < 4000) {
            QVERIFY2(icon, "the icon that crosses was made anew");
            const double at = drawnAt(crossing), o = icon->opacity();
            if (qAbs(at - old) < 0.01) {
                QVERIFY2(!across, "it went back");
                QVERIFY2(o <= lastOpacity + 1e-9, qPrintable(QStringLiteral("it lights up where it was (%1 after %2)").arg(o).arg(lastOpacity)));
                fadingOut += o > 0 && o < 1;
                lowest = std::min(lowest, o);
                if (!outShot && o < 0.6) {
                    shot(tag + QStringLiteral("-1-fading-out"));
                    outShot = true;
                }
            } else {
                QVERIFY2(qAbs(at - end) < 1.5, qPrintable(QStringLiteral("drawn at %1, on its way from %2 to %3: it slides").arg(at).arg(old).arg(end)));
                if (!across) {
                    QVERIFY2(lowest < 0.1 && o < 0.5, qPrintable(QStringLiteral("seen at its new place (%1) before it has faded out (it got down to %2)").arg(o).arg(lowest)));
                    QVERIFY2(!m_view->property("closing").toBool(), "it comes in before the others have made room");
                    across = true;
                } else {
                    QVERIFY2(o >= lastOpacity - 1e-9, "it fades out at its new place");
                }
                fadingIn += o > 0 && o < 1;
                if (!inShot && o > 0.4) {
                    shot(tag + QStringLiteral("-2-fading-in"));
                    inShot = true;
                }
            }
            lastOpacity = o;
            for (const QString &id : stays) {
                QVERIFY2(item(id) && item(id)->opacity() == 1.0, qPrintable(id + QStringLiteral(" fades")));
            }
            if (across && o == 1.0) {
                break;
            }
            QTest::qWait(4);
        }
        QVERIFY2(across, "it never got to the other side");
        QVERIFY2(fadingOut > 2 && fadingIn > 2, qPrintable(QStringLiteral("%1 frames fading out, %2 fading in").arg(fadingOut).arg(fadingIn)));
        QTRY_VERIFY(!m_view->property("closing").toBool());
        QCOMPARE(m_view->property("crossingAt").toMap().size(), 0);
        for (const QString &id : to) {
            QTRY_COMPARE(item(id)->opacity(), 1.0);
            QVERIFY2(qAbs(drawnAt(id) - layoutAt(id)) < 1.5, qPrintable(id));
        }
        shot(tag + QStringLiteral("-3-after"));
        m_view->setProperty("motionScale", 0.0);
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume")});
    }

    // The maintainer, 2026-12-17 (round 33): an icon arrives. The icons
    // already there slide apart to make room (240 ms, in-out, as they close a
    // gap), and the new one fades in, in the gap (240 ms, from 120 ms on, as
    // one that leaves in reverse). What the layout says changes at once.
    void iconArrivesInAGap_data()
    {
        QTest::addColumn<QString>("placement");
        QTest::newRow("bottom-right") << QStringLiteral("bottom-right");
        QTest::newRow("bottom-left") << QStringLiteral("bottom-left");
        QTest::newRow("right-bottom") << QStringLiteral("right-bottom");
        QTest::newRow("bottom-center") << QStringLiteral("bottom-center");
    }
    void iconArrivesInAGap()
    {
        QFETCH(QString, placement);
        // Bluetooth comes between network and battery.
        const QStringList from{QStringLiteral("volume"), QStringLiteral("network"), QStringLiteral("battery")};
        const QStringList to{QStringLiteral("volume"), QStringLiteral("network"), QStringLiteral("bluetooth"), QStringLiteral("battery")};
        const QString arriving = QStringLiteral("bluetooth");
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        m_root->property("tray").value<QObject *>()->setProperty("items", QVariantList{});
        m_controller->setProperty("defaultPlacement", placement);
        m_view->setProperty("alwaysShown", from);
        QTRY_COMPARE(m_controller->property("placement").toString(), placement);
        QTRY_COMPARE(m_view->property("icons").toList().size(), from.size());
        QTRY_VERIFY(!m_view->property("iconsSettling").toBool() && !m_view->property("morphing").toBool());
        QTest::qWait(50);
        const auto item = [&](const QString &id) { return findItem(w->contentItem(), QStringLiteral("icon-") + id); };
        const auto along = [&](const QPointF &p) {
            const QPointF c = m_view->property("drawnClockRect").toRectF().center();
            return m_view->property("vertical").toBool() ? p.y() - c.y() : p.x() - c.x();
        };
        const auto drawnAt = [&](const QString &id) {
            QQuickItem *icon = item(id);
            return icon ? along(icon->mapToItem(m_view, QPointF(icon->width() / 2, icon->height() / 2))) : 1e6;
        };
        const auto layoutAt = [&](const QString &id) {
            QVariant rect;
            QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, rect), Q_ARG(QVariant, id));
            return along(rect.toRectF().center());
        };
        const auto reach = [&] { // both bands as drawn, end to end
            double sum = 0;
            for (const char *name : {"bandPill-before", "bandPill-after"}) {
                QQuickItem *pill = findItem(w->contentItem(), QLatin1String(name));
                sum += pill && pill->isVisible() ? pill->width() : 0.0;
            }
            return sum;
        };
        QHash<QString, double> before;
        for (const QString &id : from) {
            QTRY_COMPARE(item(id)->opacity(), 1.0);
            before.insert(id, drawnAt(id));
        }
        const double reachBefore = reach();
        const QString tag = QStringLiteral("arrive-") + QString::fromLatin1(QTest::currentDataTag());
        shot(tag + QStringLiteral("-0-before"));

        m_view->setProperty("motionScale", 2.0);
        m_view->setProperty("alwaysShown", to);
        QCOMPARE(m_view->property("icons").toList().size(), to.size()); // the layout: at once
        QCoreApplication::processEvents(); // the bands' new rectangles (retarget)
        const QPointer<QQuickItem> fresh = item(arriving);
        QVERIFY(fresh);
        QHash<QString, double> end;
        QStringList moving;
        for (const QString &id : from) {
            end.insert(id, layoutAt(id));
            if (qAbs(end.value(id) - before.value(id)) > 1) {
                moving << id;
            }
            // Nothing has jumped (it may have taken its first step).
            QVERIFY2(qAbs(drawnAt(id) - before.value(id)) <= 0.1 * qAbs(end.value(id) - before.value(id)) + 0.01,
                     qPrintable(QStringLiteral("%1 jumped from %2 to %3").arg(id).arg(before.value(id)).arg(drawnAt(id))));
        }
        QVERIFY2(!moving.isEmpty(), "no icon has to make room");
        QVERIFY2(qAbs(reach() - reachBefore) < 4, qPrintable(QStringLiteral("the band went from %1 to %2 at once").arg(reachBefore).arg(reach())));
        QCOMPARE(fresh->opacity(), 0.0);

        QHash<QString, double> last;
        int sliding = 0, fading = 0;
        bool midShot = false;
        double lastOpacity = 0, lastReach = reach();
        QElapsedTimer clock;
        clock.start();
        while ((m_view->property("closing").toBool() || fresh->opacity() < 1) && clock.elapsed() < 4000) {
            double least = 1;
            for (const QString &id : moving) {
                const double p = (drawnAt(id) - before.value(id)) / (end.value(id) - before.value(id));
                QVERIFY2(p > -0.01 && p < 1.01 && p >= last.value(id, 0) - 1e-6, qPrintable(QStringLiteral("%1 at %2 of its way, after %3").arg(id).arg(p).arg(last.value(id))));
                last.insert(id, p);
                least = std::min(least, p);
            }
            for (const QString &id : from) {
                QVERIFY2(item(id)->opacity() == 1.0, qPrintable(id + QStringLiteral(" fades")));
            }
            const double o = fresh->opacity();
            QVERIFY2(qAbs(drawnAt(arriving) - layoutAt(arriving)) < 1.5, "the new icon moves");
            QVERIFY2(least >= 0.5 || o < 0.5, qPrintable(QStringLiteral("it shows (%1) before there is room (%2)").arg(o).arg(least)));
            QVERIFY(o >= lastOpacity);
            QVERIFY2(reach() >= lastReach - 1.01, "the band gets shorter");
            lastOpacity = o;
            lastReach = reach();
            sliding += least > 0 && least < 1;
            fading += o > 0 && o < 1;
            if (!midShot && least >= 0.5) {
                shot(tag + QStringLiteral("-1-making-room"));
                midShot = true;
            }
            QTest::qWait(4);
        }
        QVERIFY2(sliding > 4 && fading > 4, qPrintable(QStringLiteral("%1 frames of the slide, %2 of the fade").arg(sliding).arg(fading)));
        QCOMPARE(fresh->opacity(), 1.0);
        for (const QString &id : to) {
            QVERIFY2(qAbs(drawnAt(id) - layoutAt(id)) < 1.5, qPrintable(id));
        }
        QVERIFY(reach() > reachBefore);
        shot(tag + QStringLiteral("-2-after"));
        m_view->setProperty("motionScale", 0.0);
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume")});
    }

    // The maintainer, 2026-12-17 (round 33): the clock's hint goes at once
    // when the clock is clicked, with either button; it does not fade over
    // the pie that opens.
    // The maintainer, 2026-12-18 (round 35): the status icons and the core's
    // two buttons light up under the pointer as the tray apps' icons do, and
    // name themselves (and their state) on a plate as the clock does: after
    // its wait, fading in; a press puts it away at once, and it comes back on
    // the next hover.
    void systemItemsLightAndNameThemselves()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        for (const char *fake : {"network", "bluetooth", "power", "microphone"}) {
            m_view->setProperty(fake, m_root->property(fake));
        }
        QQmlListReference list(m_root.data(), "testBindings");
        QList<QObject *> bindings;
        for (qsizetype i = 0; i < list.count(); ++i) {
            bindings << list.at(i);
        }
        m_view->setProperty("bindings", QVariant::fromValue(bindings));
        const QStringList ids{QStringLiteral("volume"), QStringLiteral("microphone"), QStringLiteral("network"),
                              QStringLiteral("bluetooth"), QStringLiteral("vpn"), QStringLiteral("battery")};
        m_view->setProperty("alwaysShown", ids);
        m_view->setProperty("recallCount", 2);
        m_view->setProperty("motionScale", 2.0);
        QObject *pie = m_view->property("pie").value<QObject *>();
        QVERIFY(pie);
        const auto middle = [&](QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint(); };
        struct Thing {
            QString item, hint, words;
        };
        QList<Thing> things{{QStringLiteral("icon-volume"), QStringLiteral("iconHint-volume"), QStringLiteral("Volume · 50% · click opens its pie")},
                            {QStringLiteral("icon-microphone"), QStringLiteral("iconHint-microphone"), QStringLiteral("Microphone · In use · click opens its pie")},
                            {QStringLiteral("icon-network"), QStringLiteral("iconHint-network"), QStringLiteral("Wi-Fi · Home · click opens its pie")},
                            {QStringLiteral("icon-bluetooth"), QStringLiteral("iconHint-bluetooth"), QStringLiteral("Bluetooth · Headset · click opens its pie")},
                            {QStringLiteral("icon-vpn"), QStringLiteral("iconHint-vpn"), QStringLiteral("VPN · Off · click opens its pie")},
                            {QStringLiteral("icon-battery"), QStringLiteral("iconHint-battery"), QStringLiteral("Battery · 81% · click opens its pie")},
                            {QStringLiteral("core-recall"), QStringLiteral("coreHint-recall"), QStringLiteral("Notifications · 2 waiting · click shows them")},
                            {QStringLiteral("core-overview"), QStringLiteral("coreHint-overview"), QStringLiteral("Window overview · not available")}};
        for (const Thing &t : things) {
            QQuickItem *item = findItem(w->contentItem(), t.item);
            QQuickItem *hint = findItem(w->contentItem(), t.hint);
            QVERIFY2(item && hint, qPrintable(t.item));
            QQuickItem *outline = findItem(item, QStringLiteral("hoverOutline"));
            QVERIFY2(outline, qPrintable(t.item));
            QCOMPARE(findItem(hint, QStringLiteral("hintText"))->property("text").toString(), t.words);
            const QPoint at = middle(item);
            QTest::mouseMove(w, QPoint(10, 10));
            QTRY_VERIFY2(!outline->isVisible() && !hint->isVisible(), qPrintable(t.item));
            QTest::mouseMove(w, at);
            QTRY_COMPARE(outline->opacity(), 1.0);
            QTRY_COMPARE(hint->opacity(), 1.0);
            // On the screen side of it (the bottom edge: above), and on screen.
            const QRectF plate = hint->mapRectToScene(QRectF(0, 0, hint->width(), hint->height()));
            QVERIFY2(plate.bottom() < item->mapToScene(QPointF(0, 0)).y() && plate.top() >= 0, qPrintable(t.item));
            shot(QStringLiteral("hover-") + t.item.section(u'-', 1));
            // A press: gone at once, no fade.
            QTest::mousePress(w, Qt::LeftButton, {}, at);
            QVERIFY2(!hint->isVisible() && hint->opacity() == 0.0, qPrintable(t.item));
            QTest::qWait(60);
            QVERIFY(!hint->isVisible());
            QTest::mouseRelease(w, Qt::LeftButton, {}, at);
            QVERIFY(!hint->isVisible());
            if (pie->property("open").toBool()) {
                QMetaObject::invokeMethod(pie, "dismiss");
                QTRY_VERIFY(!pie->property("open").toBool());
            }
            // Back on the next hover, fading in as before.
            QTest::mouseMove(w, QPoint(10, 10));
            QTRY_VERIFY(!hint->isVisible());
            QTest::mouseMove(w, at + QPoint(1, 0));
            QTRY_VERIFY(hint->opacity() > 0 && hint->opacity() < 1);
            QTRY_COMPARE(hint->opacity(), 1.0);
        }
        // A tray app's icon, as it was, for the frames beside these.
        QQuickItem *app = findItem(w->contentItem(), QStringLiteral("icon-app/StatusNotifierItem"));
        QVERIFY(app);
        QTest::mouseMove(w, QPoint(10, 10));
        QTest::mouseMove(w, middle(app));
        QTRY_COMPARE(findItem(app, QStringLiteral("hoverOutline"))->opacity(), 1.0);
        QTest::qWait(900);
        shot(QStringLiteral("hover-tray-app"));
        QTest::mouseMove(w, QPoint(10, 10));
        m_view->setProperty("motionScale", 0.0);
        m_view->setProperty("recallCount", 0);
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume")});
    }

    void hintGoesAtOnceOnClick()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQuickItem *tip = findItem(w->contentItem(), QStringLiteral("clockTip"));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QVERIFY(tip && pie);
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        m_view->setProperty("motionScale", 2.0);
        for (const Qt::MouseButton button : {Qt::LeftButton, Qt::RightButton}) {
            const QString tag = QStringLiteral("hint-") + (button == Qt::LeftButton ? QStringLiteral("left") : QStringLiteral("right"));
            QTest::mouseMove(w, QPoint(10, 10));
            QTRY_VERIFY(!tip->isVisible());
            QTest::mouseMove(w, clock);
            QTRY_COMPARE(tip->opacity(), 1.0);
            shot(tag + QStringLiteral("-0-hover"));
            QTest::mousePress(w, button, {}, clock);
            QVERIFY(pie->property("open").toBool());
            QVERIFY2(!tip->isVisible() && tip->opacity() == 0.0, qPrintable(QStringLiteral("still shown at %1").arg(tip->opacity())));
            shot(tag + QStringLiteral("-1-pressed"));
            QTest::qWait(60);
            QVERIFY(!tip->isVisible());
            QTest::mouseRelease(w, button, {}, clock);
            QVERIFY(!tip->isVisible());
            shot(tag + QStringLiteral("-2-released"));
            QMetaObject::invokeMethod(pie, "dismiss");
            QTRY_VERIFY(!pie->property("open").toBool());
        }
        // Hovered again, it comes back after its wait, fading in as before.
        QTest::mouseMove(w, QPoint(10, 10));
        QTRY_VERIFY(!tip->isVisible());
        QTest::mouseMove(w, clock + QPoint(1, 0));
        QTRY_VERIFY(tip->opacity() > 0 && tip->opacity() < 1);
        QTRY_COMPARE(tip->opacity(), 1.0);
        QTest::mouseMove(w, QPoint(10, 10));
        QTRY_VERIFY(!tip->isVisible());
        m_view->setProperty("motionScale", 0.0);
    }

    // The clock's ring and its hint fade in and out in 240 ms, as the rings
    // of the icons beside it (the motion studies of 2026-12-16); with no
    // motion they are there and gone at once.
    void clockRingAndHintFade()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQuickItem *ring = findItem(w->contentItem(), QStringLiteral("hoverRing"));
        QQuickItem *tip = findItem(w->contentItem(), QStringLiteral("clockTip"));
        QVERIFY(ring && tip);
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mouseMove(w, QPoint(10, 10));
        QTRY_VERIFY(!ring->isVisible() && !tip->isVisible());
        QTest::mouseMove(w, clock);
        QCOMPARE(ring->opacity(), 1.0); // no motion: at once
        QVERIFY(!tip->isVisible());     // after its wait
        QTRY_VERIFY(tip->isVisible());
        QCOMPARE(tip->opacity(), 1.0);
        QTest::mouseMove(w, QPoint(11, 10));
        QVERIFY(!ring->isVisible() && !tip->isVisible());

        m_view->setProperty("motionScale", 2.0);
        // Every value between 0 and 1 counts as a frame of the fade.
        const auto fades = [](QQuickItem *item, double to) {
            int between = 0;
            QElapsedTimer clock;
            clock.start();
            while (item->opacity() != to && clock.elapsed() < 5000) {
                between += item->opacity() > 0 && item->opacity() < 1;
                QTest::qWait(8);
            }
            return item->opacity() == to ? between : -1;
        };
        QTest::mouseMove(w, clock + QPoint(1, 0));
        QVERIFY(ring->opacity() < 0.5);
        QVERIFY(fades(ring, 1) > 4);
        QCOMPARE(tip->opacity(), 0.0);
        QVERIFY(fades(tip, 1) > 4);
        QTest::mouseMove(w, QPoint(12, 10));
        QVERIFY(ring->opacity() > 0.5 && tip->opacity() > 0.5);
        QVERIFY(fades(ring, 0) > 4);
        QVERIFY(fades(tip, 0) >= 0);
        QVERIFY(!ring->isVisible() && !tip->isVisible());
        m_view->setProperty("motionScale", 0.0);
    }

    // Going behind a fullscreen app fades; gone (the host unmaps) only then.
    void fadesBehind()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QTRY_VERIFY(!m_view->property("zoomSettling").toBool());
        m_view->setProperty("motionScale", 2.0);
        QVariantMap full = window(QStringLiteral("game"), {0, 0, 1280, 800});
        full.insert(QStringLiteral("fullscreen"), true);
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{full}));
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("behind"));
        QVERIFY(!m_view->property("gone").toBool());
        QTRY_VERIFY(m_view->property("gone").toBool());
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{}));
        QVERIFY(!m_view->property("gone").toBool());
    }

    // Rule 4.2 (maintainer, 2026-12-04): a clock fan's slices reach in
    // under the clock at every pie zoom and Timepiece size.
    void clockFanReachesUnderTheClock()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        for (const QString &size : {QStringLiteral("theme"), QStringLiteral("larger")}) {
            m_view->setProperty("size", size);
            for (const auto &[kind, button] : {std::pair{QStringLiteral("home"), Qt::LeftButton},
                                              std::pair{QStringLiteral("tray"), Qt::RightButton}}) {
            for (const double zoom : {0.5, 1.0, 2.0}) {
                QMetaObject::invokeMethod(m_view, "setFanZoom", Q_ARG(QVariant, kind), Q_ARG(QVariant, zoom));
                QTest::qWait(60);
                const QRectF clock = m_view->property("clockRect").toRectF();
                QTest::mouseClick(w, button, {}, clock.center().toPoint());
                QVERIFY(pie->property("open").toBool());
                QCOMPARE(m_view->property("openPie").toString(), kind);
                QVERIFY(!m_view->property("pieAbove").toBool());
                const QVariantMap level = pie->property("levels").toList().first().toMap();
                if (!level.contains(QStringLiteral("anchorRadius"))) {
                    QSKIP("an engine from before pie-engine#64");
                }
                // To the clock's far edge from the apex.
                const QPointF apex(level.value(QStringLiteral("x")).toDouble(), level.value(QStringLiteral("y")).toDouble());
                QCOMPARE(level.value(QStringLiteral("anchorRadius")).toDouble(), QLineF(apex, clock.center()).length() + clock.height() / 2);
                // Drawn from within the clock: no ring of nothing round it.
                const double apexToEdge = clock.height() / 2 - (clock.center().y() - level.value(QStringLiteral("y")).toDouble());
                QVERIFY2(level.value(QStringLiteral("innerRadius")).toDouble() <= apexToEdge,
                         qPrintable(QStringLiteral("%1 > %2").arg(level.value(QStringLiteral("innerRadius")).toDouble()).arg(apexToEdge)));
                QMetaObject::invokeMethod(pie, "dismiss");
                // A click low on the clock leaves the fan open too.
                QTest::mouseClick(w, button, {}, QPoint(int(clock.center().x()), int(clock.bottom()) - 2));
                QVERIFY(pie->property("open").toBool());
                QMetaObject::invokeMethod(pie, "dismiss");
            }
            }
        }
        QMetaObject::invokeMethod(m_view, "resetZooms");
    }

    // LW-70: the Timepiece pie (a clock's pie) sits under The Timepiece, but
    // once a submenu opens, the pie is drawn over the bands and the clock, so
    // the child ring is not hidden under them; a new clock pie is under again.
    void clockPieSubmenuIsOnTop()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mouseClick(w, Qt::RightButton, {}, clock);
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("tray"));
        QVERIFY(!m_view->property("pieOnTop").toBool());
        const QPoint p = slicePoint(pie, QStringLiteral("Clock face"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(pie->property("levels").toList().size(), 2);
        QVERIFY(m_view->property("pieOnTop").toBool());
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
        QTest::mouseClick(w, Qt::RightButton, {}, clock);
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("tray"));
        QVERIFY(!m_view->property("pieOnTop").toBool());
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
    }

    // Rules 4.13 and 4.14: a pie from a band is drawn above The Timepiece,
    // and nothing it covers takes a click.
    void bandPiesSitAboveTheTimepiece()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QTest::mouseClick(w, Qt::LeftButton, {}, bandPoint(m_view->property("statusBandRect").toRectF()).toPoint());
        QVERIFY(pie->property("open").toBool());
        QVERIFY(m_view->property("pieAbove").toBool());
        const QVariantMap level = pie->property("levels").toList().first().toMap();
        QVERIFY(!level.value(QStringLiteral("hubless")).toBool());
        QVariant covers;
        QMetaObject::invokeMethod(m_view, "pieCovers", Q_RETURN_ARG(QVariant, covers),
                                  Q_ARG(QVariant, level.value(QStringLiteral("x"))),
                                  Q_ARG(QVariant, level.value(QStringLiteral("y")).toDouble() - 5));
        QVERIFY(covers.toBool());
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // System Settings' Fan tab: a stored [Layouts] <id>@fan reorders the pie.
    void storedFanLayoutReordersThePie()
    {
#ifdef TICKTOCK_TIMEPIECE_HAVE_FORMLAYOUTS
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QTemporaryFile rc;
        QVERIFY(rc.open());
        rc.write("[Layouts]\ntimepiece@fan=item:configure,item:move\n");
        rc.close();
        FormLayouts layouts(rc.fileName());
        m_view->setProperty("formLayouts", QVariant::fromValue<QObject *>(&layouts));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QTest::mouseClick(w, Qt::RightButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(labels(pie).size(), 2);
        QVERIFY(slicePoint(pie, QStringLiteral("Configure…")).x() < slicePoint(pie, QStringLiteral("Move")).x());
        QMetaObject::invokeMethod(pie, "dismiss");
        m_view->setProperty("formLayouts", QVariant::fromValue<QObject *>(nullptr));
#else
        QSKIP("built without TickTock::PieEngineCore");
#endif
    }

    // The shared sizing rule: the clock follows the screen, between clamps,
    // and the pills and band glyphs follow the clock.
    void sizedFromTheScreen()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        const QSize before = w->size();
        const std::pair<QSize, double> screens[] = {{{1024, 600}, 44.0}, {{1366, 768}, 46.08}, {{1920, 1080}, 64.8}, {{3840, 2160}, 80.0}};
        for (const auto &[size, clock] : screens) {
            w->resize(size);
            QTRY_COMPARE(m_view->width(), qreal(size.width()));
            QTRY_COMPARE(m_view->property("clockSize").toDouble(), clock);
            const double pill = m_view->property("pillThickness").toDouble();
            QVERIFY(std::abs(pill / clock - 0.6) < 0.01);
            const double glyph = m_view->property("glyphSize").toDouble();
            QVERIFY(std::abs(glyph - 0.56 * pill) <= 0.5);
            const QRectF r = m_view->property("clockRect").toRectF();
            QVERIFY(r.bottom() <= size.height() && std::abs(r.center().x() - size.width() / 2.0) <= 1);
        }
        w->resize(before);
        QTRY_COMPARE(m_view->width(), qreal(before.width()));
    }

    // LW-77: a window maximizes while a pie from a band is open. The pie
    // holds The Timepiece still (nothing moves under it); when it closes, the
    // bead goes to its corner and the bands are built again there. Nothing
    // keeps the old band items: the pie, its input and the hover count carry
    // on, and the next pie from the band opens.
    void bandPieOpenWhenAWindowMaximizes()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        QTest::mouseMove(w, band);
        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("status"));
        QMetaObject::invokeMethod(m_controller, "setWindows",
                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 800}, true)}));
        // Held still while the pie is open.
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("placed"));
        QVERIFY(pie->property("open").toBool());
        QTest::mouseMove(w, band + QPoint(0, -120)); // over the pie, through its input
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
        QTRY_COMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
        QCOMPARE(m_controller->property("placement").toString(), QStringLiteral("bottom-right"));
        QTRY_VERIFY(!m_view->property("morphing").toBool());
        // Back home: the bands are built again, found afresh, and work.
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{}));
        QTRY_COMPARE(m_controller->property("presence").toString(), QStringLiteral("placed"));
        QTRY_VERIFY(!m_view->property("morphing").toBool());
        QVERIFY(m_view->property("statusBandsHovered").toInt() >= 0);
        const QPoint again = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        QTest::mouseClick(w, Qt::LeftButton, {}, again);
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("status"));
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
    }

    // Rule 4.23: a flicked bead carries on and settles on an edge, on screen.
    void flickTheBead()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        // Not maximized, so the bead stays at bottom center (LW-77) with
        // room on its right to be flicked into.
        QMetaObject::invokeMethod(m_controller, "setWindows",
                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 799})}));
        const QPoint c = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mousePress(w, Qt::LeftButton, {}, c);
        QPoint p = c;
        for (int i = 1; i <= 8; ++i) {
            QTest::qWait(10);
            p = c + QPoint(40 * i, 0); // quickly to the right, along the edge
            QTest::mouseMove(w, p);
        }
        QTest::mouseRelease(w, Qt::LeftButton, {}, p);
        const QPointF rest = m_controller->property("clock").toPointF();
        QVERIFY2(rest.x() > p.x() + 40 && rest.x() <= 1280 - 22, qPrintable(QString::number(rest.x())));
        QCOMPARE(rest.y(), qreal(c.y()));
    }

    void dragTheBead()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QMetaObject::invokeMethod(m_controller, "setWindows",
                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 800}, true)}));
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
        const QPoint c = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mousePress(w, Qt::LeftButton, {}, c);
        QPoint p = c;
        for (int i = 1; i <= 10; ++i) {
            p = c + (QPoint(1270, 300) - c) * i / 10;
            QTest::mouseMove(w, p);
        }
        QCOMPARE(m_view->property("dragging").toString(), QStringLiteral("bead"));
        QTest::mouseRelease(w, Qt::LeftButton, {}, p);
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
        QCOMPARE(m_controller->property("placement").toString(), QStringLiteral("right-top"));
        QCOMPARE(m_controller->property("clock").toPointF(), QPointF(1250, 300));
        QCOMPARE(m_controller->property("defaultPlacement").toString(), QStringLiteral("bottom-center")); // the bead is not the default
        // A click opens it there, running along the right edge.
        QTRY_COMPARE(m_view->property("clockRect").toRectF().center(), QPointF(1250, 300));
        QTest::mouseClick(w, Qt::LeftButton, {}, QPoint(1252, 300));
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("open-bead"));
        QVERIFY(m_controller->property("vertical").toBool());
    }

    // Woken, the bead opens with the look of the zone it sits in now, not of
    // its default placement (the maintainer, 2026-12-18): right-aligned near
    // the right end of an edge, left-aligned near the left, centered near the
    // middle; on a side edge aligned to its top or bottom end (no side
    // placement is centered). The zones are the placements' own: the one on
    // the bead's edge whose clock spot is nearest. It opens from the bead's
    // spot, not from home. The default stays bottom center throughout.
    void wokenBeadTakesTheLookOfWhereItSits_data()
    {
        QTest::addColumn<QPoint>("drop");
        QTest::addColumn<QString>("placement");
        QTest::addColumn<QString>("clockAt"); // where the clock is in the opened Timepiece: start, middle, end
        // Quarter fans only in a real corner; elsewhere the half fan of the
        // edge, the aligned look too (the maintainer, 2026-12-18).
        QTest::addColumn<bool>("quarterFan");
        QTest::addRow("bottom-right corner") << QPoint(1278, 798) << u"bottom-right"_s << u"end"_s << true;
        QTest::addRow("bottom edge, right zone") << QPoint(1080, 798) << u"bottom-right"_s << u"end"_s << false;
        QTest::addRow("bottom-left corner") << QPoint(2, 798) << u"bottom-left"_s << u"start"_s << true;
        QTest::addRow("bottom edge, middle") << QPoint(760, 798) << u"bottom-center"_s << u"middle"_s << false;
        QTest::addRow("top edge, right zone") << QPoint(1100, 2) << u"top-right"_s << u"end"_s << false;
        QTest::addRow("right edge, bottom zone") << QPoint(1278, 560) << u"right-bottom"_s << u"end"_s << false;
        QTest::addRow("right edge, bottom corner") << QPoint(1279, 790) << u"right-bottom"_s << u"end"_s << true;
        QTest::addRow("left edge, top zone") << QPoint(2, 260) << u"left-top"_s << u"start"_s << false;
    }
    void wokenBeadTakesTheLookOfWhereItSits()
    {
        QFETCH(QPoint, drop);
        QFETCH(QString, placement);
        QFETCH(QString, clockAt);
        QFETCH(bool, quarterFan);
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QCOMPARE(m_controller->property("defaultPlacement").toString(), QStringLiteral("bottom-center"));
        // Frames of the corner case: the bead, halfway open, open.
        const QByteArray shots = placement == u"bottom-right"_s && drop.x() > 1200 ? qgetenv("TICKTOCK_TIMEPIECE_SNAPSHOT") : QByteArray();
        // Set before the bead exists (a new delay starts the core afresh).
        m_controller->setProperty("rebeadDelay", shots.isEmpty() ? 1000 : 4000);
        QMetaObject::invokeMethod(m_controller, "setWindows",
                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 800}, true)}));
        const auto clear = qScopeGuard([&] {
            m_view->setProperty("motionScale", 0.0);
            QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{}));
        });
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
        // Dragged there by hand, slowly enough not to be flicked on.
        const QPoint c = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mousePress(w, Qt::LeftButton, {}, c);
        QPoint p = c;
        for (int i = 1; i <= 10; ++i) {
            p = c + (drop - c) * i / 10;
            QTest::mouseMove(w, p);
        }
        QCOMPARE(m_view->property("dragging").toString(), QStringLiteral("bead"));
        QTest::qWait(200); // held still: no flick
        QTest::mouseRelease(w, Qt::LeftButton, {}, p);
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
        QCOMPARE(m_controller->property("placement").toString(), placement);
        const QPointF bead = m_controller->property("clock").toPointF();
        QTRY_COMPARE(m_view->property("clockRect").toRectF().center(), bead);

        const auto shot = [&](const char *name) {
            if (!shots.isEmpty()) {
                QVERIFY(w->grabWindow().save(QString::fromLocal8Bit(shots) + QStringLiteral("-bead-wake-") + QLatin1String(name) + QStringLiteral(".png")));
            }
        };
        shot("0-bead");
        if (!shots.isEmpty()) {
            m_view->setProperty("motionScale", 2.0); // the opening at 1200 ms, caught halfway
        }
        QTest::mouseClick(w, Qt::LeftButton, {}, bead.toPoint());
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("open-bead"));
        if (!shots.isEmpty()) {
            QTest::qWait(600);
            shot("1-mid");
            QTest::qWait(1200);
            QTRY_VERIFY(!m_view->property("morphing").toBool());
            shot("2-open");
        }
        // The look of the zone it sits in, whatever the default.
        QCOMPARE(m_controller->property("placement").toString(), placement);
        QCOMPARE(m_controller->property("centeredLayout").toBool(), clockAt == u"middle"_s);
        // It opens from the bead's spot: the clock stays where the bead was.
        QCOMPARE(m_controller->property("clock").toPointF(), bead);
        QTRY_COMPARE(m_view->property("clockRect").toRectF().center(), bead);
        // Drawn that way: the clock at the end of the pills it sits at, or
        // between them when centered.
        const QRectF fp = m_controller->property("footprint").toRectF();
        const QRectF clock = m_view->property("clockRect").toRectF();
        const bool vertical = m_controller->property("vertical").toBool();
        const double start = vertical ? fp.top() : fp.left(), end = vertical ? fp.bottom() : fp.right();
        const double lo = vertical ? clock.top() : clock.left(), hi = vertical ? clock.bottom() : clock.right();
        QVERIFY(QRectF(0, 0, 1280, 800).contains(fp));
        QVERIFY2(fp.contains(clock.adjusted(0.5, 0.5, -0.5, -0.5)), qPrintable(u"footprint %1,%2 %3x%4"_s.arg(fp.x()).arg(fp.y()).arg(fp.width()).arg(fp.height())));
        if (clockAt == u"start"_s) {
            QVERIFY2(qAbs(lo - start) < 0.5, qPrintable(u"clock from %1, footprint from %2"_s.arg(lo).arg(start)));
        } else if (clockAt == u"end"_s) {
            QVERIFY2(qAbs(hi - end) < 0.5, qPrintable(u"clock to %1, footprint to %2"_s.arg(hi).arg(end)));
        } else {
            QVERIFY2(lo > start + 1 && hi < end - 1, qPrintable(u"clock %1 to %2 in %3 to %4"_s.arg(lo).arg(hi).arg(start).arg(end)));
        }
        // The fan from its clock: a quarter only in a real corner.
        QVariantMap fan;
        QVERIFY(QMetaObject::invokeMethod(m_controller, "fanAt", Q_RETURN_ARG(QVariantMap, fan),
                                          Q_ARG(qreal, vertical ? bead.y() : bead.x()), Q_ARG(qreal, 0), Q_ARG(bool, true), Q_ARG(bool, true)));
        QCOMPARE(fan.value(u"corner"_s).toBool(), quarterFan);
        // Afterwards (rule 4.18): it stays where it woke, and left alone it
        // folds back into the bead on the same spot.
        m_view->setProperty("motionScale", 0.0);
        QTRY_COMPARE_WITH_TIMEOUT(m_controller->property("presence").toString(), QStringLiteral("bead"), 6000);
        QCOMPARE(m_controller->property("placement").toString(), placement);
        QCOMPARE(m_controller->property("clock").toPointF(), bead);
    }

    // Rules 4.12 and 4.14: a tray app asking for attention shows with its
    // icon; a click activates it; a right-click opens its own menu as a fan

    // Rule 4.13: live values, the dial for Volume and Brightness, flip slices
    // for Do not disturb and Night light, power profiles for Battery
    // (tick-tock-controls' ControlHost between the input and the pie).
    // The removable devices pie (the maintainer, 2026-12-22): Safely remove
    // is pulled past the rim, at the far end (rules 2.14, 2.29); a click
    // only aims it; a controller's trigger pulls it (ControlHost.pull).
    void devicesPullToRemove()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *devices = m_root->property("devices").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        QObject *controls = m_view->property("controls").value<QObject *>();
        QVERIFY(devices && pie && controls);
        const auto slices = [&] {
            QStringList out;
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                out << v.toMap().value(QStringLiteral("label")).toString();
            }
            return out.join(u'|');
        };
        const QVariantMap volume{{QStringLiteral("id"), QStringLiteral("vol")}, {QStringLiteral("label"), QStringLiteral("STICK")},
                                 {QStringLiteral("mounted"), true}, {QStringLiteral("busy"), QString()}, {QStringLiteral("error"), QString()},
                                 {QStringLiteral("fullness"), QStringLiteral("40% full")}, {QStringLiteral("canMount"), false}};
        const QVariantMap stick{{QStringLiteral("id"), QStringLiteral("stick")}, {QStringLiteral("label"), QStringLiteral("USB Stick")},
                                {QStringLiteral("icon"), QStringLiteral("drive-removable-media-usb-pendrive")}, {QStringLiteral("ejectable"), false},
                                {QStringLiteral("busy"), QString()}, {QStringLiteral("error"), QString()}, {QStringLiteral("safe"), false},
                                {QStringLiteral("fullness"), QStringLiteral("40% full")}, {QStringLiteral("volumes"), QVariantList{volume}}};
        devices->setProperty("calls", QStringList());
        devices->setProperty("devices", QVariantList{stick});
        m_view->setProperty("devices", QVariant::fromValue(devices));
        auto gone = qScopeGuard([&] {
            if (pie->property("open").toBool()) {
                QMetaObject::invokeMethod(pie, "dismiss");
            }
            m_view->setProperty("devices", QVariant::fromValue<QObject *>(nullptr));
        });
        QVariant opened;
        QMetaObject::invokeMethod(m_view, "openIndicator", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QStringLiteral("devices")),
                                  Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()));
        QTRY_VERIFY(pie->property("open").toBool());
        QCOMPARE(slices(), QStringLiteral("Open|Removable devices settings…|Safely remove"));
        // Aimed by keys (steps), as a controller's stick aims it.
        for (int i = 0; i < 8 && !controls->property("pullAimed").toBool(); ++i) {
            QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
        }
        QVERIFY(controls->property("pullAimed").toBool());
        // (A click only aims it: the e2e case devices.) The trigger half in,
        // nothing yet; to the notch and let go: removed.
        QMetaObject::invokeMethod(controls, "pull", Q_ARG(qreal, 0.5));
        QTest::qWait(100);
        QCOMPARE(devices->property("calls").toStringList(), QStringList());
        QMetaObject::invokeMethod(controls, "pull", Q_ARG(qreal, 1.0));
        QMetaObject::invokeMethod(controls, "pull", Q_ARG(qreal, 0.0));
        QTRY_COMPARE(devices->property("calls").toStringList(), QStringList{QStringLiteral("remove stick")});
    }

    // Missing tools 1, 11 and 12 (the maintainer approved, 2026-12-22): the
    // Battery pie's keyboard light, Keep awake naming the apps that block
    // sleep, the other batteries and the battery's health; the Battery glyph
    // shows while something keeps the machine awake.
    void batteryPieMore()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *power = m_root->property("power").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        m_view->setProperty("power", QVariant::fromValue(power));
        // The host's bindings, the keyboard light and Keep awake among them.
        const QVariant bindingsBefore = m_view->property("bindings");
        QQmlListReference list(m_root.data(), "testBindings");
        QList<QObject *> bs;
        for (qsizetype i = 0; i < list.count(); ++i) {
            bs << list.at(i);
        }
        m_view->setProperty("bindings", QVariant::fromValue(bs));
        // The fake has a battery, which shows while it exists unless Plasma
        // hides it: hidden here, so rule 4.12 decides.
        m_view->setProperty("plasmaTray", QVariantMap{{QStringLiteral("hidden"), QStringList{QStringLiteral("org.kde.plasma.battery")}}});
        auto reset = qScopeGuard([&] {
            if (pie->property("open").toBool()) {
                QMetaObject::invokeMethod(pie, "dismiss");
            }
            power->setProperty("inhibitors", QStringList());
            power->setProperty("batteries", QVariantList());
            power->setProperty("health", -1);
            m_view->setProperty("plasmaTray", QVariantMap{});
            m_view->setProperty("power", QVariant::fromValue<QObject *>(nullptr));
            m_view->setProperty("bindings", bindingsBefore);
        });
        const auto shows = [&] {
            for (const QVariant &v : m_view->property("visibleStatus").toList()) {
                if (v.toMap().value(QStringLiteral("id")).toString() == QStringLiteral("battery")) {
                    return true;
                }
            }
            return false;
        };
        QVERIFY(!shows());
        power->setProperty("inhibitors", QStringList{QStringLiteral("Video Player")});
        QVERIFY(shows());
        power->setProperty("batteries", QVariantList{QVariantMap{{QStringLiteral("name"), QStringLiteral("Mouse")}, {QStringLiteral("kind"), QStringLiteral("mouse")},
                                                                 {QStringLiteral("percentage"), 40}},
                                                     QVariantMap{{QStringLiteral("name"), QStringLiteral("Headset")}, {QStringLiteral("kind"), QStringLiteral("headset")},
                                                                 {QStringLiteral("percentage"), 75}}});
        power->setProperty("health", 87);
        const int before = power->property("refreshes").toInt();
        QVariant opened;
        QMetaObject::invokeMethod(m_view, "openIndicator", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QStringLiteral("battery")),
                                  Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()));
        QTRY_VERIFY(pie->property("open").toBool());
        QCOMPARE(power->property("refreshes").toInt(), before + 1); // read again as it opens
        const auto slices = [&] {
            QMap<QString, QString> out;
            QStringList order;
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                out[v.toMap().value(QStringLiteral("label")).toString()] = v.toMap().value(QStringLiteral("description")).toString();
                order << v.toMap().value(QStringLiteral("label")).toString();
            }
            return std::make_pair(order.join(u'|'), out);
        };
        const auto [order, descriptions] = slices();
        QCOMPARE(order, QStringLiteral("Power save|Balanced|Performance|Brightness|Keyboard light|Keep awake|Other batteries|Power settings…"));
        QCOMPARE(descriptions.value(QStringLiteral("Keep awake")), QStringLiteral("Video Player"));
        QCOMPARE(descriptions.value(QStringLiteral("Other batteries")), QStringLiteral("2 devices"));
        QCOMPARE(descriptions.value(QStringLiteral("Power settings…")), QStringLiteral("Battery health 87%"));
        // Other batteries opens the list.
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 6));
        QTRY_COMPARE(slices().first, QStringLiteral("Mouse|Headset"));
        QCOMPARE(slices().second.value(QStringLiteral("Headset")), QStringLiteral("75%"));
    }

    // Missing tools 6 to 8 (the maintainer approved, 2026-12-22): the Network
    // pie's Airplane mode, hotspot and VPNs; eight slots at most, the rest of
    // the networks in a submenu; airplane mode shows the Network glyph.
    void networkPieMore()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *network = m_root->property("network").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        QObject *airplane = m_root->findChild<QObject *>(QStringLiteral("airplane"));
        QVERIFY(airplane);
        m_view->setProperty("network", QVariant::fromValue(network));
        // The host's bindings, Airplane mode and the hotspot among them.
        const QVariant bindingsBefore = m_view->property("bindings");
        QQmlListReference list(m_root.data(), "testBindings");
        QList<QObject *> bs;
        for (qsizetype i = 0; i < list.count(); ++i) {
            bs << list.at(i);
        }
        m_view->setProperty("bindings", QVariant::fromValue(bs));
        auto reset = qScopeGuard([&] {
            if (pie->property("open").toBool()) {
                QMetaObject::invokeMethod(pie, "dismiss");
            }
            airplane->setProperty("current", 0);
            network->setProperty("vpnConnections", QVariantList());
            network->setProperty("hotspot", false);
            m_view->setProperty("network", QVariant::fromValue<QObject *>(nullptr));
            m_view->setProperty("bindings", bindingsBefore);
        });
        const auto labels = [&] {
            QStringList out;
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                out << v.toMap().value(QStringLiteral("label")).toString();
            }
            return out.join(u'|');
        };
        const auto glyphs = [&] {
            QStringList out;
            for (const QVariant &v : m_view->property("visibleStatus").toList()) {
                out << v.toMap().value(QStringLiteral("id")).toString();
            }
            return out;
        };
        QVERIFY(!glyphs().contains(QStringLiteral("network")));
        airplane->setProperty("current", 1);
        QTRY_VERIFY(glyphs().contains(QStringLiteral("network")));
        QVariant state;
        QMetaObject::invokeMethod(m_view, "indicatorState", Q_RETURN_ARG(QVariant, state), Q_ARG(QVariant, QStringLiteral("network")));
        QCOMPARE(state.toString(), QStringLiteral("Airplane mode"));
        airplane->setProperty("current", 0);
        // Shown, so the pie opens from its icon, as a person sees it.
        const QStringList shownBefore = m_view->property("alwaysShown").toStringList();
        m_view->setProperty("alwaysShown", shownBefore + QStringList{QStringLiteral("network")});
        auto unshow = qScopeGuard([&] { m_view->setProperty("alwaysShown", shownBefore); });
        QTRY_VERIFY(glyphs().contains(QStringLiteral("network")));

        // Six networks, the hotspot up and two VPNs: two networks, then the rest.
        QVariantList six;
        for (int i = 0; i < 6; ++i) {
            six << QVariantMap{{QStringLiteral("ssid"), QStringLiteral("Net %1").arg(i)}, {QStringLiteral("strength"), 70 - i * 10},
                               {QStringLiteral("secured"), false}, {QStringLiteral("active"), i == 0}, {QStringLiteral("known"), i == 0}};
        }
        network->setProperty("hotspot", true);
        network->setProperty("vpnConnections",
                             QVariantList{QVariantMap{{QStringLiteral("path"), QStringLiteral("/s/1")}, {QStringLiteral("name"), QStringLiteral("Work")}, {QStringLiteral("active"), false}},
                                          QVariantMap{{QStringLiteral("path"), QStringLiteral("/s/2")}, {QStringLiteral("name"), QStringLiteral("Tunnel")}, {QStringLiteral("active"), false}}});
        const int reads = network->property("vpnReads").toInt();
        QVariant opened;
        QTest::qWait(400); // the band has settled
        QMetaObject::invokeMethod(m_view, "openIndicator", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QStringLiteral("network")),
                                  Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()));
        QTRY_VERIFY(pie->property("open").toBool());
        QCOMPARE(network->property("vpnReads").toInt(), reads + 1); // read again as it opens
        QVERIFY(QMetaObject::invokeMethod(network, "answerScan"));
        network->setProperty("networks", six);
        QMetaObject::invokeMethod(network, "networksChanged");
        QTRY_COMPARE(labels(), QStringLiteral("Wi-Fi|Net 0|More networks|Airplane mode|Hotspot|Hotspot details|VPN|Network settings…"));
        keepPicture(w, QStringLiteral("network-pie"));
        // While it is up, Hotspot details names it (its password is in the window).
        for (int i = 0; i < 10; ++i) {
            QVariant aimed;
            QMetaObject::invokeMethod(m_view, "aimedSliceId", Q_RETURN_ARG(QVariant, aimed));
            if (aimed.toString() == QStringLiteral("hotspot-details")) {
                break;
            }
            QMetaObject::invokeMethod(pie, "step", Q_ARG(int, 1));
        }
        QCOMPARE(pie->property("hubDescription").toString(), QStringLiteral("Desk-hotspot"));
        QSignalSpy details(m_view, SIGNAL(hotspotDetailsRequested()));
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 5));
        QTRY_COMPARE(details.count(), 1);
        QVariant reopened;
        QMetaObject::invokeMethod(m_view, "openIndicator", Q_RETURN_ARG(QVariant, reopened), Q_ARG(QVariant, QStringLiteral("network")),
                                  Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()));
        QTRY_VERIFY(pie->property("open").toBool());
        keepPicture(w, QStringLiteral("network-hotspot"));
        // The VPNs: choosing one connects it. (Reopened, the pie scans again,
        // so the VPN slice is found by its name, not its place.)
        int vpnIndex = -1;
        for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
            if (v.toMap().value(QStringLiteral("label")).toString() == QStringLiteral("VPN")) {
                vpnIndex = v.toMap().value(QStringLiteral("index")).toInt();
            }
        }
        QVERIFY(vpnIndex >= 0);
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, vpnIndex));
        QTRY_COMPARE(labels(), QStringLiteral("Work|Tunnel"));
        keepPicture(w, QStringLiteral("network-vpns"));
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 1));
        QTRY_COMPARE(network->property("lastActivated").toString(), QStringLiteral("/s/2"));
    }

    // Hotspot details (the maintainer, 2026-12-22): the name, the whole
    // password and a QR code to join, in a window of their own; it empties
    // when the hotspot goes off. The password is never printed: compared
    // with QVERIFY, which shows no values.
    void hotspotDetailsCard()
    {
        QObject *network = m_root->property("network").value<QObject *>();
        m_view->setProperty("network", QVariant::fromValue(network));
        network->setProperty("hotspot", true);
        auto reset = qScopeGuard([&] {
            network->setProperty("hotspot", false);
            m_view->setProperty("network", QVariant::fromValue<QObject *>(nullptr));
        });
        QQmlComponent component(qmlEngine(m_root.data()));
        component.setData(R"(import QtQuick
            import org.ticktock.timepiece
            Window {
                property alias timepiece: card.timepiece
                property alias card: card
                width: 360; height: 440; visible: true
                HotspotCard { id: card; anchors.fill: parent; timepiece: null }
            })", QUrl());
        std::unique_ptr<QObject> window(component.createWithInitialProperties({{QStringLiteral("timepiece"), QVariant::fromValue<QObject *>(m_view)}}));
        QVERIFY2(window, qPrintable(component.errorString()));
        QObject *card = window->property("card").value<QObject *>();
        QVERIFY(card->property("up").toBool());
        QCOMPARE(card->property("name").toString(), QStringLiteral("Desk-hotspot"));
        QVERIFY(card->property("password").toString() == network->property("hotspotPassword").toString());
        QVERIFY(card->property("qrText").toString()
                == QString(QStringLiteral("WIFI:T:WPA;S:Desk-hotspot;P:") + network->property("hotspotPassword").toString() + QStringLiteral(";;")));
        auto *w = qobject_cast<QQuickWindow *>(window.get());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        keepPicture(w, QStringLiteral("hotspot-details"));
        QSignalSpy closing(card, SIGNAL(closeRequested()));
        network->setProperty("hotspot", false);
        QCOMPARE(closing.count(), 1);
        QVERIFY(card->property("password").toString().isEmpty());
    }

    // Missing tools 5 (the maintainer approved, 2026-12-22): the keyboard
    // layout glyph shows its code while more than one layout is set; its pie
    // lists them, the one in use checked, and switches.
    void keyboardLayoutGlyph()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *layouts = m_root->property("layouts").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        auto reset = qScopeGuard([&] {
            if (pie->property("open").toBool()) {
                QMetaObject::invokeMethod(pie, "dismiss");
            }
            layouts->setProperty("current", 0);
            m_view->setProperty("keyboardLayouts", QVariant::fromValue<QObject *>(nullptr));
        });
        const auto glyph = [&]() -> QString {
            for (const QVariant &v : m_view->property("visibleStatus").toList()) {
                if (v.toMap().value(QStringLiteral("id")).toString() == QStringLiteral("layout")) {
                    return v.toMap().value(QStringLiteral("glyph")).toString();
                }
            }
            return QStringLiteral("(none)");
        };
        QCOMPARE(glyph(), QStringLiteral("(none)"));
        // One layout: nothing to switch, no glyph.
        layouts->setProperty("layouts", QVariantList{QVariantMap{{QStringLiteral("code"), QStringLiteral("us")}, {QStringLiteral("name"), QStringLiteral("English (US)")}}});
        m_view->setProperty("keyboardLayouts", QVariant::fromValue(layouts));
        QCOMPARE(glyph(), QStringLiteral("(none)"));
        layouts->setProperty("layouts", QVariantList{QVariantMap{{QStringLiteral("code"), QStringLiteral("us")}, {QStringLiteral("name"), QStringLiteral("English (US)")}},
                                                     QVariantMap{{QStringLiteral("code"), QStringLiteral("de")}, {QStringLiteral("name"), QStringLiteral("German")}}});
        QCOMPARE(glyph(), QStringLiteral("us"));
        layouts->setProperty("current", 1);
        QCOMPARE(glyph(), QStringLiteral("de"));
        QTest::qWait(400);
        keepPicture(w, QStringLiteral("layout-glyph"));
        QVariant opened;
        QMetaObject::invokeMethod(m_view, "openIndicator", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QStringLiteral("layout")),
                                  Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()));
        QTRY_VERIFY(pie->property("open").toBool());
        QStringList labels;
        QStringList checked;
        for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
            labels << v.toMap().value(QStringLiteral("label")).toString();
            if (v.toMap().value(QStringLiteral("checked")).toBool()) {
                checked << v.toMap().value(QStringLiteral("label")).toString();
            }
        }
        QCOMPARE(labels.join(u'|'), QStringLiteral("English (US)|German|Keyboard settings…"));
        QCOMPARE(checked, QStringList{QStringLiteral("German")});
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("Keyboard layout"));
        keepPicture(w, QStringLiteral("layout-pie"));
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 0));
        QTRY_COMPARE(layouts->property("current").toInt(), 0);
        QCOMPARE(glyph(), QStringLiteral("us"));
    }

    // Missing tools 9 and 10 (the maintainer approved, 2026-12-22): the
    // camera and screen glyphs, amber while an app records from a camera or
    // captures the screen, as the microphone's; their pies name the apps.
    void cameraAndScreenGlyphs()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *capture = m_root->property("capture").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        m_view->setProperty("capture", QVariant::fromValue(capture));
        auto reset = qScopeGuard([&] {
            if (pie->property("open").toBool()) {
                QMetaObject::invokeMethod(pie, "dismiss");
            }
            capture->setProperty("cameraApps", QStringList());
            capture->setProperty("screenApps", QStringList());
            m_view->setProperty("capture", QVariant::fromValue<QObject *>(nullptr));
        });
        const auto live = [&]() {
            QStringList out;
            for (const QVariant &v : m_view->property("visibleStatus").toList()) {
                const QVariantMap m = v.toMap();
                if (m.value(QStringLiteral("id")) == QStringLiteral("camera") || m.value(QStringLiteral("id")) == QStringLiteral("screen")) {
                    out << m.value(QStringLiteral("id")).toString() + (m.value(QStringLiteral("live")).toBool() ? QStringLiteral(" amber") : QString());
                }
            }
            return out.join(u'|');
        };
        QCOMPARE(live(), QString());
        capture->setProperty("cameraApps", QStringList{QStringLiteral("Video Call")});
        QCOMPARE(live(), QStringLiteral("camera amber"));
        capture->setProperty("screenApps", QStringList{QStringLiteral("Recorder"), QStringLiteral("Video Call")});
        QCOMPARE(live(), QStringLiteral("camera amber|screen amber"));
        QTest::qWait(400);
        keepPicture(w, QStringLiteral("capture-glyphs"));
        QVariant opened;
        QMetaObject::invokeMethod(m_view, "openIndicator", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QStringLiteral("screen")),
                                  Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()));
        QTRY_VERIFY(pie->property("open").toBool());
        QStringList labels;
        for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
            labels << v.toMap().value(QStringLiteral("label")).toString();
        }
        QCOMPARE(labels.join(u'|'), QStringLiteral("Recorder|Video Call"));
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("Screen sharing"));
        keepPicture(w, QStringLiteral("capture-screen-pie"));
        // Gone with the last app.
        QMetaObject::invokeMethod(pie, "dismiss");
        capture->setProperty("cameraApps", QStringList());
        capture->setProperty("screenApps", QStringList());
        QCOMPARE(live(), QString());
    }

    // Missing tools 13 (the maintainer approved, 2026-12-22): the on-screen
    // keyboard's glyph in tablet mode or while it is up; its pie shows or
    // hides it and sets when it comes by itself.
    void onScreenKeyboardGlyph()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *keyboard = m_root->property("onScreenKeyboard").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        m_view->setProperty("onScreenKeyboard", QVariant::fromValue(keyboard));
        auto reset = qScopeGuard([&] {
            if (pie->property("open").toBool()) {
                QMetaObject::invokeMethod(pie, "dismiss");
            }
            keyboard->setProperty("tabletMode", false);
            keyboard->setProperty("visible", false);
            keyboard->setProperty("mode", 1);
            m_view->setProperty("onScreenKeyboard", QVariant::fromValue<QObject *>(nullptr));
        });
        const auto shows = [&] {
            for (const QVariant &v : m_view->property("visibleStatus").toList()) {
                if (v.toMap().value(QStringLiteral("id")).toString() == QStringLiteral("keyboard")) {
                    return true;
                }
            }
            return false;
        };
        const auto labels = [&] {
            QStringList out;
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                out << v.toMap().value(QStringLiteral("label")).toString() + (v.toMap().value(QStringLiteral("checked")).toBool() ? QStringLiteral("*") : QString());
            }
            return out.join(u'|');
        };
        QVERIFY(!shows());
        keyboard->setProperty("tabletMode", true);
        QVERIFY(shows());
        QTest::qWait(400);
        QVariant opened;
        QMetaObject::invokeMethod(m_view, "openIndicator", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QStringLiteral("keyboard")),
                                  Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()));
        QTRY_VERIFY(pie->property("open").toBool());
        QCOMPARE(labels(), QStringLiteral("Show keyboard|Never by itself|With touch*|Always|On-screen keyboard settings…"));
        keepPicture(w, QStringLiteral("keyboard-pie"));
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 0));
        QTRY_VERIFY(keyboard->property("visible").toBool());
        // Up, out of tablet mode: still shown, and it hides.
        keyboard->setProperty("tabletMode", false);
        QVERIFY(shows());
        QMetaObject::invokeMethod(m_view, "openIndicator", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QStringLiteral("keyboard")),
                                  Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()));
        QTRY_VERIFY(pie->property("open").toBool());
        QVERIFY(labels().startsWith(QStringLiteral("Hide keyboard|")));
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 3)); // Always
        QTRY_COMPARE(keyboard->property("mode").toInt(), 2);
        keyboard->setProperty("visible", false);
        QVERIFY(!shows());
    }

    // Missing tools 14 (the maintainer approved, 2026-12-22): holding
    // Brightness in the status pie opens the Display list: Extend, Mirror,
    // one screen, rotation lock and Display settings….
    void displayListOnBrightness()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *display = m_root->property("display").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        m_view->setProperty("display", QVariant::fromValue(display));
        m_view->setProperty("listHoldMs", 150);
        auto reset = qScopeGuard([&] {
            if (pie->property("open").toBool()) {
                QMetaObject::invokeMethod(pie, "dismiss");
            }
            display->setProperty("mode", QStringLiteral("extend"));
            display->setProperty("rotationLocked", false);
            m_view->setProperty("display", QVariant::fromValue<QObject *>(nullptr));
        });
        const auto labels = [&] {
            QStringList out;
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                out << v.toMap().value(QStringLiteral("label")).toString() + (v.toMap().value(QStringLiteral("checked")).toBool() ? QStringLiteral("*") : QString());
            }
            return out.join(u'|');
        };
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        QTRY_VERIFY(pie->property("open").toBool());
        const QPoint p = slicePoint(pie, QStringLiteral("Brightness"));
        QTest::mouseMove(w, p);
        QTest::mousePress(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("list:display"));
        QTest::mouseRelease(w, Qt::LeftButton, {}, p);
        QCOMPARE(labels(), QStringLiteral("Extend*|Mirror|This screen only|Other screen only|Rotation lock|Display settings…"));
        keepPicture(w, QStringLiteral("display-list"));
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 1)); // Mirror
        QTRY_COMPARE(display->property("mode").toString(), QStringLiteral("mirror"));
        // One screen and no sensor: nothing to choose, so a hold on
        // Brightness opens nothing (its dial is a click away).
        if (pie->property("open").toBool()) {
            QMetaObject::invokeMethod(pie, "dismiss");
        }
        display->setProperty("screens", 1);
        display->setProperty("canRotate", false);
        QVERIFY(!m_view->property("displayList").toBool());
        display->setProperty("screens", 2);
        display->setProperty("canRotate", true);
    }

    // Missing tools 17 and 18 (the maintainer approved, 2026-12-22): the
    // printer glyph while one's own jobs wait or print, Cancel pulled; the
    // vault glyph while a vault is open, Lock pulled.
    void printerAndVaultGlyphs()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *jobs = m_root->property("printJobs").value<QObject *>();
        QObject *vaults = m_root->property("vaults").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        m_view->setProperty("printJobs", QVariant::fromValue(jobs));
        m_view->setProperty("vaults", QVariant::fromValue(vaults));
        auto reset = qScopeGuard([&] {
            if (pie->property("open").toBool()) {
                QMetaObject::invokeMethod(pie, "dismiss");
            }
            jobs->setProperty("jobs", QVariantList());
            vaults->setProperty("vaults", QVariantList());
            m_view->setProperty("printJobs", QVariant::fromValue<QObject *>(nullptr));
            m_view->setProperty("vaults", QVariant::fromValue<QObject *>(nullptr));
        });
        const auto glyphs = [&] {
            QStringList out;
            for (const QVariant &v : m_view->property("visibleStatus").toList()) {
                const QString id = v.toMap().value(QStringLiteral("id")).toString();
                if (id == QStringLiteral("printer") || id == QStringLiteral("vault")) {
                    out << id;
                }
            }
            return out.join(u'|');
        };
        const auto open = [&](const QString &id) {
            if (pie->property("open").toBool()) {
                QMetaObject::invokeMethod(pie, "dismiss");
            }
            QVariant opened;
            QMetaObject::invokeMethod(m_view, "openIndicator", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, id), Q_ARG(QVariant, false),
                                      Q_ARG(QVariant, QVariant()));
            QTRY_VERIFY(pie->property("open").toBool());
        };
        const auto slices = [&] {
            QStringList out;
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                out << v.toMap().value(QStringLiteral("label")).toString();
            }
            return out.join(u'|');
        };
        QCOMPARE(glyphs(), QString());
        const auto job = [](int id, const QString &title, const QString &state) {
            return QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("title"), title}, {QStringLiteral("printer"), QStringLiteral("Office")},
                               {QStringLiteral("state"), state}};
        };
        jobs->setProperty("jobs", QVariantList{job(7, QStringLiteral("Report.pdf"), QStringLiteral("Printing")), job(8, QStringLiteral("Ticket.pdf"), QStringLiteral("Waiting"))});
        const auto vault = [](const QString &name, bool isOpen) {
            return QVariantMap{{QStringLiteral("device"), QString(QStringLiteral("/vaults/") + name)}, {QStringLiteral("name"), name}, {QStringLiteral("open"), isOpen},
                               {QStringLiteral("busy"), false}, {QStringLiteral("error"), QString()}};
        };
        vaults->setProperty("vaults", QVariantList{vault(QStringLiteral("Work"), true), vault(QStringLiteral("Private"), false)});
        QCOMPARE(glyphs(), QStringLiteral("printer|vault"));
        QTest::qWait(400);
        open(QStringLiteral("printer"));
        QCOMPARE(slices(), QStringLiteral("Report.pdf|Ticket.pdf|Printers settings…"));
        keepPicture(w, QStringLiteral("printer-pie"));
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 0));
        QTRY_COMPARE(slices(), QStringLiteral("Cancel"));
        open(QStringLiteral("vault"));
        QCOMPARE(slices(), QStringLiteral("Work|Private"));
        keepPicture(w, QStringLiteral("vault-pie"));
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 1)); // a locked vault unlocks
        QTRY_COMPARE(vaults->property("calls").toStringList(), QStringList{QStringLiteral("open /vaults/Private")});
        open(QStringLiteral("vault"));
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 0));
        QTRY_COMPARE(slices(), QStringLiteral("Show files|Lock"));
        // Done printing, every vault locked: both glyphs go.
        jobs->setProperty("jobs", QVariantList());
        vaults->setProperty("vaults", QVariantList{vault(QStringLiteral("Work"), false)});
        QCOMPARE(glyphs(), QString());
    }

    void statusSourcesShow()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *network = m_root->property("network").value<QObject *>();
        QObject *bluetooth = m_root->property("bluetooth").value<QObject *>();
        QObject *power = m_root->property("power").value<QObject *>();
        QObject *microphone = m_root->property("microphone").value<QObject *>();
        m_view->setProperty("microphone", QVariant::fromValue(microphone));
        m_view->setProperty("network", QVariant::fromValue(network));
        m_view->setProperty("bluetooth", QVariant::fromValue(bluetooth));
        m_view->setProperty("power", QVariant::fromValue(power));
        // The fake power has a battery, which would always show now that
        // hardware glyphs show while their hardware exists (hardwareGlyphs):
        // Plasma's tray hides it here, so it keeps rule 4.12 (while low).
        m_view->setProperty("plasmaTray", QVariantMap{{QStringLiteral("hidden"), QStringList{QStringLiteral("org.kde.plasma.battery")}}});
        auto unhide = qScopeGuard([&] { m_view->setProperty("plasmaTray", QVariantMap{}); });
        QObject *pie = m_view->property("pie").value<QObject *>();
        const auto descriptions = [&] {
            QMap<QString, QString> out;
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                out[v.toMap().value(QStringLiteral("id")).toString()] = v.toMap().value(QStringLiteral("description")).toString();
            }
            return out;
        };
        const auto glyphs = [&] {
            QStringList out;
            for (const QVariant &v : m_view->property("visibleStatus").toList()) {
                out << v.toMap().value(QStringLiteral("id")).toString();
            }
            // Bluetooth shows while there is an adapter (indicatorPies).
            out.removeAll(QStringLiteral("bluetooth"));
            return out.join(u'|');
        };

        // Rule 4.13: every status with its live value.
        QTest::mouseClick(w, Qt::LeftButton, {}, bandPoint(m_view->property("statusBandRect").toRectF()).toPoint());
        QVERIFY(pie->property("open").toBool());
        auto d = descriptions();
        QCOMPARE(d.value(QStringLiteral("wifi")), QStringLiteral("Home"));
        QCOMPARE(d.value(QStringLiteral("bluetooth")), QStringLiteral("Headset"));
        QCOMPARE(d.value(QStringLiteral("trayapps")), QStringLiteral("1 app"));
        pie->metaObject()->invokeMethod(pie, "dismiss");

        network->setProperty("wifiEnabled", false);
        bluetooth->setProperty("connected", QStringList{QStringLiteral("Headset"), QStringLiteral("Mouse")});
        QTest::mouseClick(w, Qt::LeftButton, {}, bandPoint(m_view->property("statusBandRect").toRectF()).toPoint());
        d = descriptions();
        QCOMPARE(d.value(QStringLiteral("wifi")), QStringLiteral("Off"));
        QCOMPARE(d.value(QStringLiteral("bluetooth")), QStringLiteral("2 connected"));
        pie->metaObject()->invokeMethod(pie, "dismiss");

        // Rule 4.12: glyphs only while off or in use, plus what always shows.
        QCOMPARE(glyphs(), QStringLiteral("volume"));
        network->setProperty("offline", true);
        QCOMPARE(glyphs(), QStringLiteral("volume|network"));
        network->setProperty("offline", false);
        network->setProperty("vpn", true);
        QCOMPARE(glyphs(), QStringLiteral("volume|vpn"));
        network->setProperty("vpn", false);
        power->setProperty("low", true);
        QCOMPARE(glyphs(), QStringLiteral("volume|battery"));
        power->setProperty("low", false);
        // The microphone while an app captures audio, right after Volume
        // (maintainer decision 32); not while PipeWire is gone.
        microphone->setProperty("inUse", true);
        microphone->setProperty("apps", QStringList{QStringLiteral("Recorder")});
        QCOMPARE(glyphs(), QStringLiteral("volume|microphone"));
        // Amber while recording (rule 4.12, artbook 5.13); Volume is not.
        const auto live = [&](const QString &id) {
            for (const QVariant &v : m_view->property("visibleStatus").toList()) {
                if (v.toMap().value(QStringLiteral("id")).toString() == id) {
                    return v.toMap().value(QStringLiteral("live")).toBool();
                }
            }
            return false;
        };
        QVERIFY(live(QStringLiteral("microphone")));
        QVERIFY(!live(QStringLiteral("volume")));
        network->setProperty("offline", true);
        QCOMPARE(glyphs(), QStringLiteral("volume|microphone|network"));
        network->setProperty("offline", false);
        microphone->setProperty("available", false);
        QCOMPARE(glyphs(), QStringLiteral("volume"));
        microphone->setProperty("available", true);
        microphone->setProperty("inUse", false);
        QCOMPARE(glyphs(), QStringLiteral("volume"));
        power->setProperty("low", true);
        // Always show lists every status glyph (rule 4.15).
        QStringList always;
        for (const QVariant &v : m_view->property("alwaysCandidates").toList()) {
            always << v.toMap().value(QStringLiteral("id")).toString();
        }
        QVERIFY(!always.contains(QStringLiteral("bluetooth")));
        // The on-screen keyboard is offered too: a Steam Deck's trackpads are
        // mice, so KWin is not in tablet mode there (missing tools 13).
        QCOMPARE(always.mid(0, 6).join(u'|'), QStringLiteral("volume|microphone|network|vpn|keyboard|battery"));
    }

    // The maintainer, 2026-12-13: "System tray apps like bluetooth, wifi,
    // etc, should show in the band when hardware is present, by default,
    // unless otherwise configured." Volume with an audio output, the network
    // with any network device (wired or Wi-Fi), Bluetooth with an adapter,
    // the battery with a battery; live as the hardware comes and goes. A
    // Plasma tray hiding the plasmoid falls back to rule 4.12; a setting of
    // its own in Configure… wins; Configure… says what applies.
    void hardwareGlyphs()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *network = m_root->property("network").value<QObject *>();
        QObject *bluetooth = m_root->property("bluetooth").value<QObject *>();
        QObject *power = m_root->property("power").value<QObject *>();
        QQmlComponent ac(&m_engine);
        ac.setData("import QtQml\nQtObject { property bool available: true; property var outputs: [] }", QUrl());
        std::unique_ptr<QObject> audio(ac.create());
        QVERIFY(audio);
        const QVariant alwaysBefore = m_view->property("alwaysShown");
        auto restore = qScopeGuard([&] {
            m_view->setProperty("alwaysShown", alwaysBefore);
            m_view->setProperty("plasmaTray", QVariantMap{});
            m_view->setProperty("trayVisibility", QVariantMap{});
            m_view->setProperty("audio", QVariant::fromValue<QObject *>(nullptr));
            network->setProperty("hasWifi", false);
            network->setProperty("hasWired", false);
            network->setProperty("wired", false);
            network->setProperty("wifiName", QStringLiteral("Home"));
            bluetooth->setProperty("available", true);
            power->setProperty("percentage", 81);
            power->setProperty("low", false);
        });
        m_view->setProperty("alwaysShown", QStringList{}); // no Always show: the defaults alone
        m_view->setProperty("audio", QVariant::fromValue(audio.get()));
        m_view->setProperty("network", QVariant::fromValue(network));
        m_view->setProperty("bluetooth", QVariant::fromValue(bluetooth));
        m_view->setProperty("power", QVariant::fromValue(power));
        const auto glyphs = [&] {
            QStringList out;
            for (const QVariant &v : m_view->property("visibleStatus").toList()) {
                out << v.toMap().value(QStringLiteral("id")).toString();
            }
            return out.join(u'|');
        };
        // No hardware: none of them.
        bluetooth->setProperty("available", false);
        power->setProperty("percentage", -1);
        QCOMPARE(glyphs(), QString());
        // Each as its hardware appears.
        audio->setProperty("outputs", QVariantList{QVariantMap{{QStringLiteral("name"), QStringLiteral("speakers")},
                                                               {QStringLiteral("label"), QStringLiteral("Speakers")}, {QStringLiteral("current"), true}}});
        QCOMPARE(glyphs(), QStringLiteral("volume"));
        network->setProperty("hasWired", true);
        QCOMPARE(glyphs(), QStringLiteral("volume|network"));
        bluetooth->setProperty("available", true);
        power->setProperty("percentage", 81);
        QCOMPARE(glyphs(), QStringLiteral("volume|network|bluetooth|battery"));
        // The network glyph says wired or wireless.
        network->setProperty("wired", true);
        network->setProperty("wifiName", QString());
        QVariant icon;
        const QVariant networkEntry = QVariantMap{{QStringLiteral("kind"), QStringLiteral("status")}, {QStringLiteral("id"), QStringLiteral("network")}};
        QMetaObject::invokeMethod(m_view, "bandIcon", Q_RETURN_ARG(QVariant, icon), Q_ARG(QVariant, networkEntry));
        QCOMPARE(icon.toString(), QStringLiteral("tt-wired"));
        network->setProperty("wifiName", QStringLiteral("Home"));
        QMetaObject::invokeMethod(m_view, "bandIcon", Q_RETURN_ARG(QVariant, icon), Q_ARG(QVariant, networkEntry));
        QCOMPARE(icon.toString(), QStringLiteral("tt-wifi"));
        // The pictures follow the readings (the maintainer, 2026-12-18), as
        // the icon theme's names for the same readings do.
        const auto band = [&](const char *id) {
            QVariant out;
            QMetaObject::invokeMethod(m_view, "bandIcon", Q_RETURN_ARG(QVariant, out),
                                      Q_ARG(QVariant, (QVariantMap{{QStringLiteral("kind"), QStringLiteral("status")}, {QStringLiteral("id"), QLatin1String(id)}})));
            return out.toString();
        };
        for (const auto &[strength, glyph] : {std::pair{-1, "tt-wifi"}, {0, "tt-wifi-0"}, {20, "tt-wifi-1"}, {40, "tt-wifi-2"}, {60, "tt-wifi-2"}, {80, "tt-wifi"}, {100, "tt-wifi"}}) {
            network->setProperty("wifiStrength", strength);
            QCOMPARE(band("network"), QLatin1String(glyph));
        }
        for (const auto &[charge, glyph] : {std::pair{3, "tt-battery-empty"}, {20, "tt-battery-25"}, {30, "tt-battery-25"}, {50, "tt-battery-50"}, {60, "tt-battery-50"},
                                            {80, "tt-battery"}, {90, "tt-battery-full"}, {100, "tt-battery-full"}}) {
            power->setProperty("percentage", charge);
            QCOMPARE(band("battery"), QLatin1String(glyph));
        }
        power->setProperty("low", true); // Plasma's own warning level wins
        QCOMPARE(band("battery"), QStringLiteral("tt-batlow"));
        power->setProperty("low", false);
        power->setProperty("percentage", 81);
        // Wi-Fi alone is network hardware too; with none, it goes.
        network->setProperty("hasWired", false);
        network->setProperty("hasWifi", true);
        QCOMPARE(glyphs(), QStringLiteral("volume|network|bluetooth|battery"));
        network->setProperty("hasWifi", false);
        QCOMPARE(glyphs(), QStringLiteral("volume|bluetooth|battery"));
        network->setProperty("hasWired", true);
        // Plasma's tray hiding a plasmoid: rule 4.12 for it (the battery while low).
        m_view->setProperty("plasmaTray", QVariantMap{{QStringLiteral("hidden"), QStringList{QStringLiteral("org.kde.plasma.battery")}}});
        QCOMPARE(glyphs(), QStringLiteral("volume|network|bluetooth"));
        power->setProperty("low", true);
        QCOMPARE(glyphs(), QStringLiteral("volume|network|bluetooth|battery"));
        power->setProperty("low", false);
        // A setting of its own wins: Never hides Bluetooth with its adapter,
        // Always shows the network without a device.
        network->setProperty("hasWired", false);
        m_view->setProperty("trayVisibility", QVariantMap{{QStringLiteral("status:bluetooth"), QStringLiteral("never")},
                                                          {QStringLiteral("status:network"), QStringLiteral("always")}});
        QCOMPARE(glyphs(), QStringLiteral("volume|network"));
        m_view->setProperty("trayVisibility", QVariantMap{});
        m_view->setProperty("plasmaTray", QVariantMap{});

        // The Tray apps page lists them (trayAppList), not the microphone
        // (no hardware rule); the default each has is statusDefault's.
        QStringList listed;
        for (const QVariant &v : m_view->property("trayAppList").value<QJSValue>().toVariant().toList()) {
            const QVariantMap a = v.toMap();
            if (a.value(QStringLiteral("status")).toBool()) {
                listed << a.value(QStringLiteral("key")).toString();
            }
        }
        QCOMPARE(listed.join(u'|'), QStringLiteral("status:volume|status:network|status:bluetooth|status:battery"));
        const auto source = [&](const QString &id) {
            QVariant r;
            QMetaObject::invokeMethod(m_view, "statusDefault", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, id));
            return r.value<QJSValue>().toVariant().toMap().value(QStringLiteral("source")).toString();
        };
        QCOMPARE(source(QStringLiteral("volume")), QStringLiteral("hardware"));
        QCOMPARE(source(QStringLiteral("network")), QStringLiteral("no-hardware"));
        QCOMPARE(source(QStringLiteral("bluetooth")), QStringLiteral("hardware"));
        m_view->setProperty("plasmaTray", QVariantMap{{QStringLiteral("hidden"), QStringList{QStringLiteral("org.kde.plasma.battery")}}});
        QCOMPARE(source(QStringLiteral("battery")), QStringLiteral("plasma-hidden"));
        // A choice there is kept under "status:<id>" and wins.
        m_view->setProperty("trayVisibility", QVariantMap{{QStringLiteral("status:volume"), QStringLiteral("never")}});
        QVERIFY(!glyphs().contains(QStringLiteral("volume")));
    }

    // Maintainer decision 2026-12-04: Bluetooth shows while there is an
    // adapter, and each indicator opens its own pie.
    void indicatorPies()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *network = m_root->property("network").value<QObject *>();
        QObject *bluetooth = m_root->property("bluetooth").value<QObject *>();
        QObject *power = m_root->property("power").value<QObject *>();
        QObject *microphone = m_root->property("microphone").value<QObject *>();
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQml
            import org.ticktock.controls
            QtObject {
                property list<QtObject> all: [
                    MemoryBinding { bindingId: "output-volume"; current: 0.5; step: 0.05 },
                    MemoryBinding { bindingId: "screen-brightness"; current: 0.5; step: 0.05 },
                    MemoryBinding { bindingId: "output-mute"; current: 0; step: 1 },
                    MemoryBinding { bindingId: "input-mute"; current: 0; step: 1 },
                    MemoryBinding { bindingId: "wifi"; current: 1; step: 1 },
                    MemoryBinding { bindingId: "bluetooth"; current: 1; step: 1 }
                ]
                property QtObject audio: QtObject {
                    property bool available: true
                    property var outputs: [{ name: "a", label: "Speakers", current: true },
                                           { name: "b", label: "Headphones", current: false }]
                    property string chosen
                    function setOutput(name) { chosen = name }
                }
            }
        )", QUrl(QStringLiteral("file:///indicators.qml")));
        std::unique_ptr<QObject> holder(c.create());
        QVERIFY2(holder, qPrintable(c.errorString()));
        QQmlListReference list(holder.get(), "all");
        QList<QObject *> bs;
        for (qsizetype i = 0; i < list.count(); ++i) {
            bs << list.at(i);
        }
        m_view->setProperty("bindings", QVariant::fromValue(bs));
        m_view->setProperty("audio", holder->property("audio"));
        m_view->setProperty("network", QVariant::fromValue(network));
        m_view->setProperty("power", QVariant::fromValue(power));
        m_view->setProperty("microphone", QVariant::fromValue(microphone));
        const auto shows = [&](const QString &id) {
            for (const QVariant &v : m_view->property("visibleStatus").toList()) {
                if (v.toMap().value(QStringLiteral("id")).toString() == id) {
                    return true;
                }
            }
            return false;
        };
        // No adapter, no glyph; it comes and goes with the adapter.
        QVERIFY(!shows(QStringLiteral("bluetooth")));
        bluetooth->setProperty("available", false);
        m_view->setProperty("bluetooth", QVariant::fromValue(bluetooth));
        QVERIFY(!shows(QStringLiteral("bluetooth")));
        bluetooth->setProperty("available", true);
        QVERIFY(shows(QStringLiteral("bluetooth")));

        network->setProperty("offline", true);
        network->setProperty("vpn", true);
        network->setProperty("vpnName", QStringLiteral("Work"));
        power->setProperty("low", true);
        microphone->setProperty("inUse", true);
        QObject *pie = m_view->property("pie").value<QObject *>();
        const auto open = [&](const QString &id) -> QString {
            QMetaObject::invokeMethod(pie, "dismiss");
            QVariant r;
            QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, id));
            QTest::qWait(50);
            const QPoint p = r.toRectF().center().toPoint();
            QTest::mouseMove(w, p);
            QTest::mouseClick(w, Qt::LeftButton, {}, p);
            if (m_view->property("openPie").toString() != QStringLiteral("ind:") + id) {
                return QStringLiteral("opened ") + m_view->property("openPie").toString();
            }
            return labels(pie).join(u'|');
        };
        QCOMPARE(open(QStringLiteral("volume")), QStringLiteral("Volume|Mute|Speakers|Headphones|Sound settings…"));
        // Open, it follows the outputs: unplugged and plugged in again, and
        // which one is in use.
        QObject *audio = holder->property("audio").value<QObject *>();
        const auto output = [](const char *name, const char *label, bool current) {
            return QVariantMap{{QStringLiteral("name"), QLatin1String(name)}, {QStringLiteral("label"), QLatin1String(label)}, {QStringLiteral("current"), current}};
        };
        const auto inUse = [&] {
            QStringList out;
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                if (v.toMap().value(QStringLiteral("description")).toString() == QStringLiteral("Current")) {
                    out << v.toMap().value(QStringLiteral("label")).toString();
                }
            }
            return out.join(u'|');
        };
        audio->setProperty("outputs", QVariantList{output("a", "Speakers", true)});
        QTRY_COMPARE(labels(pie).join(u'|'), QStringLiteral("Volume|Mute|Speakers|Sound settings…"));
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("ind:volume"));
        audio->setProperty("outputs", QVariantList{output("a", "Speakers", true), output("b", "Headphones", false)});
        QTRY_COMPARE(labels(pie).join(u'|'), QStringLiteral("Volume|Mute|Speakers|Headphones|Sound settings…"));
        QCOMPARE(inUse(), QStringLiteral("Speakers"));
        const int opened = m_view->property("fansOpened").toInt();
        audio->setProperty("outputs", QVariantList{output("a", "Speakers", false), output("b", "Headphones", true)});
        QTRY_COMPARE(inUse(), QStringLiteral("Headphones"));
        QCOMPARE(m_view->property("fansOpened").toInt(), opened); // in place
        QPoint p = slicePoint(pie, QStringLiteral("Headphones"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(holder->property("audio").value<QObject *>()->property("chosen").toString(), QStringLiteral("b"));
        QCOMPARE(open(QStringLiteral("microphone")), QStringLiteral("Mute microphone|Sound settings…"));
        QCOMPARE(open(QStringLiteral("network")), QStringLiteral("Wi-Fi|Searching…|Airplane mode|Hotspot|Network settings…"));
        QVERIFY(QMetaObject::invokeMethod(network, "answerScan"));
        QMetaObject::invokeMethod(network, "networksChanged");
        QTRY_COMPARE(labels(pie).join(u'|'), QStringLiteral("Wi-Fi|Home|Cafe|Airplane mode|Hotspot|Network settings…"));
        QCOMPARE(open(QStringLiteral("bluetooth")), QStringLiteral("Bluetooth|Headset|Mouse|Bluetooth settings…"));
        QCOMPARE(open(QStringLiteral("vpn")), QStringLiteral("Disconnect|Network settings…"));
        QSignalSpy pages(m_view, SIGNAL(settingsRequested(QString)));
        QVERIFY(open(QStringLiteral("battery")).endsWith(QStringLiteral("Brightness|Keep awake|Power settings…")));
        p = slicePoint(pie, QStringLiteral("Power settings…"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(pages.size(), 1);
        // A right-click on an indicator still opens the status pie (rule 4.13).
        QMetaObject::invokeMethod(pie, "dismiss");
        QVariant r;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("volume")));
        QTest::mouseClick(w, Qt::RightButton, {}, r.toRectF().center().toPoint());
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("status"));
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // Maintainer decision 31: Wi-Fi and Bluetooth are flip slices, and holding
    // one opens its list of networks or devices; Tray apps lists every tray
    // app, hidden ones included.
    void statusFlipsAndLists()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQml
            import org.ticktock.controls
            QtObject {
                property list<QtObject> all: [
                    MemoryBinding { bindingId: "wifi"; current: 1; step: 1 },
                    MemoryBinding { bindingId: "bluetooth"; current: 0; step: 1 },
                    MemoryBinding { bindingId: "night-light-on"; current: 1; step: 1 },
                    // tick-tock-controls' NightLight: brightness and warmth.
                    MemoryBinding { bindingId: "night-light"; kind: "pair"; current: 0.8; current2: 0.3; step: 0.05 }
                ]
            }
        )", QUrl(QStringLiteral("file:///flips.qml")));
        std::unique_ptr<QObject> holder(c.create());
        QVERIFY2(holder, qPrintable(c.errorString()));
        QQmlListReference list(holder.get(), "all");
        QList<QObject *> bs{list.at(0), list.at(1), list.at(2), list.at(3)};
        m_view->setProperty("bindings", QVariant::fromValue(bs));
        QObject *network = m_root->property("network").value<QObject *>();
        QObject *bluetooth = m_root->property("bluetooth").value<QObject *>();
        m_view->setProperty("network", QVariant::fromValue(network));
        m_view->setProperty("bluetooth", QVariant::fromValue(bluetooth));
        m_view->setProperty("listHoldMs", 150);
        QTest::qWait(700); // the band grows by the Bluetooth glyph
        QObject *pie = m_view->property("pie").value<QObject *>();
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        const auto slice = [&](const QString &id) {
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                if (v.toMap().value(QStringLiteral("id")).toString() == id) {
                    return v.toMap();
                }
            }
            return QVariantMap();
        };

        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        QVERIFY(slice(QStringLiteral("wifi")).value(QStringLiteral("flip")).toBool());
        QVERIFY(slice(QStringLiteral("wifi")).value(QStringLiteral("checked")).toBool());
        QVERIFY(!slice(QStringLiteral("bluetooth")).value(QStringLiteral("checked")).toBool());
        // A click flips Wi-Fi off; the pie stays open.
        QPoint p = slicePoint(pie, QStringLiteral("Wi-Fi"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(bs.at(0)->property("value").toDouble(), 0.0);
        QVERIFY(pie->property("open").toBool());

        // Holding Bluetooth opens the paired devices in the pie's place,
        // and does not flip it.
        p = slicePoint(pie, QStringLiteral("Bluetooth"));
        QTest::mouseMove(w, p);
        QTest::mousePress(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("list:bluetooth"));
        QTest::mouseRelease(w, Qt::LeftButton, {}, p);
        QCOMPARE(bs.at(1)->property("value").toDouble(), 0.0);
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Headset|Mouse"));
        p = slicePoint(pie, QStringLiteral("Mouse"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(bluetooth->property("lastToggled").toString(), QStringLiteral("/org/bluez/hci0/dev_2"));

        // Holding Night light opens its hub pad in the pie's place (rule
        // 4.13, artbook 5.12), and does not flip it.
        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        p = slicePoint(pie, QStringLiteral("Night light"));
        QTest::mouseMove(w, p);
        QTest::mousePress(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("pad:nightlight"));
        QTest::mouseRelease(w, Qt::LeftButton, {}, p);
        QObject *controls = m_view->property("controls").value<QObject *>();
        QTRY_COMPARE(controls->property("activeType").toString(), QStringLiteral("hub-pad"));
        QVERIFY(controls->property("hubPad").value<QObject *>());
        QCOMPARE(bs.at(2)->property("value").toDouble(), 1.0);
        // LW-15: Back from the pad returns to the status fan, Night light aimed.
        controls->metaObject()->invokeMethod(controls, "back");
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("status"));
        {
            QVariant aimed;
            QMetaObject::invokeMethod(m_view, "aimedSliceId", Q_RETURN_ARG(QVariant, aimed));
            QCOMPARE(aimed.toString(), QStringLiteral("nightlight"));
        }
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
        // A click still flips it.
        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        p = slicePoint(pie, QStringLiteral("Night light"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(bs.at(2)->property("value").toDouble(), 0.0);
        pie->metaObject()->invokeMethod(pie, "dismiss");

        // Holding Wi-Fi opens the networks, the connected one first. The
        // press starts the scan; until it is in, the list shows only that it
        // is searching (decision 46), then fills in.
        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        p = slicePoint(pie, QStringLiteral("Wi-Fi"));
        QTest::mouseMove(w, p);
        const int scans = network->property("scans").toInt(); // the click that flipped Wi-Fi started one too
        QTest::mousePress(w, Qt::LeftButton, {}, p);
        QCOMPARE(network->property("scans").toInt(), scans + 1);
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("list:wifi"));
        QTest::mouseRelease(w, Qt::LeftButton, {}, p);
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Searching…"));
        QVERIFY(!slice(QStringLiteral("searching")).value(QStringLiteral("enabled"), true).toBool());
        QVERIFY(slice(QStringLiteral("searching")).value(QStringLiteral("busy")).toBool()); // the engine's spinner
        QMetaObject::invokeMethod(network, "answerScan");
        QTRY_COMPARE(labels(pie).join(u'|'), QStringLiteral("Home|Cafe"));
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("list:wifi"));
        // Held again: a new scan, and the older list is not shown meanwhile.
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        // Qt Quick drops a move to where its pointer last was: aim 2 px off.
        p = slicePoint(pie, QStringLiteral("Wi-Fi")) + QPoint(2, 2);
        QTest::mouseMove(w, p);
        QTest::mousePress(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("list:wifi"));
        QTest::mouseRelease(w, Qt::LeftButton, {}, p);
        QCOMPARE(network->property("scans").toInt(), scans + 2);
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Searching…"));
        QMetaObject::invokeMethod(network, "answerScan");
        QTRY_COMPARE(labels(pie).join(u'|'), QStringLiteral("Home|Cafe"));
        // LW-15: Back from the list returns to the status fan, Wi-Fi aimed.
        pie->metaObject()->invokeMethod(pie, "back");
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("status"));
        {
            QVariant aimed;
            QMetaObject::invokeMethod(m_view, "aimedSliceId", Q_RETURN_ARG(QVariant, aimed));
            QCOMPARE(aimed.toString(), QStringLiteral("wifi"));
        }
        // A scan in before the hold fires: the list opens full at once.
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        p = slicePoint(pie, QStringLiteral("Wi-Fi")) - QPoint(2, 2);
        QTest::mouseMove(w, p);
        QTest::mousePress(w, Qt::LeftButton, {}, p);
        QMetaObject::invokeMethod(network, "answerScan");
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("list:wifi"));
        QTest::mouseRelease(w, Qt::LeftButton, {}, p);
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Home|Cafe"));
        p = slicePoint(pie, QStringLiteral("Cafe"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(network->property("lastConnect").toString(), QStringLiteral("Cafe"));

        // Tray apps: every tray app, the hidden ones too; choosing one
        // activates it.
        QObject *tray = m_root->property("tray").value<QObject *>();
        tray->setProperty("items", QVariantList{QVariantMap{{QStringLiteral("id"), QStringLiteral("quiet/StatusNotifierItem")},
                                                            {QStringLiteral("title"), QStringLiteral("Quiet")},
                                                            {QStringLiteral("status"), QStringLiteral("Passive")}}});
        QTest::qWait(700); // the band grows by the tray icon
        QTest::mouseClick(w, Qt::LeftButton, {}, bandPoint(m_view->property("statusBandRect").toRectF()).toPoint());
        QCOMPARE(slice(QStringLiteral("trayapps")).value(QStringLiteral("description")).toString(), QStringLiteral("1 app"));
        p = slicePoint(pie, QStringLiteral("Tray apps"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Quiet"));
        p = slicePoint(pie, QStringLiteral("Quiet"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(tray->property("lastActivated").toString(), QStringLiteral("quiet/StatusNotifierItem"));
        m_view->setProperty("bindings", QVariant());
    }

    // Maintainer decision 2026-12-04: Size scales the clock, bands and core
    // on top of zoom; Order moves a shown icon earlier or later.
    void sizeAndIconOrder()
    {
        const double clock = m_view->property("clockRect").toRectF().width();
        m_view->setProperty("size", QStringLiteral("large"));
        QTRY_COMPARE(m_view->property("clockRect").toRectF().width(), clock * 1.25);
        m_view->setProperty("size", QStringLiteral("nonsense"));
        QTRY_COMPARE(m_view->property("clockRect").toRectF().width(), clock);
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume"), QStringLiteral("battery")});
        const auto keys = [this] {
            QStringList out;
            for (const QVariant &v : m_view->property("icons").toList()) {
                out << v.toMap().value(QStringLiteral("key")).toString();
            }
            return out;
        };
        const QStringList before = keys();
        QVERIFY(before.size() > 1);
        const auto move = [this](const QString &key, int by) {
            QMetaObject::invokeMethod(m_view, "moveIcon", Q_ARG(QVariant, key), Q_ARG(QVariant, by));
        };
        move(before.first(), -1); // already first: nothing
        QCOMPARE(keys(), before);
        move(before.first(), 1);
        QCOMPARE(keys().at(0), before.at(1));
        QCOMPARE(keys().at(1), before.at(0));
        move(before.first(), -1);
        QCOMPARE(keys(), before);
        m_view->setProperty("iconOrder", QStringList{});
        m_view->setProperty("size", QStringLiteral("theme"));
    }

    // An unknown live value draws as "…" but is not read aloud: the slice's
    // accessible description is empty (tick-tock-pie-engine#43), at the
    // open and while the pie is open (setDescription).
    void unknownValuesAreNotSpoken()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        if (!pie->property("hubAccessibleDescription").isValid()) {
            QSKIP("tick-tock-pie-engine before #43: no accessibleDescription");
        }
        const auto slice = [&](const QString &id) {
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                if (v.toMap().value(QStringLiteral("id")).toString() == id) {
                    return v.toMap();
                }
            }
            return QVariantMap();
        };
        QObject *network = m_root->property("network").value<QObject *>();
        m_view->setProperty("network", QVariant::fromValue<QObject *>(nullptr)); // no NetworkManager: Wi-Fi is unknown
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        QTest::mouseMove(w, band);
        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(slice(QStringLiteral("wifi")).value(QStringLiteral("description")).toString(), QStringLiteral("…"));
        QCOMPARE(slice(QStringLiteral("wifi")).value(QStringLiteral("accessibleDescription")).toString(), QString());
        // Known while open: drawn and spoken alike.
        m_view->setProperty("network", QVariant::fromValue(network));
        QTRY_COMPARE(slice(QStringLiteral("wifi")).value(QStringLiteral("description")).toString(), QStringLiteral("Home"));
        QCOMPARE(slice(QStringLiteral("wifi")).value(QStringLiteral("accessibleDescription")).toString(), QStringLiteral("Home"));
        // Unknown again while open: "…" on screen, nothing spoken.
        m_view->setProperty("network", QVariant::fromValue<QObject *>(nullptr));
        QTRY_COMPARE(slice(QStringLiteral("wifi")).value(QStringLiteral("description")).toString(), QStringLiteral("…"));
        QCOMPARE(slice(QStringLiteral("wifi")).value(QStringLiteral("accessibleDescription")).toString(), QString());
        QMetaObject::invokeMethod(pie, "dismiss");
        m_view->setProperty("network", QVariant::fromValue(network));
    }

    // [Layouts] (tick-tock-themes' docs/pie-layouts.md): the status and Tray
    // fans take the stored order and gaps, or the default.
    void storedPieLayouts()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        const auto trayLabels = [&] {
            QTest::mouseClick(w, Qt::RightButton, {}, clock);
            const QString out = labels(pie).join(u'|');
            QMetaObject::invokeMethod(pie, "dismiss");
            return out;
        };
        const QString standard = trayLabels();
        const auto lay = [this](const QStringList &entries) {
            m_view->setProperty("layouts", QVariantMap{{QStringLiteral("timepiece"), entries}});
        };
        lay({QStringLiteral("item:configure"), QStringLiteral("empty"), QStringLiteral("item:face"), QStringLiteral("item:nope")});
        QCOMPARE(trayLabels(), QStringLiteral("Configure…| |Clock face"));
        lay({QStringLiteral("item:face")}); // lacks the fixed Configure…
        QCOMPARE(trayLabels(), standard);
        lay({QStringLiteral("empty")});
        QCOMPARE(trayLabels(), standard);
        m_view->setProperty("layouts", QVariantMap{{QStringLiteral("timepiece-status"), QStringList{QStringLiteral("item:battery"), QStringLiteral("item:wifi")}}});
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Battery|Wi-Fi"));
        QMetaObject::invokeMethod(pie, "dismiss");
        m_view->setProperty("layouts", QVariantMap{});
    }

    // The Timepiece pie's Notifications ring (maintainer decision 2026-12-04):
    // without bindings the switch and the dial are dimmed; Notification
    // settings… asks the host to open the page.
    void trayNotificationsRing()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QSignalSpy settings(m_view, SIGNAL(notificationSettingsRequested()));
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mouseClick(w, Qt::RightButton, {}, clock);
        QPoint p = slicePoint(pie, QStringLiteral("Notifications"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Do not disturb|Hide delay|Notification settings…"));
        p = slicePoint(pie, QStringLiteral("Notification settings…"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(settings.count(), 1);
    }

    // ct-states: hovering the clock names the home pie and its key; motion
    // studies: re-bead 760 ms, a dragged bead settles in 320 ms.
    void clockTipAndBeadTimings()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQuickItem *tip = findItem(w->contentItem(), QStringLiteral("clockTip"));
        QVERIFY(tip && !tip->isVisible());
        QTest::mouseMove(w, QPoint(10, 10));
        QTest::mouseMove(w, m_view->property("clockRect").toRectF().center().toPoint());
        QTRY_VERIFY(tip->isVisible());
        QTest::mouseMove(w, QPoint(10, 10));
        QTRY_VERIFY(!tip->isVisible());
        m_view->setProperty("motionScale", 1.0);
        QCOMPARE(m_view->property("foldMs").toInt(), 320);
        m_view->setProperty("wasOpenBead", true);
        QCOMPARE(m_view->property("foldMs").toInt(), 760);
        m_view->setProperty("wasOpenBead", false);
        m_view->setProperty("beadSettling", true);
        QCOMPARE(m_view->property("moveMs").toInt(), 320);
        m_view->setProperty("beadSettling", false);
        m_view->setProperty("motionScale", 0.0);
    }

    // Motion study "dodge": between a horizontal and a vertical placement the
    // clock slides there first, then only the pills turn about it.
    void turnsACorner()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        m_view->setProperty("motionScale", 0.25);
        QTest::qWait(50);
        const auto angle = [this] { return m_view->property("turnAngle").toDouble(); };
        m_controller->setProperty("defaultPlacement", QStringLiteral("left-bottom"));
        QVERIFY(m_view->property("turning").toBool());
        QCOMPARE(qAbs(angle()), 90.0); // still lying along the bottom edge
        QCOMPARE(m_view->property("moveMs").toInt(), 0);
        QTRY_VERIFY(!m_view->property("turning").toBool());
        QCOMPARE(angle(), 0.0);
        // Along one edge: a slide, no turn.
        m_controller->setProperty("defaultPlacement", QStringLiteral("left-top"));
        QVERIFY(!m_view->property("turning").toBool());
        QTest::qWait(50);
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
        QVERIFY(m_view->property("turning").toBool());
        QTRY_VERIFY(!m_view->property("turning").toBool());
        // The wide digital face's capsule turns with the pills, whole on
        // screen all the way, its text gone while it stands askew.
        m_view->setProperty("face", QStringLiteral("wide-digital"));
        QTest::qWait(100);
        QQuickItem *clock = findItem(m_view, QStringLiteral("clock"));
        QQuickItem *text = findItem(m_view, QStringLiteral("wideFace"));
        QVERIFY(clock && text);
        m_view->setProperty("motionScale", 1.0);
        for (const QString place : {QStringLiteral("right-bottom"), QStringLiteral("bottom-center"), QStringLiteral("left-top"), QStringLiteral("top-right")}) {
            m_controller->setProperty("defaultPlacement", place);
            QVERIFY2(m_view->property("turning").toBool(), qPrintable(place));
            int frames = 0, askew = 0;
            QTest::qWait(1); // the new layout is placed before the next frame, not at the signal
            while (m_view->property("turning").toBool()) {
                const qreal t = std::min(clock->width(), clock->height()) / 2;
                for (const QPointF end : {QPointF(t, t), QPointF(clock->width() - t, clock->height() - t)}) {
                    const QPointF p = clock->mapToItem(m_view, end);
                    QVERIFY2(p.x() >= t && p.y() >= t && p.x() <= m_view->width() - t && p.y() <= m_view->height() - t,
                             qPrintable(QStringLiteral("%1 at %2 degrees: %3,%4").arg(place).arg(angle()).arg(p.x()).arg(p.y())));
                }
                if (const double a = qAbs(angle()); a > 35 && a < 55) {
                    ++askew;
                    QVERIFY2(text->opacity() < 0.35, qPrintable(QString::number(text->opacity())));
                }
                ++frames;
                QTest::qWait(8);
            }
            QVERIFY(frames > 20 && askew > 0);
            QCOMPARE(text->opacity(), 1.0);
            QCOMPARE(m_view->property("turnKeep").toPointF(), QPointF());
        }
        m_view->setProperty("motionScale", 0.0);
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
    }

    // tick-tock-pie-engine#57, docs/looks.md "Closing": the pie is closed at
    // once, the look folds it afterwards. The Timepiece keeps its PieView
    // shown meanwhile, so the fold and the selection's flash can play.
    void closeMotionStaysOnScreen()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QQuickItem *view = nullptr;
        const auto find = [&](auto &&self, QQuickItem *item) -> void {
            if (item->metaObject()->indexOfProperty("closing") >= 0 && item->metaObject()->indexOfProperty("look") >= 0) view = item;
            for (QQuickItem *child : item->childItems()) self(self, child);
        };
        find(find, w->contentItem());
        if (!view) QSKIP("tick-tock-pie-engine before #57: no PieView.closing");
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        QSignalSpy finished(view, SIGNAL(closeFinished(int)));
        view->setProperty("motionScale", 1.0); // the tests run without motion otherwise
        QTest::mouseMove(w, band);
        QTest::mouseClick(w, Qt::LeftButton, {}, band);
        QTest::qWait(400);
        const QString shots = qEnvironmentVariable("WALK_OUT");
        if (!shots.isEmpty()) w->grabWindow().save(shots + QStringLiteral("/close-0.png"));
        QMetaObject::invokeMethod(pie, "dismiss");
        QVERIFY(!pie->property("open").toBool());
        QVERIFY(view->property("closing").toBool());
        QVERIFY(view->isVisible() && view->opacity() > 0);
        QTest::qWait(110); // half way through the 220 ms fold
        if (!shots.isEmpty()) w->grabWindow().save(shots + QStringLiteral("/close-1.png"));
        QTRY_COMPARE(finished.count(), 1);
        QVERIFY(!view->property("closing").toBool());
        if (!shots.isEmpty()) w->grabWindow().save(shots + QStringLiteral("/close-2.png"));
        view->setProperty("motionScale", 0.0);
    }

    void statusPieControls()
    {
        // The live descriptions once made a binding loop (Qt 6.8 warns).
        QTest::failOnWarning(QRegularExpression(QStringLiteral("Binding loop")));
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQmlListReference list(m_root.data(), "testBindings");
        QList<QObject *> bs;
        for (qsizetype i = 0; i < list.count(); ++i) {
            bs << list.at(i);
        }
        m_view->setProperty("bindings", QVariant::fromValue(bs));
        m_view->setProperty("power", m_root->property("power"));
        QCOMPARE(QQmlListReference(m_view->property("controls").value<QObject *>(), "bindings").count(), 8);
        QCOMPARE(bs.size(), 8);
        QObject *volume = bs.at(0), *dnd = bs.at(2), *nightlight = bs.at(3);
        QObject *pie = m_view->property("pie").value<QObject *>();
        QObject *controls = m_view->property("controls").value<QObject *>();
        QVERIFY(controls);

        const QPointF b = bandPoint(m_view->property("statusBandRect").toRectF());
        QTest::mouseClick(w, Qt::LeftButton, {}, b.toPoint());
        QVERIFY(pie->property("open").toBool());
        QVariantMap bySlice;
        for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
            bySlice[v.toMap().value(QStringLiteral("id")).toString()] = v;
        }
        QCOMPARE(bySlice.size(), 8);
        QCOMPARE(bySlice[QStringLiteral("volume")].toMap().value(QStringLiteral("description")).toString(), QStringLiteral("50%"));
        QCOMPARE(bySlice[QStringLiteral("brightness")].toMap().value(QStringLiteral("description")).toString(), QStringLiteral("60%"));
        QCOMPARE(bySlice[QStringLiteral("battery")].toMap().value(QStringLiteral("description")).toString(), QStringLiteral("81%"));
        // Open point 24: a value that changes while the pie is open shows in
        // its slice's description at once (the engine's setDescription).
        const auto descriptionOf = [&](const QString &id) {
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                if (v.toMap().value(QStringLiteral("id")).toString() == id) {
                    return v.toMap().value(QStringLiteral("description")).toString();
                }
            }
            return QString();
        };
        volume->setProperty("current", 0.56);
        QTRY_COMPARE(descriptionOf(QStringLiteral("volume")), QStringLiteral("56%"));
        m_root->property("power").value<QObject *>()->setProperty("percentage", 64);
        QTRY_COMPARE(descriptionOf(QStringLiteral("battery")), QStringLiteral("64%"));
        m_root->property("power").value<QObject *>()->setProperty("percentage", 81);
        volume->setProperty("current", 0.5);
        QTRY_COMPARE(descriptionOf(QStringLiteral("volume")), QStringLiteral("50%"));
        QVERIFY(bySlice[QStringLiteral("dnd")].toMap().value(QStringLiteral("flip")).toBool());
        QVERIFY(!bySlice[QStringLiteral("dnd")].toMap().value(QStringLiteral("checked")).toBool());
        QVERIFY(bySlice[QStringLiteral("nightlight")].toMap().value(QStringLiteral("checked")).toBool());
        // Every status slice draws the icon set's glyph (artbook edition 5.17,
        // p. 19, "Status and tray"): Night light's is its own.
        for (auto it = bySlice.cbegin(); it != bySlice.cend(); ++it) {
            const QString icon = it.value().toMap().value(QStringLiteral("icon")).toString();
            QVERIFY2(icon.isEmpty() || icon.startsWith(QLatin1String("tt-")), qPrintable(it.key() + QLatin1String(": ") + icon));
        }
        QCOMPARE(bySlice[QStringLiteral("nightlight")].toMap().value(QStringLiteral("icon")).toString(), QStringLiteral("tt-nightlight"));

        // A click on a flip slice flips its binding and the pie stays open (rule 2.26).
        QPoint p = slicePoint(pie, QStringLiteral("Do not disturb"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(dnd->property("value").toDouble(), 1.0);
        QVERIFY(pie->property("open").toBool());
        p = slicePoint(pie, QStringLiteral("Night light"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(nightlight->property("value").toDouble(), 0.0);
        // Changed elsewhere, the open slice follows (rule 2.12).
        dnd->setProperty("current", 0.0);
        QTRY_VERIFY(!pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList().at(4).toMap().value(QStringLiteral("checked")).toBool());

        // Volume opens the dial in the pie's place; the wheel turns it a tick a notch.
        p = slicePoint(pie, QStringLiteral("Volume"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(controls->property("activeType").toString(), QStringLiteral("dial"));
        QCOMPARE(pie->property("levels").toList().last().toMap().value(QStringLiteral("form")).toInt(), 5); // Control
        const QPointF at(640, 400);
        for (int i = 0; i < 3; ++i) {
            QWheelEvent wheel(at, w->mapToGlobal(at), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(w, &wheel);
        }
        QTRY_VERIFY(qAbs(volume->property("value").toDouble() - 0.56) < 1e-6);
        if (const QByteArray out = qgetenv("TICKTOCK_TIMEPIECE_SNAPSHOT"); !out.isEmpty()) {
            QTest::qWait(50);
            QVERIFY(w->grabWindow().save(QString::fromLocal8Bit(out) + QStringLiteral("-dial.png")));
        }
        // Back (Esc, or a right-click) restores the status pie.
        QTest::mouseClick(w, Qt::RightButton, {}, QPoint(640, 300));
        QTRY_COMPARE(controls->property("activeType").toString(), QString());
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(labels(pie).size(), 8);

        // Battery opens the power profiles, the current one marked (rule 4.13).
        p = slicePoint(pie, QStringLiteral("Battery"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(labels(pie), (QStringList{QStringLiteral("Power save"), QStringLiteral("Balanced"), QStringLiteral("Performance")}));
        {
            // LW-38: a glyph of its own each, and the current one checked, a
            // radio choice (tick-tock-pie-engine#93).
            QStringList icons;
            QStringList current;
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                const QVariantMap sl = v.toMap();
                icons << sl.value(QStringLiteral("icon")).toString();
                if (sl.value(QStringLiteral("checked")).toBool()) {
                    current << sl.value(QStringLiteral("label")).toString();
                }
            }
            // (2026-12-18, the icon audit: Performance wore Shut down's glyph.)
            QCOMPARE(icons, (QStringList{QStringLiteral("tt-saver"), QStringLiteral("tt-balanced"), QStringLiteral("tt-performance")}));
            QCOMPARE(current, QStringList{QStringLiteral("Balanced")});
        }
        p = slicePoint(pie, QStringLiteral("Performance"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(m_root->property("power").value<QObject *>()->property("activeProfile").toString(), QStringLiteral("performance"));
        QVERIFY(!pie->property("open").toBool());

        // Rule 4.12: muted, Volume's glyph shows even when not always shown.
        // (The fake power has a battery, which would show: Plasma's tray
        // hides it here, as in statusSourcesShow.)
        m_view->setProperty("plasmaTray", QVariantMap{{QStringLiteral("hidden"), QStringList{QStringLiteral("org.kde.plasma.battery")}}});
        auto unhide = qScopeGuard([&] { m_view->setProperty("plasmaTray", QVariantMap{}); });
        m_view->setProperty("alwaysShown", QStringList());
        QVERIFY(m_view->property("statusBandRect").toRectF().isEmpty());
        volume->setProperty("on", true);
        QTRY_VERIFY(!m_view->property("statusBandRect").toRectF().isEmpty());
    }
    // from the icon, with a hub naming the app and its status.
    void trayAppIconAndPie()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QObject *tray = m_root->property("tray").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        QVariant r;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("app/StatusNotifierItem")));
        const QRectF icon = r.toRectF();
        QVERIFY(!icon.isEmpty());
        QVERIFY(m_controller->property("footprint").toRectF().contains(icon));
        QTest::mouseClick(w, Qt::LeftButton, {}, icon.center().toPoint());
        QCOMPARE(tray->property("lastActivated").toString(), QStringLiteral("app/StatusNotifierItem"));
        QVERIFY(!pie->property("open").toBool());

        QTest::mouseClick(w, Qt::RightButton, {}, icon.center().toPoint());
        QTRY_VERIFY(pie->property("open").toBool()); // the menu is read without blocking
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("app:app/StatusNotifierItem"));
        const QVariantMap level = pie->property("levels").toList().first().toMap();
        QVERIFY(!level.value(QStringLiteral("hubless")).toBool());
        QVERIFY(qAbs(level.value(QStringLiteral("x")).toDouble() - icon.center().x()) < 1);
        QCOMPARE(pie->property("hubLabel").toString(), QStringLiteral("App"));
        QCOMPARE(labels(pie), (QStringList{QStringLiteral("Open"), QStringLiteral("Mute")}));
        const QPoint open = slicePoint(pie, QStringLiteral("Open"));
        QTest::mouseMove(w, open);
        QTest::mouseClick(w, Qt::LeftButton, {}, open);
        QCOMPARE(tray->property("lastEvent").toString(), QStringLiteral("app/StatusNotifierItem:1"));
        QVERIFY(!pie->property("open").toBool());
    }

    // A long tray menu has its common entries on the pie and in More (rule
    // 2.21): a switch flipped in one shows its new state in the other.
    void aSwitchInMoreToo()
    {
        QObject *pie = m_view->property("pie").value<QObject *>();
        const QString item = QStringLiteral(R"({"id": "%1", "label": "%1", "control": {"type": "flip"}, "checked": false,
            "action": {"type": "tray.menu", "args": {"item": "app/StatusNotifierItem", "action": "%1", "ref": "%2"}}})");
        const QString mute = item.arg(QStringLiteral("mute"), QStringLiteral("2")), pause = item.arg(QStringLiteral("pause"), QStringLiteral("3"));
        const QString menu = QStringLiteral(R"({"format": "org.ticktock.menu", "version": 2, "menu": {"id": "app", "label": "App", "items": [%1, %2,
            {"id": "more:all", "label": "More", "items": [%2, %1]}]}})").arg(mute, pause);
        QVariant opened;
        QVERIFY(QMetaObject::invokeMethod(m_view, "openFan", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QStringLiteral("app:app/StatusNotifierItem")),
                                          Q_ARG(QVariant, false), Q_ARG(QVariant, m_view->property("statusBandRect")), Q_ARG(QVariant, false), Q_ARG(QVariant, menu)));
        QVERIFY(opened.toBool());
        const auto on = [pie] {
            QStringList out;
            for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
                if (v.toMap().value(QStringLiteral("checked")).toBool()) {
                    out << v.toMap().value(QStringLiteral("id")).toString();
                }
            }
            return out;
        };
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 0)); // Mute, on the pie
        QCOMPARE(on(), QStringList{QStringLiteral("mute")});
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 2));
        QTRY_COMPARE(pie->property("levels").toList().size(), 2);
        QCOMPARE(on(), QStringList{QStringLiteral("mute")}); // and in More
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 0)); // Pause, in More
        QCOMPARE(on(), (QStringList{QStringLiteral("pause"), QStringLiteral("mute")}));
        QMetaObject::invokeMethod(pie, "back");
        QTRY_COMPARE(pie->property("levels").toList().size(), 1);
        QCOMPARE(on(), (QStringList{QStringLiteral("mute"), QStringLiteral("pause")})); // and on the pie
        QMetaObject::invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
    }

    // Rule 2.23: what a tray app changes in its menu shows in its open pie, in
    // place; its menu is followed for as long as that pie is open.
    void aTrayAppsMenuIsFollowed()
    {
        QObject *pie = m_view->property("pie").value<QObject *>();
        QObject *tray = m_view->property("tray").value<QObject *>();
        const QString app = QStringLiteral("app/StatusNotifierItem");
        const auto open = [&](const QString &kind) {
            QVariant opened;
            QMetaObject::invokeMethod(m_view, "openFan", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, kind), Q_ARG(QVariant, false),
                                      Q_ARG(QVariant, m_view->property("statusBandRect")), Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant()));
            return opened.toBool();
        };
        const auto slice = [pie](int i) {
            return pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList().at(i).toMap();
        };
        const auto change = [&](const QString &id, const QString &label) {
            const QString item = QStringLiteral(R"({"id": "m1", "label": "%1", "action": {"type": "tray.menu", "args": {"item": "app", "id": "1"}}})").arg(label);
            const QVariantList slices{QVariantMap{{QStringLiteral("path"), QStringList{QStringLiteral("m1")}}, {QStringLiteral("item"), item}}};
            const QString json = QStringLiteral(R"({"menu": {"items": [%1]}})").arg(item);
            QMetaObject::invokeMethod(tray, "menuChanged", Q_ARG(QString, id), Q_ARG(QString, json), Q_ARG(QVariant, slices));
        };
        QVERIFY(open(QStringLiteral("app:") + app));
        QTRY_VERIFY(pie->property("open").toBool());
        QCOMPARE(tray->property("followed").toString(), app);
        const double at = slice(0).value(QStringLiteral("center")).toDouble();
        change(app, QStringLiteral("Open 3 files"));
        QCOMPARE(slice(0).value(QStringLiteral("label")).toString(), QStringLiteral("Open 3 files"));
        QCOMPARE(slice(0).value(QStringLiteral("center")).toDouble(), at);
        QVERIFY(m_view->property("appMenu").toString().contains(QStringLiteral("Open 3 files")));
        change(QStringLiteral("another"), QStringLiteral("Not this one"));
        QCOMPARE(slice(0).value(QStringLiteral("label")).toString(), QStringLiteral("Open 3 files"));
        // The person's own flip is told too.
        QMetaObject::invokeMethod(pie, "chooseItem", Q_ARG(int, 1));
        QCOMPARE(tray->property("switched").toString(), QStringLiteral("2:true"));
        // Another pie summoned over it, with no close between them.
        QVERIFY(open(QStringLiteral("status")));
        QCOMPARE(tray->property("followed").toString(), QString());
        QMetaObject::invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
        // And closed.
        QVERIFY(open(QStringLiteral("app:") + app));
        QTRY_COMPARE(tray->property("followed").toString(), app);
        QMetaObject::invokeMethod(pie, "dismiss");
        QCOMPARE(tray->property("followed").toString(), QString());
        QTRY_VERIFY(!pie->property("open").toBool());
    }

    // Open point 23: a tray app's menu is read without blocking, and its pie
    // opens when the menu arrives: held while the icon is still pressed, open
    // as after a click once released; not at all when the app has no menu or
    // another pie opened meanwhile.
    // LW-13: in Tray apps, a right press on an app's slice opens the app's
    // own menu; and a release after its pie closed never reaches what is
    // below: the whole screen stays The Timepiece's until it is let go.
    void rightPressOnATrayAppSlice()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        const QRectF full(0, 0, w->width(), w->height());
        QTest::mouseClick(w, Qt::LeftButton, {}, bandPoint(m_view->property("statusBandRect").toRectF()).toPoint());
        QVERIFY(pie->property("open").toBool());
        QPoint p = slicePoint(pie, QStringLiteral("Tray apps"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(labels(pie), QStringList{QStringLiteral("App")});
        p = slicePoint(pie, QStringLiteral("App"));
        QTest::mouseMove(w, p);
        QTest::mousePress(w, Qt::RightButton, {}, p);
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("app:app/StatusNotifierItem"));
        QTest::mouseRelease(w, Qt::RightButton, {}, p);
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(labels(pie), (QStringList{QStringLiteral("Open"), QStringLiteral("Mute")}));
        // A pie that closes while a button is down keeps the screen until
        // the release.
        // The pie is backed out of (cancelled) while the button is down.
        QTest::mousePress(w, Qt::RightButton, {}, QPoint(5, 5));
        pie->metaObject()->invokeMethod(pie, "back");
        QTRY_VERIFY(!pie->property("open").toBool());
        QCOMPARE(m_view->property("inputRegion").toRectF(), full);
        QTest::mouseRelease(w, Qt::RightButton, {}, QPoint(5, 5));
        QVERIFY(m_view->property("inputRegion").toRectF() != full);
    }

    void trayMenuArrivesLater()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *tray = m_root->property("tray").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        tray->setProperty("holdAnswer", true);
        QVariant r;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("app/StatusNotifierItem")));
        const QPoint icon = r.toRectF().center().toPoint();
        const auto answer = [&] {
            QMetaObject::invokeMethod(tray, "answer");
        };
        // Released before the menu arrives: it opens and stays open.
        QTest::mouseClick(w, Qt::RightButton, {}, icon);
        QCOMPARE(tray->property("asked").toString(), QStringLiteral("app/StatusNotifierItem"));
        QVERIFY(!pie->property("open").toBool());
        answer();
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("app:app/StatusNotifierItem"));
        QCOMPARE(labels(pie), (QStringList{QStringLiteral("Open"), QStringLiteral("Mute")}));
        QVERIFY(!pie->property("held").toBool());
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
        // Still pressed when it arrives: held, so the release chooses.
        QTest::mousePress(w, Qt::RightButton, {}, icon);
        answer();
        QVERIFY(pie->property("open").toBool());
        QVERIFY(pie->property("held").toBool());
        const QPoint open = slicePoint(pie, QStringLiteral("Open"));
        QTest::mouseMove(w, open);
        QTest::mouseRelease(w, Qt::RightButton, {}, open);
        QCOMPARE(tray->property("lastEvent").toString(), QStringLiteral("app/StatusNotifierItem:1"));
        QTRY_VERIFY(!pie->property("open").toBool());
        // No menu: nothing opens.
        tray->setProperty("noMenuFor", QStringLiteral("app/StatusNotifierItem"));
        QTest::mouseClick(w, Qt::RightButton, {}, icon);
        answer();
        QVERIFY(!pie->property("open").toBool());
        tray->setProperty("noMenuFor", QString());
        // Another pie opened meanwhile: the late menu does not replace it.
        QTest::mouseClick(w, Qt::RightButton, {}, icon);
        QTest::mouseClick(w, Qt::LeftButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        QVERIFY(pie->property("open").toBool());
        answer();
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("home"));
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
        tray->setProperty("holdAnswer", false);
    }

    // A Passive tray app does not show by default; Always show brings it in.
    // Maintainer decision 39 (the exception to rule 4.20): behind a
    // full-screen app, a tray app set to show in full screen that needs
    // attention peeks: only its icon, at its usual spot; it fades when the
    // attention ends. Apps not set to show in full screen do not peek.
    void trayPeek()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *tray = m_root->property("tray").value<QObject *>();
        const auto item = [](const QString &id, const QString &appId, const QString &status) {
            return QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("appId"), appId}, {QStringLiteral("title"), appId},
                               {QStringLiteral("status"), status}};
        };
        tray->setProperty("items", QVariantList{item(QStringLiteral(":1.9/SNI"), QStringLiteral("chat"), QStringLiteral("NeedsAttention")),
                                                item(QStringLiteral(":1.8/SNI"), QStringLiteral("mail"), QStringLiteral("NeedsAttention"))});
        m_view->setProperty("trayFullScreen", QVariantMap{{QStringLiteral("chat"), true}});
        QVariant shownAt;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, shownAt), Q_ARG(QVariant, QStringLiteral(":1.9/SNI")));
        QVERIFY(!shownAt.toRectF().isEmpty());
        QVERIFY(m_view->property("peekItems").toList().isEmpty()); // not behind: no peek

        // The peek's surface content, as the host shows it.
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQuick
            import org.ticktock.timepiece
            Window {
                id: win
                width: 1280; height: 800; visible: true; color: "transparent"
                required property var timepiece
                property alias peek: p
                TrayPeek { id: p; anchors.fill: parent; timepiece: win.timepiece }
            }
        )", QUrl(QStringLiteral("file:///traypeek_test.qml")));
        std::unique_ptr<QObject> win(c.createWithInitialProperties({{QStringLiteral("timepiece"), QVariant::fromValue<QObject *>(m_view)}}));
        QVERIFY2(win, qPrintable(c.errorString()));
        QObject *peek = win->property("peek").value<QObject *>();
        QVERIFY(!peek->property("active").toBool());

        // A full-screen app: The Timepiece goes behind it; chat peeks, mail does not.
        QVariantMap full = window(QStringLiteral("game"), {0, 0, 1280, 800});
        full[QStringLiteral("fullscreen")] = true;
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{full}));
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("behind"));
        QTRY_COMPARE(peek->property("ids").toStringList(), QStringList{QStringLiteral(":1.9/SNI")});
        QVERIFY(peek->property("active").toBool());
        QCOMPARE(peek->property("spots").toList().first().toRectF(), shownAt.toRectF()); // its usual spot
        // On a glass disc of radius 24 px centred there, with the amber dot
        // of radius 6 px (plate p. 103), both at The Timepiece's scale (TP-24);
        // the disc takes the input.
        const double scale = m_view->property("drawScale").toDouble();
        const QRectF disc = peek->property("rects").toList().first().toRectF();
        QCOMPARE(disc.size(), QSizeF(48 * scale, 48 * scale));
        QCOMPARE(disc.center(), shownAt.toRectF().center());
        auto *pw = qobject_cast<QQuickWindow *>(win.get());
        QQuickItem *dot = findItem(findItem(pw->contentItem(), QStringLiteral("peek-:1.9/SNI")), QStringLiteral("dot"));
        QVERIFY(dot);
        QCOMPARE(dot->width(), 12.0 * scale);
        QCOMPARE(dot->property("color").value<QColor>(), QColor(QStringLiteral("#FFB23F"))); // Ember's accent
        QCOMPARE(peek->property("fadeMs").toInt(), 0); // 280 ms times the motion scale (0 here)
        if (const QByteArray out = qgetenv("TICKTOCK_TIMEPIECE_SNAPSHOT"); !out.isEmpty()) {
            QTest::qWait(50);
            QVERIFY(pw->grabWindow().copy(shownAt.toRect().adjusted(-60, -60, 60, 60)).save(QString::fromLocal8Bit(out) + QStringLiteral("-peek.png")));
        }

        // A click on it activates the app.
        QTest::mouseClick(qobject_cast<QQuickWindow *>(win.get()), Qt::LeftButton, {}, shownAt.toRectF().center().toPoint());
        QCOMPARE(tray->property("lastActivated").toString(), QStringLiteral(":1.9/SNI"));

        // The attention ends: it fades and goes (no animation here).
        tray->setProperty("items", QVariantList{item(QStringLiteral(":1.9/SNI"), QStringLiteral("chat"), QStringLiteral("Active")),
                                                item(QStringLiteral(":1.8/SNI"), QStringLiteral("mail"), QStringLiteral("NeedsAttention"))});
        QTRY_VERIFY(!peek->property("active").toBool());
        QVERIFY(peek->property("ids").toStringList().isEmpty());
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{}));
    }

    // The maintainer, 2026-12-13: scrolling over the volume glyph changes
    // the volume, as Plasma's volume applet does: a step per wheel notch,
    // a touchpad's small deltas adding up, clamped at the ends; a middle
    // click mutes.
    void volumeScroll()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        // The host's bindings, as statusPieControls gives them.
        QQmlListReference list(m_root.data(), "testBindings");
        QList<QObject *> bs;
        for (qsizetype i = 0; i < list.count(); ++i) {
            bs << list.at(i);
        }
        const QVariant before = m_view->property("bindings");
        m_view->setProperty("bindings", QVariant::fromValue(bs));
        QObject *volume = bs.at(0);
        QCOMPARE(volume->property("bindingId").toString(), QStringLiteral("output-volume"));
        auto restore = qScopeGuard([&] {
            m_view->setProperty("bindings", before);
            volume->setProperty("current", 0.5);
            volume->setProperty("maximum", 1.0);
            volume->setProperty("on", false);
            m_view->setProperty("volumeStep", 5);
            m_view->setProperty("volumeRaiseMaximum", false);
        });
        volume->setProperty("current", 0.5);
        QVariant r;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("volume")));
        QVERIFY(!r.toRectF().isEmpty());
        const QPointF at = m_view->mapToScene(r.toRectF().center());
        const auto wheel = [&](int dy, bool touchpad = false) {
            QWheelEvent e(at, w->mapToGlobal(at), touchpad ? QPoint(0, dy / 4) : QPoint(), QPoint(0, dy), Qt::NoButton, Qt::NoModifier,
                          touchpad ? Qt::ScrollUpdate : Qt::NoScrollPhase, false,
                          touchpad ? Qt::MouseEventSynthesizedBySystem : Qt::MouseEventNotSynthesized);
            QGuiApplication::sendEvent(w, &e);
        };
        const auto value = [&] { return volume->property("current").toDouble(); };
        // A notch up: one step, Plasma's VolumeStep (5 % by default): exactly
        // where the binding takes requests off its grid (requestExact,
        // controls#81), else in whole steps of its 2 % grid (6 %).
        const bool exact = volume->metaObject()->indexOfMethod("requestExact(double)") >= 0;
        wheel(120);
        QCOMPARE(value(), exact ? 0.55 : 0.56);
        // Two notches down.
        wheel(-240);
        QCOMPARE(value(), exact ? 0.45 : 0.44);
        // The value shows over the glyph.
        QQuickItem *peek = m_view->findChild<QQuickItem *>(QStringLiteral("volumePeek"));
        QVERIFY(peek);
        QTRY_VERIFY(peek->isVisible());
        QCOMPARE(m_view->findChild<QQuickItem *>(QStringLiteral("volumePeekText"))->property("text").toString(),
                 exact ? QStringLiteral("45%") : QStringLiteral("44%"));
        // A touchpad's small deltas add up to a notch before a step.
        for (int i = 0; i < 3; ++i) {
            wheel(30, true);
        }
        QCOMPARE(value(), exact ? 0.45 : 0.44);
        wheel(30, true);
        QCOMPARE(value(), 0.5);
        // Plasma's step, read by the host.
        m_view->setProperty("volumeStep", 10);
        wheel(120);
        QCOMPARE(value(), 0.6);
        m_view->setProperty("volumeStep", 5);
        // Clamped at the top (100 %) and at zero.
        volume->setProperty("current", 0.98);
        wheel(120);
        QCOMPARE(value(), 1.0);
        wheel(120);
        QCOMPARE(value(), 1.0);
        volume->setProperty("current", 0.02);
        wheel(-120);
        QCOMPARE(value(), 0.0);
        wheel(-120);
        QCOMPARE(value(), 0.0);
        // Plasma's "raise maximum volume": up to 150 %, where the binding reaches.
        volume->setProperty("maximum", 1.5);
        m_view->setProperty("volumeRaiseMaximum", true);
        volume->setProperty("current", 1.0);
        wheel(120);
        QCOMPARE(value(), exact ? 1.05 : 1.06);
        volume->setProperty("current", 1.48);
        wheel(120);
        QCOMPARE(value(), 1.5);
        // A middle click mutes, and again unmutes.
        QTest::mouseClick(w, Qt::MiddleButton, {}, at.toPoint());
        QTRY_VERIFY(volume->property("on").toBool());
        QTest::mouseClick(w, Qt::MiddleButton, {}, at.toPoint());
        QTRY_VERIFY(!volume->property("on").toBool());
        QVERIFY(!m_view->property("pie").value<QObject *>()->property("open").toBool()); // and opens no pie
    }

    // controls#81: a binding that takes requests off its grid
    // (requestExact) steps in Plasma's exact 5 %; the microphone glyph turns
    // the input volume (InputVolume) and mutes with a middle click; with
    // bindings that lack these, the older ways hold.
    void levelScrollExact()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        // tick-tock-controls' interface (docs/bindings.md there), as
        // controls#81 has it; without `exact`, as before it (no
        // requestExact). Plain objects, no inline component: Qt 6.8 (Debian
        // 13) looks an inline type up in the document's file, and setData
        // has none.
        const auto level = [this](const QString &id, double value, bool exact) {
            QQmlComponent c(&m_engine);
            c.setData(QStringLiteral(R"(
                import QtQml
                QtObject {
                    property string bindingId: "%1"
                    property real value: %2
                    property real minimum: 0
                    property real maximum: 1
                    property real step: 0.02
                    property bool available: true
                    property bool hasToggle: true
                    property bool toggled: false
                    function request(v) { value = Math.round(Math.min(maximum, Math.max(minimum, v)) / step) * step }
                    function requestSwitch(on) { toggled = on }
                    %3
                }
            )").arg(id).arg(value).arg(exact ? QStringLiteral("function requestExact(v) { value = Math.min(maximum, Math.max(minimum, v)) }") : QString()).toUtf8(), QUrl());
            std::unique_ptr<QObject> o(c.create());
            if (!o) {
                qWarning() << c.errorString();
            }
            return o;
        };
        const std::unique_ptr<QObject> output = level(QStringLiteral("output-volume"), 0.5, true);
        const std::unique_ptr<QObject> input = level(QStringLiteral("input-volume"), 0.4, true);
        const std::unique_ptr<QObject> older = level(QStringLiteral("output-volume"), 0.5, false);
        QVERIFY(output && input && older);
        const QVariant bindingsBefore = m_view->property("bindings");
        const QVariant alwaysBefore = m_view->property("alwaysShown");
        auto restore = qScopeGuard([&] {
            m_view->setProperty("bindings", bindingsBefore);
            m_view->setProperty("alwaysShown", alwaysBefore);
        });
        m_view->setProperty("bindings", QVariant::fromValue(QList<QObject *>{output.get(), input.get()}));
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume"), QStringLiteral("microphone")});
        const auto at = [&](const QString &glyph) {
            QVariant r;
            QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, glyph));
            return m_view->mapToScene(r.toRectF().center());
        };
        const auto wheel = [&](const QPointF &p, int dy) {
            QWheelEvent e(p, w->mapToGlobal(p), QPoint(), QPoint(0, dy), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QGuiApplication::sendEvent(w, &e);
        };
        QVERIFY(!m_view->mapFromScene(at(QStringLiteral("microphone"))).isNull());
        // Exactly Plasma's 5 %.
        wheel(at(QStringLiteral("volume")), 120);
        QCOMPARE(output->property("value").toDouble(), 0.55);
        wheel(at(QStringLiteral("volume")), 120);
        QCOMPARE(output->property("value").toDouble(), 0.6);
        // The microphone glyph turns the input volume, its value on the plate.
        wheel(at(QStringLiteral("microphone")), 120);
        QCOMPARE(input->property("value").toDouble(), 0.45);
        QCOMPARE(output->property("value").toDouble(), 0.6);
        QTRY_COMPARE(m_view->findChild<QQuickItem *>(QStringLiteral("volumePeekText"))->property("text").toString(), QStringLiteral("45%"));
        // A middle click mutes the microphone, not the output.
        QTest::mouseClick(w, Qt::MiddleButton, {}, at(QStringLiteral("microphone")).toPoint());
        QTRY_VERIFY(input->property("toggled").toBool());
        QVERIFY(!output->property("toggled").toBool());
        // Without requestExact (an older tick-tock-controls): whole grid steps.
        m_view->setProperty("bindings", QVariant::fromValue(QList<QObject *>{older.get()}));
        wheel(at(QStringLiteral("volume")), 120);
        QCOMPARE(older->property("value").toDouble(), 0.56);
        // And no input volume: the microphone glyph does not scroll.
        wheel(at(QStringLiteral("microphone")), 120);
        QCOMPARE(input->property("value").toDouble(), 0.45);
    }

    // A flicked bead coasts for flickMs, its drag shift and its pose alike,
    // also when that is as long as a dodge's slide (600 ms): published as
    // MoveMs, it must be the one that is drawn.
    void flickKeepsItsOwnTime()
    {
        auto restore = qScopeGuard([&, scale = m_view->property("motionScale")] {
            m_view->setProperty("flickMs", 0);
            m_view->setProperty("motionScale", scale);
        });
        m_view->setProperty("motionScale", 1.0);
        const auto ms = [&] {
            QVariant r;
            QMetaObject::invokeMethod(m_view, "presenceMs", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("bead")), Q_ARG(QVariant, QStringLiteral("bead")));
            return r.toInt();
        };
        const int slide = m_view->property("slideMs").toInt();
        QCOMPARE(slide, 600);
        QTRY_VERIFY(m_view->property("moveMs").toInt() > 0); // the glyphs have settled in
        for (const int flick : {450, slide, 900}) {
            m_view->setProperty("flickMs", flick);
            QCOMPARE(ms(), flick);
            QCOMPARE(m_view->property("moveMs").toInt(), flick); // the drag shift's
        }
    }

    void trayVisibility()
    {
        // A passive system item (an app would show by default anyway):
        // Always show brings it into a band.
        QObject *tray = m_root->property("tray").value<QObject *>();
        tray->setProperty("items", QVariantList{QVariantMap{{QStringLiteral("id"), QStringLiteral("quiet")},
                                                            {QStringLiteral("title"), QStringLiteral("Quiet")},
                                                            {QStringLiteral("category"), QStringLiteral("SystemServices")},
                                                            {QStringLiteral("status"), QStringLiteral("Passive")}}});
        QVariant r;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("quiet")));
        QVERIFY(r.toRectF().isEmpty());
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume"), QStringLiteral("quiet")});
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("quiet")));
        QVERIFY(!r.toRectF().isEmpty());
    }

    // The maintainer, 2026-12-12 and 2026-12-13: a tray item with no
    // Tick-Tock setting shows as Plasma's system tray has it (by its Id);
    // otherwise an app shows and a system item keeps today's rules; a
    // Tick-Tock setting wins.
    void trayDefaultsFromPlasma()
    {
        QObject *tray = m_root->property("tray").value<QObject *>();
        auto restore = qScopeGuard([&] {
            m_view->setProperty("plasmaTray", QVariantMap{});
            m_view->setProperty("trayVisibility", QVariantMap{});
            tray->setProperty("items", QVariantList{});
        });
        // Apps (no Category, or ApplicationStatus) and one system item.
        const QStringList ids{QStringLiteral("KeePassXC"), QStringLiteral("spotify-client"), QStringLiteral("some-daemon"), QStringLiteral("idle-app")};
        const auto items = [&](const QString &spotifyStatus, const QString &daemonStatus) {
            QVariantList out;
            for (const auto &[id, status, category] :
                 {std::tuple{ids[0], QStringLiteral("Passive"), QString()}, std::tuple{ids[1], spotifyStatus, QStringLiteral("ApplicationStatus")},
                  std::tuple{ids[2], daemonStatus, QStringLiteral("SystemServices")}, std::tuple{ids[3], QStringLiteral("Passive"), QString()}}) {
                QVariantMap m{{QStringLiteral("id"), id}, {QStringLiteral("title"), id}, {QStringLiteral("status"), status}};
                if (!category.isEmpty()) {
                    m[QStringLiteral("category")] = category;
                }
                out << m;
            }
            tray->setProperty("items", out);
        };
        const auto shown = [&] {
            QStringList out;
            for (const QString &id : ids) {
                QVariant r;
                QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, id));
                if (!r.toRectF().isEmpty()) {
                    out << id;
                }
            }
            return out.join(u'|');
        };
        const QVariantMap plasma{{QStringLiteral("showAll"), false},
                                 {QStringLiteral("shown"), QStringList{QStringLiteral("KeePassXC")}},
                                 {QStringLiteral("hidden"), QStringList{QStringLiteral("spotify-client")}}};
        items(QStringLiteral("Active"), QStringLiteral("Active"));
        // No Plasma tray: every app; the system item only when it needs attention.
        QCOMPARE(shown(), QStringLiteral("KeePassXC|spotify-client|idle-app"));
        m_view->setProperty("plasmaTray", plasma);
        // Shown: always; hidden: not while only active; neither: an app
        // shows, the system item while active.
        QCOMPARE(shown(), QStringLiteral("KeePassXC|some-daemon|idle-app"));
        QCOMPARE(m_view->property("trayVisibility").toMap(), QVariantMap{}); // read live, not copied
        items(QStringLiteral("NeedsAttention"), QStringLiteral("Passive"));
        QCOMPARE(shown(), QStringLiteral("KeePassXC|spotify-client|idle-app"));
        // A Tick-Tock setting wins over Plasma's and over the defaults.
        m_view->setProperty("trayVisibility", QVariantMap{{QStringLiteral("KeePassXC"), QStringLiteral("never")},
                                                          {QStringLiteral("idle-app"), QStringLiteral("attention")},
                                                          {QStringLiteral("some-daemon"), QStringLiteral("always")}});
        QCOMPARE(shown(), QStringLiteral("spotify-client|some-daemon"));
        m_view->setProperty("trayVisibility", QVariantMap{});
        // Plasma shows all items: every item, the system one too.
        QVariantMap all = plasma;
        all[QStringLiteral("showAll")] = true;
        items(QStringLiteral("Active"), QStringLiteral("Passive"));
        m_view->setProperty("plasmaTray", all);
        QCOMPARE(shown(), QStringLiteral("KeePassXC|spotify-client|some-daemon|idle-app"));
        // A change in Plasma's tray carries over.
        m_view->setProperty("plasmaTray", QVariantMap{{QStringLiteral("hidden"), QStringList{QStringLiteral("idle-app")}}});
        QCOMPARE(shown(), QStringLiteral("KeePassXC|spotify-client"));
    }

    // Settings are kept by a tray app's own Id, which survives a restart,
    // not by its "service/path", which does not.
    void traySettingsKeepTheAppId()
    {
        QObject *tray = m_root->property("tray").value<QObject *>();
        const auto item = [](const QString &id) {
            return QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("appId"), QStringLiteral("quiet-app")},
                               {QStringLiteral("title"), QStringLiteral("Quiet")}, {QStringLiteral("status"), QStringLiteral("Passive")}};
        };
        tray->setProperty("items", QVariantList{item(QStringLiteral(":1.40/StatusNotifierItem"))});
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("quiet-app")});
        QVariant r;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral(":1.40/StatusNotifierItem")));
        QVERIFY(!r.toRectF().isEmpty());
        // The app restarts under another bus name: still always shown.
        tray->setProperty("items", QVariantList{item(QStringLiteral(":1.77/StatusNotifierItem"))});
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral(":1.77/StatusNotifierItem")));
        QVERIFY(!r.toRectF().isEmpty());
        // Set to never, it does not show even when always shown (open point 19).
        m_view->setProperty("trayVisibility", QVariantMap{{QStringLiteral("quiet-app"), QStringLiteral("never")}});
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral(":1.77/StatusNotifierItem")));
        QVERIFY(r.toRectF().isEmpty());
    }

    // Rule 4.15: Configure… asks the host to open the Tray apps page of
    // System Settings, which lists every tray app (trayAppList: the host's
    // TrayApps) and sets, app by app, whether it shows always, only when it
    // needs attention or never, and whether it shows in full screen.
    void trayAppsAndConfigure()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *tray = m_root->property("tray").value<QObject *>();
        tray->setProperty("items", QVariantList{QVariantMap{{QStringLiteral("id"), QStringLiteral(":1.5/StatusNotifierItem")},
                                                            {QStringLiteral("appId"), QStringLiteral("chat")},
                                                            {QStringLiteral("title"), QStringLiteral("Chat")},
                                                            {QStringLiteral("icon"), QStringLiteral("chat-icon")},
                                                            {QStringLiteral("status"), QStringLiteral("Passive")}}});
        // A setting kept for an app that is not running is listed too.
        m_view->setProperty("trayFullScreen", QVariantMap{{QStringLiteral("player"), true}});

        // Configure… in the Timepiece pie asks the host for the page.
        QSignalSpy configure(m_view, SIGNAL(configureRequested()));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QTest::mouseClick(w, Qt::RightButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        const QPoint p = slicePoint(pie, QStringLiteral("Configure…"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(configure.size(), 1);
        QVERIFY(!pie->property("open").toBool());

        const auto list = [&] {
            const QVariant v = m_view->property("trayAppList");
            return v.value<QJSValue>().toVariant().toList();
        };
        QStringList keys;
        for (const QVariant &v : list()) {
            keys << v.toMap().value(QStringLiteral("key")).toString() + (v.toMap().value(QStringLiteral("running")).toBool() ? QString() : QStringLiteral("*"));
        }
        // The hardware status glyphs first (hardwareGlyphs), then the apps.
        QCOMPARE(keys.join(u'|'), QStringLiteral("status:volume|status:network|status:bluetooth|status:battery|chat|player*"));
        const QVariantMap volume = list().at(0).toMap();
        QCOMPARE(volume.value(QStringLiteral("status")).toBool(), true);
        QCOMPARE(volume.value(QStringLiteral("running")).toBool(), true);
        const QVariantMap chatApp = list().at(4).toMap();
        QCOMPARE(chatApp.value(QStringLiteral("label")).toString(), QStringLiteral("Chat"));
        QCOMPARE(chatApp.value(QStringLiteral("icon")).toString(), QStringLiteral("chat-icon"));
        QCOMPARE(chatApp.value(QStringLiteral("status")).toBool(), false);
        // What an app with no setting of its own shows as, and why.
        QCOMPARE(chatApp.value(QStringLiteral("defaultVisibility")).toString(), QStringLiteral("always"));
        QCOMPARE(chatApp.value(QStringLiteral("defaultSource")).toString(), QStringLiteral("app-shown"));
        QVERIFY(!volume.value(QStringLiteral("defaultVisibility")).toString().isEmpty());
        QVERIFY(!volume.value(QStringLiteral("defaultSource")).toString().isEmpty());
        const QVariantMap gone = list().at(5).toMap();
        QCOMPARE(gone.value(QStringLiteral("label")).toString(), QStringLiteral("player"));
        QCOMPARE(gone.value(QStringLiteral("icon")).toString(), QString());

        // Chat (an app: no Category) shows by default, "all non-system tray
        // apps" (the maintainer, 2026-12-13).
        QVariant r;
        const auto iconShown = [&] {
            QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral(":1.5/StatusNotifierItem")));
            return !r.toRectF().isEmpty();
        };
        QVERIFY(iconShown());
        // A choice of its own wins: When it needs attention hides it while passive.
        m_view->setProperty("trayVisibility", QVariantMap{{QStringLiteral("chat"), QStringLiteral("attention")}});
        QVERIFY(!iconShown());
        m_view->setProperty("trayVisibility", QVariantMap{{QStringLiteral("chat"), QStringLiteral("always")}});
        QVERIFY(iconShown());
        m_view->setProperty("trayVisibility", QVariantMap{});
        {
            // With Plasma's tray settings, an app with none of its own shows
            // what Plasma gives it.
            auto unset = qScopeGuard([&] { m_view->setProperty("plasmaTray", QVariantMap{}); });
            m_view->setProperty("plasmaTray", QVariantMap{{QStringLiteral("hidden"), QStringList{QStringLiteral("chat")}}});
            QVERIFY(!iconShown());
            m_view->setProperty("plasmaTray", QVariantMap{{QStringLiteral("shown"), QStringList{}}});
            QVERIFY(iconShown());
        }
    }

    // Rules 4.6 and 4.7 (plates pp. 87, 92, 103): the core is a pill of its
    // own, raised over the bands and thicker than they are, holding the recall
    // and overview buttons with the clock in its middle; the bands are
    // separate pills that run on under it to the clock.
    void corePillAndBands()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QVERIFY(QQuickTest::qWaitForPolish(w));
        QQuickItem *core = findItem(w->contentItem(), QStringLiteral("corePill"));
        QQuickItem *before = findItem(w->contentItem(), QStringLiteral("bandPill-before"));
        QVERIFY(core && before);
        const QRectF clock = m_view->property("clockRect").toRectF();
        const QRectF recall = m_view->property("recallRect").toRectF();
        const QRectF overview = m_view->property("overviewRect").toRectF();
        const QRectF c = core->mapRectToScene(QRectF(0, 0, core->width(), core->height()));
        const QRectF b = before->mapRectToScene(QRectF(0, 0, before->width(), before->height()));
        qDebug() << "core" << c << "band" << b << "visible" << core->isVisible() << before->isVisible() << "clock" << clock;
        QVERIFY(core->isVisible());
        QVERIFY(before->isVisible());
        // The core spans recall, clock and overview, the clock in its middle
        // (to the half pixel: the pills are snapped to whole pixels at rest).
        QVERIFY(qAbs(c.left() - recall.left()) <= 0.5);
        QVERIFY(qAbs(c.right() - overview.right()) <= 0.5);
        QVERIFY(qAbs(c.center().x() - clock.center().x()) <= 0.5);
        // Thicker than the band, both centred on the same line.
        QVERIFY(c.height() > b.height());
        QCOMPARE(c.center().y(), b.center().y());
        // The band ends at the clock, under the core: unbroken behind the face.
        QVERIFY(qAbs(b.right() - clock.center().x()) <= 0.5);
        QVERIFY(b.left() < recall.left());
        // TP-01: at rest every drawn edge of both pills is on a whole pixel.
        for (const QRectF &r : {c, b}) {
            for (const qreal v : {r.left(), r.top(), r.right(), r.bottom()}) {
                QCOMPARE(v, qreal(qRound(v)));
            }
        }
        // The band's fill and its rim are separate paths, both on the curve
        // renderer where the GPU has one (offscreen here: any).
        QQuickItem *shape = findItem(w->contentItem(), QStringLiteral("bandShape-before"));
        QVERIFY(shape);
        QCOMPARE(shape->property("preferredRendererType").toInt(), 4);
    }

    // TP-01: the clock's ticks are a whole number of pixels apart at any
    // zoom, so their gaps are even.
    void ticksEvenlySpaced()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        for (const double zoom : {1.0, 1.12, 1.25}) {
            m_view->setProperty("zoom", zoom);
            QVERIFY(QQuickTest::qWaitForPolish(w));
            QQuickItem *before = findItem(w->contentItem(), QStringLiteral("bandPill-before"));
            QVERIFY(before);
            QList<qreal> xs;
            const std::function<void(QQuickItem *)> collect = [&](QQuickItem *item) {
                for (QQuickItem *i : item->childItems()) {
                    if (i->objectName() == QLatin1String("tick")) {
                        xs << i->x();
                    }
                    collect(i);
                }
            };
            collect(before);
            std::sort(xs.begin(), xs.end());
            QVERIFY2(xs.size() >= 3, qPrintable(QString::number(xs.size())));
            for (qsizetype i = 0; i < xs.size(); ++i) {
                QCOMPARE(xs[i], qreal(qRound(xs[i])));
                if (i > 1) {
                    QCOMPARE(xs[i] - xs[i - 1], xs[1] - xs[0]);
                }
            }
        }
        m_view->setProperty("zoom", 1.0);
    }

    // LW-14: a click on the status pie's hub leads home: the home pie opens.
    void hubClickOpensHome()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QTest::mouseClick(w, Qt::LeftButton, {}, bandPoint(m_view->property("statusBandRect").toRectF()).toPoint());
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("status"));
        const QVariantMap level = pie->property("levels").toList().first().toMap();
        QVERIFY(!level.value(QStringLiteral("hubless")).toBool());
        const QPoint hub(int(level.value(QStringLiteral("x")).toDouble()), int(level.value(QStringLiteral("y")).toDouble()));
        QTest::mouseMove(w, hub);
        QTest::mouseClick(w, Qt::LeftButton, {}, hub);
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("home"));
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
    }

    // TP-15 (maintainer decision): a screen reader's press on the clock, a
    // core button or a band icon does what a click does.
    void pressActionsAsClicks()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        const auto press = [&](const QString &name) {
            QQuickItem *item = findItem(w->contentItem(), name);
            QVERIFY2(item, qPrintable(name));
            QAccessibleInterface *a = QAccessible::queryAccessibleInterface(item);
            QVERIFY2(a && a->actionInterface(), qPrintable(name));
            QVERIFY2(a->actionInterface()->actionNames().contains(QAccessibleActionInterface::pressAction()), qPrintable(name));
            a->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
        };
        press(QStringLiteral("clock"));
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("home"));
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
        QSignalSpy recall(m_view, SIGNAL(recallClicked()));
        press(QStringLiteral("core-recall"));
        QCOMPARE(recall.size(), 1);
        press(QStringLiteral("icon-volume"));
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("ind:volume"));
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
    }

    // LW-35 (rule 4.8): centred, the clock stays in the middle of its edge
    // when a glyph comes or goes, at rest and on the way; and a band that
    // loses a glyph shrinks with it, with no gap left for a pose.
    void clockStaysWhenAGlyphComesAndGoes()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QTRY_VERIFY(!m_view->property("morphing").toBool());
        QQuickItem *clock = findItem(w->contentItem(), QStringLiteral("clock"));
        QVERIFY(clock);
        const auto mid = [&] { return clock->mapToScene(QPointF(clock->width() / 2, clock->height() / 2)); };
        const QPointF before = mid();
        const QStringList shown = m_view->property("alwaysShown").toStringList();
        m_view->setProperty("motionScale", 1.0);
        double worst = 0;
        m_view->setProperty("alwaysShown", shown + QStringList{QStringLiteral("battery")});
        for (int i = 0; i < 40; ++i) {
            QTest::qWait(20);
            worst = std::max(worst, std::abs(mid().x() - before.x()));
        }
        QTRY_VERIFY(!m_view->property("morphing").toBool());
        qDebug() << "glyph in: worst clock shift" << worst << "at rest" << mid().x() - before.x();
        QVERIFY2(worst <= 1, qPrintable(QString::number(worst)));
        // Gone again: back the same, and the band has no gap meanwhile.
        m_view->setProperty("alwaysShown", shown);
        worst = 0;
        for (int i = 0; i < 40; ++i) {
            QTest::qWait(20);
            worst = std::max(worst, std::abs(mid().x() - before.x()));
            const QRectF drawn = m_view->property("drawnBefore").toRectF();
            const QRectF band = m_view->property("beforeBandRect").toRectF();
            QVERIFY2(qAbs(drawn.width() - band.width()) <= 1, qPrintable(QStringLiteral("%1 vs %2").arg(drawn.width()).arg(band.width())));
        }
        m_view->setProperty("motionScale", 0.0);
        QVERIFY2(worst <= 1, qPrintable(QString::number(worst)));
    }

    // Rule 1.15 on The Timepiece: zoom changes only size. At zoom 2 the
    // clock, the bands, the core pill and the core buttons are twice as big,
    // in the same order and still centered; zoom stays within 0.5 to 3.
    void zoomScalesOnlySize()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        const auto rects = [&] {
            return QList<QRectF>{m_view->property("beforeBandRect").toRectF(), m_view->property("recallRect").toRectF(),
                                 m_view->property("clockRect").toRectF(), m_view->property("overviewRect").toRectF(),
                                 m_view->property("afterBandRect").toRectF()};
        };
        const QList<QRectF> at1 = rects();
        const double core1 = m_view->property("coreThickness").toDouble();
        m_view->setProperty("zoom", 2.0);
        QVERIFY(QQuickTest::qWaitForPolish(w));
        const QList<QRectF> at2 = rects();
        for (int i = 0; i < at1.size(); ++i) {
            if (at1[i].isEmpty()) {
                continue;
            }
            QCOMPARE(at2[i].width(), 2 * at1[i].width());
            QCOMPARE(at2[i].height(), 2 * at1[i].height());
        }
        // Same order along the edge, the clock still in the middle.
        for (int i = 1; i < at2.size(); ++i) {
            if (!at2[i - 1].isEmpty() && !at2[i].isEmpty()) {
                QVERIFY(at2[i - 1].right() <= at2[i].left() + 0.5);
            }
        }
        QCOMPARE(at2[2].center().x(), at1[2].center().x());
        QCOMPARE(m_view->property("coreThickness").toDouble(), 2 * core1);
        // The limits.
        m_view->setProperty("zoom", 5.0);
        QCOMPARE(m_view->property("zoomScale").toDouble(), 3.0);
        m_view->setProperty("zoom", 0.1);
        QCOMPARE(m_view->property("zoomScale").toDouble(), 0.5);
        m_view->setProperty("zoom", 1.0);
    }

    // Each element's own zoom (maintainer decisions, 2026-11-30): Ctrl and
    // the wheel on the bare clock zoom the clock (through tick-tock-input's
    // `when: timepiece` rows) and count as the person's setting; each of its
    // fans keeps its own zoom, which does not change the clock's.
    void eachElementHasItsOwnZoom()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QMetaObject::invokeMethod(m_view, "resetZooms"); // fans remember their zoom in the config file
        QSignalSpy saved(m_view, SIGNAL(zoomChangedByUser(qreal)));
        const QPointF c = m_view->property("clockRect").toRectF().center();
        // Ctrl and the wheel over the bare clock: one notch in.
        QWheelEvent in(c, w->mapToGlobal(c), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        QGuiApplication::sendEvent(w, &in);
        QVERIFY(qAbs(m_view->property("zoomScale").toDouble() - 1.12) < 1e-6);
        QCOMPARE(saved.size(), 1);
        QVERIFY(!pie->property("open").toBool());
        // Saved in the pie engine's remembered zoom, under the clock's key,
        // beside its fans' (integration decision, 2026-12-01).
        auto *remembered = m_engine.singletonInstance<QObject *>("org.ticktock.pieengine", "RememberedZoom");
        QVERIFY(remembered);
        const auto clockZoom = [&] {
            qreal z = 0;
            QMetaObject::invokeMethod(remembered, "zoomFor", Q_RETURN_ARG(qreal, z), Q_ARG(QString, QStringLiteral("timepiece/clock")));
            return z;
        };
        QVERIFY(qAbs(clockZoom() - 1.12) < 1e-6);
        // Without Ctrl the wheel does not zoom.
        QWheelEvent plain(c, w->mapToGlobal(c), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QGuiApplication::sendEvent(w, &plain);
        QVERIFY(qAbs(m_view->property("zoomScale").toDouble() - 1.12) < 1e-6);
        // A change made elsewhere (a settings page) is followed, not saved again.
        QMetaObject::invokeMethod(remembered, "setZoomFor", Q_ARG(QString, QStringLiteral("timepiece/clock")), Q_ARG(qreal, 1.25));
        QVERIFY(qAbs(m_view->property("zoomScale").toDouble() - 1.25) < 1e-6);
        QCOMPARE(saved.size(), 1);
        // A zoom only shown (the host's SetZoom test hook) is not saved.
        m_view->setProperty("zoom", 2.0);
        QVERIFY(qAbs(clockZoom() - 1.25) < 1e-6);
        m_view->setProperty("zoom", 1.25);
        // The home fan opens at its own zoom, not the clock's.
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mouseClick(w, Qt::LeftButton, {}, clock);
        QVERIFY(pie->property("open").toBool());
        QVERIFY(qAbs(pie->property("zoom").toDouble() - 1.0) < 1e-6);
        // Zooming the fan zooms the fan only, and it keeps that zoom.
        QMetaObject::invokeMethod(pie, "zoomBy", Q_ARG(int, 2));
        QVERIFY(qAbs(m_view->property("zoomScale").toDouble() - 1.25) < 1e-6);
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
        QTest::mouseClick(w, Qt::LeftButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        QVERIFY(pie->property("open").toBool());
        QVERIFY(qAbs(pie->property("zoom").toDouble() - 1.12 * 1.12) < 1e-6);
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!pie->property("open").toBool());
        m_view->setProperty("zoom", 1.0);
        QMetaObject::invokeMethod(m_view, "resetZooms");
    }

    // Rule 4.2 with the maintainer's decision of 2026-11-30: at a fan zoom
    // where the home fan would be cut off by the screen, it shifts or flips to the
    // side with room, and lies whole on screen.
    void fanFitsAtEveryZoom()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        // The fan's size comes from the engine (PieController.metrics), not a mirrored number.
        const QVariantMap metrics = pie->property("metrics").toMap();
        QVERIFY(metrics.contains(QStringLiteral("radius")));
        QCOMPARE(m_view->property("fanRadius").toDouble(), metrics.value(QStringLiteral("radius")).toDouble());
        QCOMPARE(m_view->property("zoomStep").toDouble(), metrics.value(QStringLiteral("zoomStep")).toDouble());
        QCOMPARE(m_view->property("maxZoom").toDouble(), metrics.value(QStringLiteral("maxZoom")).toDouble());
        w->resize(800, 800);
        QTRY_COMPARE(m_controller->property("screen").toRectF().width(), 800.0); // the resize arrives later
        QMetaObject::invokeMethod(m_view, "setFanZoom", Q_ARG(QVariant, QStringLiteral("home")), Q_ARG(QVariant, 3.0));
        QVERIFY(QQuickTest::qWaitForPolish(w));
        QTest::mouseClick(w, Qt::LeftButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        QVERIFY(pie->property("open").toBool());
        const QVariantMap level = pie->property("levels").toList().first().toMap();
        const double radius = level.value(QStringLiteral("radius")).toDouble();
        const double x = level.value(QStringLiteral("x")).toDouble();
        const double y = level.value(QStringLiteral("y")).toDouble();
        qDebug() << "fan" << level.value(QStringLiteral("form")) << level.value(QStringLiteral("spanStart")) << x << y << radius;
        // A half fan 2 x 450 px wide cannot fit 800 px: a quarter fan, whole on screen.
        QCOMPARE(level.value(QStringLiteral("form")).toInt(), 2); // CornerFan
        QVERIFY(x - radius >= -0.5 || x + radius <= 800.5);
        QVERIFY(x >= -0.5 && x <= 800.5 && y - radius >= -0.5);
        const double start = level.value(QStringLiteral("spanStart")).toDouble();
        const double end = start + 90;
        for (double a : {start, end}) {
            const double px = x + radius * std::sin(qDegreesToRadians(a));
            QVERIFY2(px >= -0.5 && px <= 800.5, qPrintable(QString::number(px)));
        }
        pie->metaObject()->invokeMethod(pie, "dismiss");
        QMetaObject::invokeMethod(m_view, "resetZooms");
        w->resize(1280, 800);
        QTRY_COMPARE(m_controller->property("screen").toRectF().width(), 1280.0);
    }

    // Rule 4.7: the overview button opens tick-tock-windows' overview, lit
    // while it is open; dimmed, and asking for nothing, without it.
    void overviewButton()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQuickItem *button = findItem(w->contentItem(), QStringLiteral("core-overview"));
        QVERIFY(button);
        const QPoint at = m_view->property("overviewRect").toRectF().center().toPoint();
        QSignalSpy missing(m_view, SIGNAL(overviewUnavailable()));
        QVERIFY(!m_view->property("overviewAvailable").toBool());
        QCOMPARE(button->opacity(), 0.4);
        QTest::mouseClick(w, Qt::LeftButton, {}, at);
        QCOMPARE(missing.size(), 1);

        // tick-tock-windows as the host provides it (windowslink.h).
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQml
            QtObject {
                property bool available: true
                property bool overviewOpen: false
                property string asked
                function showOverview(source) { asked = source; overviewOpen = true; return true }
            }
        )", QUrl(QStringLiteral("file:///windows.qml")));
        std::unique_ptr<QObject> windows(c.create());
        QVERIFY2(windows, qPrintable(c.errorString()));
        m_view->setProperty("windows", QVariant::fromValue(windows.get()));
        QCOMPARE(button->opacity(), 1.0);
        QVERIFY(!m_view->property("overviewLit").toBool());
        QTest::mouseClick(w, Qt::LeftButton, {}, at);
        QCOMPARE(windows->property("asked").toString(), QStringLiteral("timepiece"));
        QVERIFY(m_view->property("overviewLit").toBool());
        QCOMPARE(missing.size(), 1);
        QVERIFY(!m_view->property("pie").value<QObject *>()->property("open").toBool()); // no pie opened
        windows->setProperty("overviewOpen", false);
        QVERIFY(!m_view->property("overviewLit").toBool());
        m_view->setProperty("windows", QVariant());
    }

    // Maintainer decision 40: On a schedule (the chosen visibility applies
    // inside the ranges, the default outside) and Per screen (the screens its
    // icon may show on). The settings are written in System Settings.
    void trayScheduleAndScreens()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *tray = m_root->property("tray").value<QObject *>();
        const auto setStatus = [&](const QString &status) {
            tray->setProperty("items", QVariantList{QVariantMap{{QStringLiteral("id"), QStringLiteral(":1.5/StatusNotifierItem")},
                                                                {QStringLiteral("appId"), QStringLiteral("chat")},
                                                                {QStringLiteral("title"), QStringLiteral("Chat")},
                                                                {QStringLiteral("status"), status}}});
        };
        const auto shows = [&] {
            QVariant r;
            QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral(":1.5/StatusNotifierItem")));
            return !r.toRectF().isEmpty();
        };
        const auto at = [&](int day, int hour) { // 2026-11-30 is a Monday
            m_view->setProperty("now", QDateTime(QDate(2026, 11, 29).addDays(day), QTime(hour, 0)));
        };
        m_view->setProperty("ownTimer", false);
        setStatus(QStringLiteral("Passive"));

        // Always, on weekdays from nine to five; When it needs attention otherwise.
        m_view->setProperty("trayVisibility", QVariantMap{{QStringLiteral("chat"), QStringLiteral("always")}});
        m_view->setProperty("traySchedule", QVariantMap{{QStringLiteral("chat"), QStringLiteral("Mon-Fri 09:00-17:00")}});
        at(2, 10);
        QVERIFY(shows());
        at(2, 18);
        QVERIFY(!shows());
        at(6, 10);
        QVERIFY(!shows());
        // Never in working hours: hidden then even when it needs attention,
        // and back to the default after.
        setStatus(QStringLiteral("NeedsAttention"));
        m_view->setProperty("trayVisibility", QVariantMap{{QStringLiteral("chat"), QStringLiteral("never")}});
        at(2, 10);
        QVERIFY(!shows());
        at(2, 18);
        QVERIFY(shows());
        m_view->setProperty("traySchedule", QVariantMap{});
        m_view->setProperty("trayVisibility", QVariantMap{});

        // Per screen: only on the screens listed; none listed, every screen.
        const QString here = m_view->property("screenName").toString();
        m_view->setProperty("trayScreens", QVariantMap{{QStringLiteral("chat"), QStringList{QStringLiteral("elsewhere")}}});
        QVERIFY(!shows());
        m_view->setProperty("trayScreens", QVariantMap{{QStringLiteral("chat"), QStringList{QStringLiteral("elsewhere"), here}}});
        QVERIFY(shows());
        m_view->setProperty("trayScreens", QVariantMap{{QStringLiteral("chat"), QStringList{}}});
        QVERIFY(!shows());
        m_view->setProperty("trayScreens", QVariantMap{});
        QVERIFY(shows());
    }

    // Rule 4.15: right-clicking the clock opens the Timepiece pie, eight
    // slices left to right, Size inside Move and Calendar after Clock face
    // (trayPieCalendar()); Clock face changes the face (rule 4.3); Always
    // show flips an icon; Move, Position moves The Timepiece.
    void trayPie()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QObject *pie = m_view->property("pie").value<QObject *>();
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mouseClick(w, Qt::RightButton, {}, clock);
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("tray"));
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Move|Clock face|Calendar|Always show|Order|Notifications|Accessibility|Configure…"));
        QVERIFY(pie->property("levels").toList().first().toMap().value(QStringLiteral("hubless")).toBool());
        // Accessibility (missing tools 19, the maintainer approved
        // 2026-12-22): a ring like Notifications.
        {
            QPoint a = slicePoint(pie, QStringLiteral("Accessibility"));
            QTest::mouseMove(w, a);
            QTest::mouseClick(w, Qt::LeftButton, {}, a);
            QTRY_COMPARE(labels(pie).join(u'|'), QStringLiteral("Screen reader|Zoom|Invert colors|Sticky keys|Accessibility settings…"));
            if (const QString keep = qEnvironmentVariable("TICKTOCK_TEST_KEEP"); !keep.isEmpty()) {
                QDir().mkpath(keep + QStringLiteral("/renderer"));
                QTest::qWait(300);
                w->grabWindow().save(keep + QStringLiteral("/renderer/accessibility-ring.png"));
            }
            QMetaObject::invokeMethod(pie, "dismiss");
            QTest::mouseClick(w, Qt::RightButton, {}, clock);
            QTRY_VERIFY(pie->property("open").toBool());
        }

        if (const QByteArray out = qgetenv("TICKTOCK_TIMEPIECE_SNAPSHOT"); !out.isEmpty()) {
            QTest::mouseMove(w, slicePoint(pie, QStringLiteral("Clock face")));
            QTest::qWait(50);
            QVERIFY(w->grabWindow().save(QString::fromLocal8Bit(out) + QStringLiteral("-traypie.png")));
        }

        // Clock face, Wide digital: a longer clock.
        QPoint p = slicePoint(pie, QStringLiteral("Clock face"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Minimal|Classic|Detailed|Digital|Wide digital"));
        p = slicePoint(pie, QStringLiteral("Wide digital"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(m_view->property("face").toString(), QStringLiteral("wide-digital"));
        QVERIFY(m_view->property("clockRect").toRectF().width() > 80);
        QCOMPARE(m_view->property("clockRect").toRectF().center().x(), 640.0); // still in the middle

        if (const QByteArray out = qgetenv("TICKTOCK_TIMEPIECE_SNAPSHOT"); !out.isEmpty()) {
            QTest::mouseMove(w, QPoint(100, 100));
            QTest::qWait(50);
            QVERIFY(w->grabWindow().save(QString::fromLocal8Bit(out) + QStringLiteral("-wide.png")));
        }

        // Always show, Volume: a flip slice; flipping it off removes the band.
        QTest::mouseClick(w, Qt::RightButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        p = slicePoint(pie, QStringLiteral("Always show"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        p = slicePoint(pie, QStringLiteral("Volume"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QVERIFY(!m_view->property("alwaysShown").toStringList().contains(QStringLiteral("volume")));
        QVERIFY(pie->property("open").toBool()); // a clicked flip leaves the pie open (rule 2.26)
        pie->metaObject()->invokeMethod(pie, "dismiss");

        // Move holds Position and Size (the maintainer, 2026-12-24).
        QTest::mouseClick(w, Qt::RightButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        p = slicePoint(pie, QStringLiteral("Move"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Position|Size"));
        keepPicture(w, QStringLiteral("traypie-move"));
        // Size, Large.
        p = slicePoint(pie, QStringLiteral("Size"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        // Smallest first (the maintainer, 2026-12-24).
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Small|Theme size|Large|Larger"));
        p = slicePoint(pie, QStringLiteral("Large"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(m_view->property("size").toString(), QStringLiteral("large"));
        m_view->setProperty("size", QStringLiteral("theme"));
        QMetaObject::invokeMethod(pie, "dismiss");
        // Move, Position, Top left.
        QTest::mouseClick(w, Qt::RightButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        p = slicePoint(pie, QStringLiteral("Move"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        p = slicePoint(pie, QStringLiteral("Position"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        // Ten placements: more than eight, so the A to Z reel opens in the
        // pie's place (rule 2.15). Turn it to Top left and pick at the marker.
        QObject *controls = m_view->property("controls").value<QObject *>();
        QTRY_COMPARE(controls->property("activeType").toString(), QStringLiteral("reel"));
        QObject *reel = controls->property("reel").value<QObject *>();
        QCOMPARE(reel->property("count").toInt(), 10);
        for (int i = 0; i < 12 && reel->property("markerLabel").toString() != QStringLiteral("Top left"); ++i) {
            QMetaObject::invokeMethod(controls, "turn", Q_ARG(qreal, -1)); // toward Z (open point 8 there)
            QMetaObject::invokeMethod(reel, "advance", Q_ARG(double, 2000));
        }
        QCOMPARE(reel->property("markerLabel").toString(), QStringLiteral("Top left"));
        QMetaObject::invokeMethod(controls, "select");
        QCOMPARE(m_controller->property("defaultPlacement").toString(), QStringLiteral("top-left"));
        QCOMPARE(m_controller->property("placement").toString(), QStringLiteral("top-left"));
    }

    // Missing tools 24 (the maintainer, 2026-12-22): Calendar in the
    // Timepiece pie opens tick-tock-controls' month in the pie's place, with
    // the host's calendar source; Back returns to the pie.
    void trayPieCalendar()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QObject *pie = m_view->property("pie").value<QObject *>();
        QObject *controls = m_view->property("controls").value<QObject *>();
        if (controls->metaObject()->indexOfProperty("calendar") < 0) {
            QSKIP("tick-tock-controls has no calendar control");
        }
        // A stand-in for PlasmaCalendarEvents, with a holiday today.
        QQmlComponent c(qmlEngine(m_root.data()));
        c.setData("import QtQml\nQtObject { signal updated\n"
                  "function show(y, m) {}\n"
                  "function eventsOn(y, m, d) { const t = new Date(); return y === t.getFullYear() && m === t.getMonth() + 1 && d === t.getDate() ? [{ title: \"A holiday\", holiday: true, allDay: true }] : [] } }\n",
                  QUrl());
        std::unique_ptr<QObject> source(c.create());
        QVERIFY2(source, qPrintable(c.errorString()));
        controls->setProperty("calendarSource", QVariant::fromValue(source.get()));
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mouseClick(w, Qt::RightButton, {}, clock);
        QVERIFY(pie->property("open").toBool());
        const QPoint p = slicePoint(pie, QStringLiteral("Calendar"));
        QTest::mouseMove(w, p);
        keepPicture(w, QStringLiteral("calendar-slice"));
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QTRY_COMPARE(controls->property("activeType").toString(), QStringLiteral("calendar"));
        QObject *calendar = controls->property("calendar").value<QObject *>();
        QVERIFY(calendar);
        QCOMPARE(calendar->property("summary").toString(), QStringLiteral("A holiday"));
        QVERIFY(calendar->property("summaryHoliday").toBool());
        keepPicture(w, QStringLiteral("calendar-open"));
        QMetaObject::invokeMethod(controls, "back");
        QTRY_VERIFY(!controls->property("controlActive").toBool());
        QVERIFY(pie->property("open").toBool());
        QMetaObject::invokeMethod(pie, "dismiss");
        controls->setProperty("calendarSource", QVariant::fromValue<QObject *>(nullptr));
    }


    // A slide round the A to Z reel's letters keeps its pointer until it is
    // let go (the maintainer, 2026-12-18): the right button and a second
    // finger on the clock, which closes or switches an open pie, do nothing.
    void aReelSlideKeepsThePointer()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QObject *controls = m_view->property("controls").value<QObject *>();
        if (!controls->property("ownsPointer").isValid()) {
            QSKIP("tick-tock-controls without ownsPointer");
        }
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mouseClick(w, Qt::RightButton, {}, clock);
        const QPoint move = slicePoint(pie, QStringLiteral("Move"));
        QTest::mouseMove(w, move);
        QTest::mouseClick(w, Qt::LeftButton, {}, move);
        const QPoint position = slicePoint(pie, QStringLiteral("Position")); // Move holds Position and Size
        QTest::mouseMove(w, position);
        QTest::mouseClick(w, Qt::LeftButton, {}, position);
        QTRY_COMPARE(controls->property("activeType").toString(), QStringLiteral("reel"));
        QPointer<QObject> reel = controls->property("reel").value<QObject *>();
        const auto letter = [&](const char *name) {
            for (const QVariant &v : reel->property("letters").toList()) {
                const QVariantMap l = v.toMap();
                if (l.value(QStringLiteral("letter")).toString() == QLatin1String(name)) {
                    return QPointF(l.value(QStringLiteral("x")).toDouble(), l.value(QStringLiteral("y")).toDouble()).toPoint();
                }
            }
            return QPoint();
        };
        const auto sliding = [&] {
            return pie->property("open").toBool() && reel && reel == controls->property("reel").value<QObject *>()
                && reel->property("scrubbing").toBool() && controls->property("ownsPointer").toBool();
        };
        // The mouse, from R to T, with the right button clicked on the way.
        QTest::mousePress(w, Qt::LeftButton, {}, letter("R"));
        QTest::mouseMove(w, letter("T"));
        QVERIFY(sliding());
        QTest::mousePress(w, Qt::RightButton, {}, letter("T"));
        QTest::mouseRelease(w, Qt::RightButton, {}, letter("T"));
        QVERIFY(sliding());
        // Let go over the clock itself: the reel lands, and the pie stays.
        QTest::mouseMove(w, clock);
        QVERIFY(sliding());
        QTest::mouseRelease(w, Qt::LeftButton, {}, clock);
        QVERIFY(pie->property("open").toBool());
        QVERIFY(reel && !reel->property("scrubbing").toBool());
        // A finger, and a second one tapping the clock.
        QTest::touchEvent(w, screen.get()).press(0, letter("R"));
        QTest::touchEvent(w, screen.get()).move(0, letter("T"));
        QTRY_VERIFY(sliding()); // Qt Quick sends a finger's moves with the next frame
        QTest::touchEvent(w, screen.get()).move(0, letter("T") + QPoint(0, 1)).press(1, clock);
        QTest::touchEvent(w, screen.get()).move(0, letter("T")).release(1, clock);
        QVERIFY(sliding());
        QTest::touchEvent(w, screen.get()).release(0, letter("T"));
        QVERIFY(pie->property("open").toBool());
        QVERIFY(reel && !controls->property("ownsPointer").toBool());
        // Then the pointer is free again: the reel's Back answers a click
        // (the reel is the third level now, Move, Position, so the node
        // chain covers the clock while it is up).
        const QPoint back = reel->property("backCenter").toPointF().toPoint();
        QTest::mouseMove(w, back);
        QTest::mouseClick(w, Qt::LeftButton, {}, back);
        QTRY_VERIFY(!controls->property("controlActive").toBool());
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Position|Size"));
        // With the pie closed, a click on the clock goes to its own pie.
        QMetaObject::invokeMethod(pie, "dismiss");
        QTest::mouseClick(w, Qt::LeftButton, {}, clock);
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("home"));
    }

    // The gesture vocabulary's shared values (tick-tock-input, matrix format
    // 16), and what the mouse gets of them: a press is a stroke past 12 px,
    // where Qt's own drag distance is 10.
    void gestureValuesAreTheSharedOnes()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQmlComponent c(&m_engine);
        c.setData("import QtQml\nimport org.ticktock.input\nQtObject { readonly property var v: GestureValues }", QUrl(QStringLiteral("file:///values.qml")));
        std::unique_ptr<QObject> holder(c.create());
        QVERIFY2(holder, qPrintable(c.errorString()));
        const QObject *shared = holder->property("v").value<QObject *>();
        QVERIFY(shared);
        const std::pair<const char *, const char *> same[] = {{"holdMs", "timepieceMoveHoldMs"},
                                                              {"listHoldMs", "listHoldMs"},
                                                              {"pressHoldMs", "pressHoldMs"},
                                                              {"pressSlop", "pressHoldDistance"},
                                                              {"flickThreshold", "flickSpeed"}};
        for (const auto &[mine, theirs] : same) {
            QVERIFY2(m_view->property(mine).isValid(), mine);
            QCOMPARE(m_view->property(mine).toDouble(), shared->property(theirs).toDouble());
        }
        QCOMPARE(m_view->property("holdMs").toInt(), 600);
        QCOMPARE(m_view->property("listHoldMs").toInt(), 500);
        QCOMPARE(m_view->property("pressSlop").toDouble(), 12.0);
        // The mouse, with the move modifier: 11 px is a click still, 13 a move.
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mousePress(w, Qt::LeftButton, Qt::MetaModifier, clock);
        QTest::mouseEvent(QTest::MouseMove, w, Qt::NoButton, Qt::MetaModifier, clock + QPoint(0, -11));
        QCOMPARE(m_view->property("dragging").toString(), QString());
        QTest::mouseEvent(QTest::MouseMove, w, Qt::NoButton, Qt::MetaModifier, clock + QPoint(0, -13));
        QCOMPARE(m_view->property("dragging").toString(), QStringLiteral("timepiece"));
        QTest::mouseRelease(w, Qt::LeftButton, Qt::MetaModifier, clock);
    }

    // The mode follows the input that opens a fan and goes on with it (the
    // input matrix; docs/status/2026-12-31-handheld-rings.md): a finger on a PC
    // handheld has child rings, everything else the node chain. Run a second
    // time with the handheld's rows on (tests/CMakeLists.txt).
    void fansFollowTheInput()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        const bool handheld = qgetenv("TICKTOCK_HANDHELD") == "1";
        QQuickItem *input = findItem(m_view, QStringLiteral("pieInput"));
        QVERIFY(input);
        int touchRow = -1;
        QMetaObject::invokeMethod(input, "modeFor", Q_RETURN_ARG(int, touchRow), Q_ARG(QString, QStringLiteral("touch-screen")));
        if (handheld && touchRow != 1) {
            QSKIP("this tick-tock-input has no rows for a handheld");
        }
        QCOMPARE(touchRow, handheld ? 1 : 0);
        m_view->setProperty("homeMenu", QString::fromUtf8(R"({"format":"org.ticktock.menu","version":1,"menu":{"id":"home","label":"Home","items":[
            {"id":"apps","label":"Apps","items":[
                {"id":"office","label":"Office","items":[{"id":"a","label":"Letter","action":{"type":"t"}},{"id":"b","label":"Sheet","action":{"type":"t"}}]},
                {"id":"games","label":"Games","action":{"type":"t"}},
                {"id":"web","label":"Web","action":{"type":"t"}}]},
            {"id":"table","label":"Table","action":{"type":"t"}},
            {"id":"power","label":"Power","items":[{"id":"s","label":"Sleep","action":{"type":"t"}},{"id":"r","label":"Restart","action":{"type":"t"}}]},
            {"id":"music","label":"Music","action":{"type":"t"}}]}})"));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QSignalSpy activated(m_view, SIGNAL(activated(QString, QVariant, QString, QVariant)));
        const QPoint clock = center(m_view->property("clockRect").toRectF()).toPoint();
        const auto level = [&](int i) { return pie->property("levels").toList().value(i).toMap(); };
        const auto levels = [&] { return int(pie->property("levels").toList().size()); };
        // Ring: the submenu goes round the same middle as the fan; chain: it
        // is a pie of its own, somewhere else.
        const auto isRing = [&](int i) {
            return std::hypot(level(i).value(u"x"_s).toDouble() - level(0).value(u"x"_s).toDouble(), level(i).value(u"y"_s).toDouble() - level(0).value(u"y"_s).toDouble()) < 1;
        };
        const auto onScreen = [&] {
            for (const QVariant &v : pie->property("levels").toList()) {
                const QVariantMap l = v.toMap();
                if (l.value(u"form"_s).toInt() == 3) {
                    continue;
                }
                const double r = l.value(u"radius"_s).toDouble() + 21;
                for (double a = l.value(u"spanStart"_s).toDouble(), end = a + l.value(u"span"_s).toDouble(); a <= end; a += 2) {
                    const double x = l.value(u"x"_s).toDouble() + r * std::sin(a * M_PI / 180), y = l.value(u"y"_s).toDouble() - r * std::cos(a * M_PI / 180);
                    if (x < -1 || y < -1 || x > w->width() + 1 || y > w->height() + 1) {
                        return false;
                    }
                }
            }
            return true;
        };
        const auto shut = [&] {
            QMetaObject::invokeMethod(pie, "dismiss");
            QTest::qWait(20);
        };
        const auto click = [&](QPoint p) { QTest::mouseClick(w, Qt::LeftButton, {}, p); };
        const QString home = QStringLiteral("home");
        const auto openPie = [&] { return m_view->property("openPie").toString(); };
        Finger finger(w);

        // Twice over: the second time the finger is the input in use already.
        for (int round = 0; round < 2; ++round) {
            finger.tap(clock);
            QTRY_COMPARE(openPie(), home);
            QCOMPARE(pie->property("mode").toInt(), handheld ? 1 : 0);
            finger.tap(slicePoint(pie, QStringLiteral("Apps")));
            QTRY_COMPARE(levels(), 2);
            QCOMPARE(isRing(1), handheld);
            QVERIFY(onScreen() || !handheld);
            finger.tap(slicePoint(pie, QStringLiteral("Office")));
            QTRY_COMPARE(levels(), 3);
            QCOMPARE(isRing(2), handheld);
            QVERIFY(onScreen() || !handheld);
            keepPicture(w, QStringLiteral("finger-rings"));
            finger.tap(slicePoint(pie, QStringLiteral("Sheet")));
            QTRY_COMPARE(activated.size(), 1);
            QCOMPARE(activated.takeFirst().at(1).toStringList().join(u'/'), QStringLiteral("apps/office/b"));
            QTRY_VERIFY(!pie->property("open").toBool());
        }

        // In one stroke from the clock: the lift on Apps opens its submenu.
        finger.press(clock);
        QTRY_COMPARE(openPie(), home);
        finger.move(slicePoint(pie, QStringLiteral("Apps")));
        finger.lift();
        QTRY_COMPARE(levels(), 2);
        QCOMPARE(isRing(1), handheld);
        // Held on the open pie and lifted there: back a level, then out.
        finger.press(slicePoint(pie, QStringLiteral("Web")));
        QTest::qWait(700);
        finger.lift();
        QTRY_COMPARE(levels(), 1);
        QVERIFY(pie->property("open").toBool());

        // The mouse goes on with the finger's pie, and the finger with the mouse's.
        QTest::mouseMove(w, slicePoint(pie, QStringLiteral("Power")) + QPoint(2, 2));
        QTest::mouseMove(w, slicePoint(pie, QStringLiteral("Power")) - QPoint(2, 2));
        click(slicePoint(pie, QStringLiteral("Power")));
        QTRY_COMPARE(levels(), 2);
        QVERIFY(!isRing(1));
        shut();
        click(clock);
        QTRY_COMPARE(openPie(), home);
        QCOMPARE(pie->property("mode").toInt(), 0);
        finger.tap(slicePoint(pie, QStringLiteral("Apps")));
        QTRY_COMPARE(levels(), 2);
        QCOMPARE(isRing(1), handheld);
        shut();
        // The mouse alone, after the finger.
        for (int round = 0; round < 2; ++round) {
            click(clock);
            QTRY_COMPARE(openPie(), home);
            QTest::mouseMove(w, slicePoint(pie, QStringLiteral("Apps")) + QPoint(2, 2));
            click(slicePoint(pie, QStringLiteral("Apps")));
            QTRY_COMPARE(levels(), 2);
            QVERIFY(!isRing(1));
            shut();
        }

        // Not pressed for at all: the last finger is no reason for rings.
        finger.tap(clock);
        QTRY_COMPARE(openPie(), home);
        shut();
        QVariant opened;
        QVERIFY(QMetaObject::invokeMethod(m_view, "openFanUnpressed", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QStringLiteral("status"))));
        QVERIFY(opened.toBool());
        QCOMPARE(pie->property("mode").toInt(), 0);
        shut();

        // The Tray apps ring of the status pie, and the hub, which leads home.
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        finger.tap(band);
        QTRY_COMPARE(openPie(), QStringLiteral("status"));
        finger.tap(slicePoint(pie, QStringLiteral("Tray apps")));
        QTRY_COMPARE(levels(), 2);
        QCOMPARE(isRing(1), handheld);
        QVERIFY(onScreen() || !handheld);
        keepPicture(w, QStringLiteral("finger-tray-apps"));
        if (handheld) {
            finger.tap(QPointF(level(0).value(u"x"_s).toDouble(), level(0).value(u"y"_s).toDouble()).toPoint());
            QTRY_COMPARE(openPie(), home);
            QCOMPARE(pie->property("mode").toInt(), 1);
        }
        shut();
    }

    // The Volume pie opens again when an output comes or goes: in the mode it
    // was opened in, whichever input has been used in it.
    void aPieOpenedAgainKeepsItsMode()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        const bool handheld = qgetenv("TICKTOCK_HANDHELD") == "1";
        QQuickItem *input = findItem(m_view, QStringLiteral("pieInput"));
        QVERIFY(input);
        int touchRow = -1;
        QMetaObject::invokeMethod(input, "modeFor", Q_RETURN_ARG(int, touchRow), Q_ARG(QString, QStringLiteral("touch-screen")));
        if (handheld && touchRow != 1) {
            QSKIP("this tick-tock-input has no rows for a handheld");
        }
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQml
            import org.ticktock.controls
            QtObject {
                property list<QtObject> all: [
                    MemoryBinding { bindingId: "output-volume"; current: 0.5; step: 0.05 },
                    MemoryBinding { bindingId: "output-mute"; current: 0; step: 1 }
                ]
                property QtObject audio: QtObject {
                    property bool available: true
                    property var outputs: [{ name: "a", label: "Speakers", current: true }]
                    function setOutput(name) {}
                }
            }
        )", QUrl(QStringLiteral("file:///outputs.qml")));
        std::unique_ptr<QObject> holder(c.create());
        QVERIFY2(holder, qPrintable(c.errorString()));
        QQmlListReference list(holder.get(), "all");
        m_view->setProperty("bindings", QVariant::fromValue(QList<QObject *>{list.at(0), list.at(1)}));
        QObject *audio = holder->property("audio").value<QObject *>();
        m_view->setProperty("audio", QVariant::fromValue(audio));
        QObject *pie = m_view->property("pie").value<QObject *>();
        const auto outputs = [&](int count) { // and the pie opened again for them
            QVariantList l;
            for (int i = 0; i < count; ++i) {
                l << QVariantMap{{u"name"_s, QString::number(i)}, {u"label"_s, u"Output %1"_s.arg(i)}, {u"current"_s, i == 0}};
            }
            const int opened = m_view->property("fansOpened").toInt();
            audio->setProperty("outputs", l);
            return QTest::qWaitFor([&] { return m_view->property("fansOpened").toInt() == opened + 1; }) && pie->property("open").toBool()
                && m_view->property("openPie").toString() == u"ind:volume"_s;
        };
        QVariant r;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("volume")));
        const QPoint icon = r.toRectF().center().toPoint();
        Finger finger(w);

        finger.tap(icon);
        QTRY_COMPARE(m_view->property("openPie").toString(), u"ind:volume"_s);
        QCOMPARE(pie->property("mode").toInt(), handheld ? 1 : 0);
        QVERIFY(outputs(2));
        QCOMPARE(pie->property("mode").toInt(), handheld ? 1 : 0);
        QMetaObject::invokeMethod(pie, "dismiss");
        QTest::qWait(20);

        // Opened with the mouse, then a finger flips Mute in it.
        QTest::mouseMove(w, icon);
        QTest::mouseClick(w, Qt::LeftButton, {}, icon);
        QTRY_COMPARE(m_view->property("openPie").toString(), u"ind:volume"_s);
        QCOMPARE(pie->property("mode").toInt(), 0);
        finger.tap(slicePoint(pie, QStringLiteral("Mute")));
        QTRY_COMPARE(list.at(1)->property("current").toReal(), 1.0);
        QVERIFY(pie->property("open").toBool());
        QVERIFY(outputs(3));
        QCOMPARE(pie->property("mode").toInt(), 0);
        QMetaObject::invokeMethod(pie, "dismiss");
        m_view->setProperty("audio", QVariant());
    }

    // At every place of The Timepiece a finger's rings stay on the screen.
    void fingerRingsStayOnTheScreen()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QJsonArray inner, third;
        for (int i = 0; i < 6; ++i) {
            third.append(QJsonObject{{u"id"_s, u"c%1"_s.arg(i)}, {u"label"_s, u"Inner %1"_s.arg(i)}, {u"action"_s, QJsonObject{{u"type"_s, u"t"_s}}}});
        }
        for (int i = 0; i < 6; ++i) {
            inner.append(QJsonObject{{u"id"_s, u"b%1"_s.arg(i)}, {u"label"_s, u"Group %1"_s.arg(i)}, {u"items"_s, third}});
        }
        QJsonArray outer;
        for (int i = 0; i < 6; ++i) {
            outer.append(QJsonObject{{u"id"_s, u"a%1"_s.arg(i)}, {u"label"_s, u"Ring %1"_s.arg(i)}, {u"items"_s, inner}});
        }
        m_view->setProperty("homeMenu", QString::fromUtf8(QJsonDocument(QJsonObject{{u"format"_s, u"org.ticktock.menu"_s}, {u"version"_s, 1},
            {u"menu"_s, QJsonObject{{u"id"_s, u"home"_s}, {u"label"_s, u"Home"_s}, {u"items"_s, outer}}}}).toJson()));
        Finger finger(w);
        QStringList places;
        QVERIFY(QMetaObject::invokeMethod(m_controller, "placements", Q_RETURN_ARG(QStringList, places)));
        QVERIFY(places.size() > 3);
        int rings = 0;
        for (const QString &place : places) {
            QVERIFY(m_controller->setProperty("defaultPlacement", place));
            QTest::qWait(900);
            const QPoint clock = center(m_view->property("clockRect").toRectF()).toPoint();
            for (int first = 0; first < 6; ++first) {
                finger.tap(clock);
                QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("home"));
                if (pie->property("mode").toInt() != 1) {
                    QMetaObject::invokeMethod(pie, "dismiss");
                    QSKIP("the touch screen has no child rings here");
                }
                finger.tap(slicePoint(pie, u"Ring %1"_s.arg(first)));
                QTRY_COMPARE(pie->property("levels").toList().size(), 2);
                finger.tap(slicePoint(pie, u"Group %1"_s.arg(5 - first)));
                QTRY_COMPARE(pie->property("levels").toList().size(), 3);
                for (const QVariant &v : pie->property("levels").toList()) {
                    const QVariantMap l = v.toMap();
                    if (l.value(u"form"_s).toInt() == 3) {
                        const QRectF box(l.value(u"x"_s).toDouble(), l.value(u"y"_s).toDouble(), 1, l.value(u"rowHeight"_s).toDouble() * 6);
                        QVERIFY2(QRectF(0, 0, w->width(), w->height()).contains(box), qPrintable(place));
                        continue;
                    }
                    ++rings;
                    const double r = l.value(u"radius"_s).toDouble() + 21;
                    for (double a = l.value(u"spanStart"_s).toDouble(), end = a + l.value(u"span"_s).toDouble(); a <= end; a += 2) {
                        const double x = l.value(u"x"_s).toDouble() + r * std::sin(a * M_PI / 180), y = l.value(u"y"_s).toDouble() - r * std::cos(a * M_PI / 180);
                        QVERIFY2(x > -1 && y > -1 && x < w->width() + 1 && y < w->height() + 1,
                                 qPrintable(u"%1, slice %2: (%3, %4)"_s.arg(place).arg(first).arg(x).arg(y)));
                    }
                }
                QMetaObject::invokeMethod(pie, "dismiss");
                QTest::qWait(20);
            }
        }
        QVERIFY(rings > places.size() * 6);
    }

    // A finger held on Wi-Fi, Bluetooth or Night light in the status pie
    // opens its list (the vocabulary's list hold, 500 ms), as the mouse does;
    // it slides to an entry and lifts to choose it (rule 2.17), or lifts where
    // it is and leaves the list open. A tap and a stroke still flip it.
    void fingerHoldOpensTheLists()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQmlComponent c(&m_engine);
        c.setData(R"(
            import QtQml
            import org.ticktock.controls
            QtObject {
                property list<QtObject> all: [
                    MemoryBinding { bindingId: "wifi"; current: 1; step: 1 },
                    MemoryBinding { bindingId: "bluetooth"; current: 0; step: 1 },
                    MemoryBinding { bindingId: "night-light-on"; current: 1; step: 1 },
                    MemoryBinding { bindingId: "night-light"; kind: "pair"; current: 0.8; current2: 0.3; step: 0.05 }
                ]
            }
        )", QUrl(QStringLiteral("file:///fingerflips.qml")));
        std::unique_ptr<QObject> holder(c.create());
        QVERIFY2(holder, qPrintable(c.errorString()));
        QQmlListReference list(holder.get(), "all");
        QList<QObject *> bs{list.at(0), list.at(1), list.at(2), list.at(3)};
        m_view->setProperty("bindings", QVariant::fromValue(bs));
        const auto clear = qScopeGuard([&] { m_view->setProperty("bindings", QVariant()); });
        QObject *network = m_root->property("network").value<QObject *>();
        QObject *bluetooth = m_root->property("bluetooth").value<QObject *>();
        m_view->setProperty("network", QVariant::fromValue(network));
        m_view->setProperty("bluetooth", QVariant::fromValue(bluetooth));
        QTest::qWait(700); // the band grows by the Bluetooth glyph
        QObject *pie = m_view->property("pie").value<QObject *>();
        QObject *controls = m_view->property("controls").value<QObject *>();
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        const auto openPie = [&] { return m_view->property("openPie").toString(); };
        Finger finger(w);
        const auto openStatus = [&] {
            QMetaObject::invokeMethod(pie, "dismiss");
            finger.tap(band);
            QTRY_COMPARE(openPie(), QStringLiteral("status"));
        };

        // Held, and lifted where it is: the list stays, nothing is flipped.
        openStatus();
        finger.press(slicePoint(pie, QStringLiteral("Bluetooth")));
        QTest::qWait(250);
        QCOMPARE(openPie(), QStringLiteral("status")); // not before its time
        QTRY_COMPARE(openPie(), QStringLiteral("list:bluetooth"));
        QTest::qWait(200);
        finger.lift();
        QTest::qWait(100);
        QCOMPARE(openPie(), QStringLiteral("list:bluetooth"));
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Headset|Mouse"));
        QVERIFY(!pie->property("held").toBool());
        QCOMPARE(bs.at(1)->property("value").toDouble(), 0.0);
        QCOMPARE(bluetooth->property("lastToggled").toString(), QString());
        // The list takes the next tap.
        finger.tap(slicePoint(pie, QStringLiteral("Headset")));
        QTRY_COMPARE(bluetooth->property("lastToggled").toString(), QStringLiteral("/org/bluez/hci0/dev_1"));

        // In one stroke: held, slid to Mouse, lifted.
        openStatus();
        finger.press(slicePoint(pie, QStringLiteral("Bluetooth")));
        QTRY_COMPARE(openPie(), QStringLiteral("list:bluetooth"));
        finger.move(slicePoint(pie, QStringLiteral("Mouse")));
        QCOMPARE(bluetooth->property("lastToggled").toString(), QStringLiteral("/org/bluez/hci0/dev_1")); // not by moving
        finger.lift();
        QTRY_COMPARE(bluetooth->property("lastToggled").toString(), QStringLiteral("/org/bluez/hci0/dev_2"));
        QCOMPARE(bs.at(1)->property("value").toDouble(), 0.0);

        // Wi-Fi: its scan starts with the press, and the list that fills in
        // under the finger is still chosen from in the same stroke.
        openStatus();
        const int scans = network->property("scans").toInt();
        finger.press(slicePoint(pie, QStringLiteral("Wi-Fi")));
        QCOMPARE(network->property("scans").toInt(), scans + 1);
        QTRY_COMPARE(openPie(), QStringLiteral("list:wifi"));
        QMetaObject::invokeMethod(network, "answerScan");
        QTRY_COMPARE(labels(pie).join(u'|'), QStringLiteral("Home|Cafe"));
        finger.move(slicePoint(pie, QStringLiteral("Cafe")));
        finger.lift();
        QTRY_COMPARE(network->property("lastConnect").toString(), QStringLiteral("Cafe"));
        QCOMPARE(bs.at(0)->property("value").toDouble(), 1.0);

        // Night light: its pad, which the rest of the press does not turn.
        openStatus();
        const QPoint night = slicePoint(pie, QStringLiteral("Night light"));
        finger.press(night);
        QTRY_COMPARE(openPie(), QStringLiteral("pad:nightlight"));
        finger.move(night + QPoint(60, -40));
        finger.lift();
        QTRY_COMPARE(controls->property("activeType").toString(), QStringLiteral("hub-pad"));
        QCOMPARE(bs.at(2)->property("value").toDouble(), 1.0);
        QCOMPARE(bs.at(3)->property("value").toDouble(), 0.8);
        controls->metaObject()->invokeMethod(controls, "back");
        QTRY_COMPARE(openPie(), QStringLiteral("status")); // LW-15

        // A tap flips, and so does a stroke that ends on it, however long.
        openStatus();
        finger.tap(slicePoint(pie, QStringLiteral("Bluetooth")));
        QTRY_COMPARE(bs.at(1)->property("value").toDouble(), 1.0);
        QCOMPARE(openPie(), QStringLiteral("status"));
        const QPoint blue = slicePoint(pie, QStringLiteral("Bluetooth"));
        finger.press(blue);
        finger.move(blue + QPoint(0, -14));
        QTest::qWait(700);
        QCOMPARE(openPie(), QStringLiteral("status"));
        finger.lift();
        QTRY_COMPARE(bs.at(1)->property("value").toDouble(), 0.0);
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // The matrix's touch row: a pinch on the bare Timepiece zooms it. The
    // second finger cancels the first one's press, so home does not open and
    // the clock does not move.
    void pinchZoomsTheClock()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        const auto zoom = [&] { return m_view->property("zoomScale").toDouble(); };
        const auto reset = qScopeGuard([&] { QMetaObject::invokeMethod(m_view, "resetZooms"); });
        const QString placement = m_controller->property("placement").toString();
        QSignalSpy activated(m_view, SIGNAL(activated(QString, QVariant, QString, QVariant)));
        const double before = zoom();
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        Finger finger(w);

        // One finger after the other. Apart to twice as far: six notches of 12%.
        finger.press(clock);
        finger.second(clock + QPoint(0, -100));
        QVERIFY(!pie->property("open").toBool());
        finger.pinch(clock, clock + QPoint(0, -205));
        QCOMPARE(qRound(std::log(zoom() / before) / std::log(1.12)), 6);
        // Held on past the move's 600 ms: nothing is carried.
        QTest::qWait(700);
        QCOMPARE(m_view->property("dragging").toString(), QString());
        finger.liftBoth();
        QVERIFY(!pie->property("open").toBool());
        QVERIFY(!m_view->property("pressing").toBool());
        QVERIFY(!m_controller->property("held").toBool());
        QCOMPARE(m_controller->property("placement").toString(), placement);

        // Both at once, and together again: back to where it was, and no fan
        // opened even for a moment.
        const int fans = m_view->property("fansOpened").toInt();
        finger.both(clock, clock + QPoint(0, -205));
        QVERIFY(!pie->property("open").toBool());
        finger.pinch(clock, clock + QPoint(0, -100));
        QVERIFY(qAbs(zoom() - before) < 0.01);
        finger.liftBoth();
        QCOMPARE(m_view->property("fansOpened").toInt(), fans);

        // The clock is smaller than two fingertips: with it between them too.
        const QRectF recall = m_view->property("recallRect").toRectF(), overview = m_view->property("overviewRect").toRectF();
        QSignalSpy clicked(m_view, SIGNAL(recallClicked()));
        finger.press(recall.center().toPoint());
        finger.second(overview.center().toPoint());
        finger.pinch(recall.center().toPoint() - QPoint(60, 0), overview.center().toPoint() + QPoint(60, 0));
        QVERIFY(zoom() > before * 1.2);
        finger.liftBoth();
        QCOMPARE(clicked.size(), 0);
        QCOMPARE(activated.size(), 0);

        // Two fingers that rest on the way lose nothing of a notch: 1.1 twice
        // is one (1.12), and the input layer forgets its own part in 300 ms.
        QMetaObject::invokeMethod(m_view, "resetZooms");
        finger.press(clock);
        finger.second(clock + QPoint(0, -100));
        finger.pinch(clock, clock + QPoint(0, -110));
        QCOMPARE(zoom(), before);
        QTest::qWait(400);
        finger.pinch(clock, clock + QPoint(0, -121));
        QCOMPARE(qRound(std::log(zoom() / before) / std::log(1.12)), 1);
        finger.liftBoth();

        // And the clock is the home pie's button again, tapped and stroked.
        QMetaObject::invokeMethod(m_view, "resetZooms");
        QCOMPARE(zoom(), before);
        finger.tap(clock);
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("home"));
        QMetaObject::invokeMethod(pie, "dismiss");
        finger.press(clock);
        const QStringList slices = labels(pie);
        QVERIFY(!slices.isEmpty());
        finger.move(slicePoint(pie, slices.first()));
        finger.lift();
        QVERIFY(activated.size() == 1 || pie->property("levels").toList().size() == 2);
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // Rule 2.18 for the tray apps: a finger held on one opens its menu and
    // does not activate it; it slides to an entry and lifts there, or lifts
    // where it is. A tap activates it, once.
    void fingerHoldOnATrayApp()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *tray = m_root->property("tray").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        const QString id = QStringLiteral("app/StatusNotifierItem");
        const QString menu = QStringLiteral("app:") + id;
        QSignalSpy activated(m_view, SIGNAL(trayActivated(QString)));
        const auto openPie = [&] { return m_view->property("openPie").toString(); };
        const auto iconAt = [&] {
            QVariant r;
            QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, id));
            return r.toRectF().center().toPoint();
        };
        Finger finger(w);

        // Held, lifted where it is.
        finger.press(iconAt());
        QCOMPARE(activated.size(), 0);
        QTRY_COMPARE(openPie(), menu);
        QTest::qWait(300);
        finger.lift();
        QTest::qWait(100);
        QCOMPARE(openPie(), menu);
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Open|Mute"));
        QVERIFY(!pie->property("held").toBool());
        QCOMPARE(activated.size(), 0);
        QCOMPARE(tray->property("lastEvent").toString(), QString());
        QMetaObject::invokeMethod(pie, "dismiss");

        // In one stroke.
        finger.press(iconAt());
        QTRY_COMPARE(openPie(), menu);
        finger.move(slicePoint(pie, QStringLiteral("Open")));
        QCOMPARE(tray->property("lastEvent").toString(), QString());
        finger.lift();
        QTRY_COMPARE(tray->property("lastEvent").toString(), id + QStringLiteral(":1"));
        QVERIFY(!pie->property("open").toBool());
        QCOMPARE(activated.size(), 0);

        // A menu that comes only after the lift stays open, and the lift was no tap.
        tray->setProperty("holdAnswer", true);
        finger.press(iconAt());
        QTRY_COMPARE(m_view->property("pendingAppMenu").toMap().value(QStringLiteral("kind")).toString(), menu);
        finger.lift();
        QMetaObject::invokeMethod(tray, "answer");
        QTRY_COMPARE(openPie(), menu);
        QVERIFY(!pie->property("held").toBool());
        tray->setProperty("holdAnswer", false);
        QMetaObject::invokeMethod(pie, "dismiss");
        // An app with no menu: a right-click gives nothing, and so does a hold.
        tray->setProperty("noMenuFor", id);
        finger.press(iconAt());
        QTest::qWait(700);
        finger.lift();
        QVERIFY(!pie->property("open").toBool());
        QCOMPARE(activated.size(), 0);
        tray->setProperty("noMenuFor", QString());

        // On a busy computer the lift comes with the hold's timer still
        // waiting: the touch's own times make it a hold.
        finger.press(iconAt());
        QThread::msleep(700);
        finger.lift();
        QTRY_COMPARE(openPie(), menu);
        QCOMPARE(activated.size(), 0);
        QMetaObject::invokeMethod(pie, "dismiss");

        // A tap activates it once; a stroke away from it does nothing.
        finger.tap(iconAt());
        QCOMPARE(activated.size(), 1);
        QCOMPARE(tray->property("lastActivated").toString(), id);
        finger.press(iconAt());
        finger.move(iconAt() + QPoint(0, -60));
        QTest::qWait(700);
        finger.lift();
        QCOMPARE(activated.size(), 1);
        QVERIFY(!pie->property("open").toBool());
        // The mouse activates on its press, as before, with a finger used last.
        QTest::mousePress(w, Qt::LeftButton, {}, iconAt());
        QCOMPARE(activated.size(), 2);
        QTest::mouseRelease(w, Qt::LeftButton, {}, iconAt());
        QCOMPARE(activated.size(), 2);

        // An app that is only a menu: the press opens it, and a stroke chooses.
        QVariantList items = tray->property("items").toList();
        QVariantMap item = items.first().toMap();
        item.insert(QStringLiteral("itemIsMenu"), true);
        tray->setProperty("items", QVariantList{item});
        tray->setProperty("lastEvent", QString());
        finger.tap(iconAt());
        QTRY_COMPARE(openPie(), menu);
        QTest::qWait(50);
        QCOMPARE(openPie(), menu);
        QMetaObject::invokeMethod(pie, "dismiss");
        finger.press(iconAt());
        QTRY_COMPARE(openPie(), menu);
        finger.move(slicePoint(pie, QStringLiteral("Open")));
        finger.lift();
        QTRY_COMPARE(tray->property("lastEvent").toString(), id + QStringLiteral(":1"));
        QCOMPARE(activated.size(), 2);
    }

    // The same in the Tray apps ring, where a right press opens the app's
    // menu (LW-13).
    void fingerHoldInTheTrayAppsRing()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *tray = m_root->property("tray").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        const QString id = QStringLiteral("app/StatusNotifierItem");
        const QString menu = QStringLiteral("app:") + id;
        QSignalSpy activated(m_view, SIGNAL(trayActivated(QString)));
        const auto openPie = [&] { return m_view->property("openPie").toString(); };
        Finger finger(w);
        const auto openRing = [&] {
            finger.tap(bandPoint(m_view->property("statusBandRect").toRectF()).toPoint());
            QTRY_COMPARE(openPie(), QStringLiteral("status"));
            finger.tap(slicePoint(pie, QStringLiteral("Tray apps")));
            QTRY_COMPARE(labels(pie).join(u'|'), QStringLiteral("App"));
        };
        openRing();
        finger.press(slicePoint(pie, QStringLiteral("App")));
        QTRY_COMPARE(openPie(), menu);
        QTest::qWait(200);
        finger.lift();
        QTest::qWait(100);
        QCOMPARE(openPie(), menu);
        QCOMPARE(activated.size(), 0);
        QMetaObject::invokeMethod(pie, "dismiss");
        openRing();
        finger.press(slicePoint(pie, QStringLiteral("App")));
        QTRY_COMPARE(openPie(), menu);
        finger.move(slicePoint(pie, QStringLiteral("Open")));
        finger.lift();
        QTRY_COMPARE(tray->property("lastEvent").toString(), id + QStringLiteral(":1"));
        QCOMPARE(activated.size(), 0);
        // A tap still activates it.
        openRing();
        finger.tap(slicePoint(pie, QStringLiteral("App")));
        QTRY_COMPARE(activated.size(), 1);
        // Held on any other slice and lifted, it goes back, as before.
        finger.tap(bandPoint(m_view->property("statusBandRect").toRectF()).toPoint());
        QTRY_COMPARE(openPie(), QStringLiteral("status"));
        finger.press(slicePoint(pie, QStringLiteral("Battery")));
        QTest::qWait(700);
        QCOMPARE(openPie(), QStringLiteral("status"));
        finger.lift();
        QTRY_VERIFY(!pie->property("open").toBool());
    }

    // Rule 2.18 on the status band, its icons and the recall button: what a
    // right-click there gives. The Timepiece is moved from the clock only.
    void fingerHoldOnTheBandAndRecall()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QSignalSpy activated(m_view, SIGNAL(activated(QString, QVariant, QString, QVariant)));
        const auto openPie = [&] { return m_view->property("openPie").toString(); };
        const auto iconAt = [&] {
            QVariant r;
            QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("volume")));
            return r.toRectF().center().toPoint();
        };
        Finger finger(w);
        // The band beside its icons: the status pie, past the 600 ms of a move.
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        finger.press(band);
        QTest::qWait(800);
        QCOMPARE(m_view->property("dragging").toString(), QString());
        QCOMPARE(openPie(), QStringLiteral("status"));
        finger.lift();
        QTest::qWait(100);
        QCOMPARE(openPie(), QStringLiteral("status"));
        QVERIFY(!pie->property("held").toBool());
        QMetaObject::invokeMethod(pie, "dismiss");
        // An icon: its own pie on the press and after a tap, the status pie on a hold.
        finger.tap(iconAt());
        QCOMPARE(openPie(), QStringLiteral("ind:volume"));
        QMetaObject::invokeMethod(pie, "dismiss");
        finger.press(iconAt());
        QCOMPARE(openPie(), QStringLiteral("ind:volume"));
        QTRY_COMPARE(openPie(), QStringLiteral("status"));
        QTest::qWait(300);
        QCOMPARE(m_view->property("dragging").toString(), QString());
        finger.lift();
        QTest::qWait(100);
        QCOMPARE(openPie(), QStringLiteral("status"));
        QCOMPARE(activated.size(), 0);
        QMetaObject::invokeMethod(pie, "dismiss");
        // In one stroke.
        finger.press(iconAt());
        QTRY_COMPARE(openPie(), QStringLiteral("status"));
        finger.move(slicePoint(pie, QStringLiteral("Battery")));
        finger.lift();
        QTRY_COMPARE(activated.size(), 1);
        QCOMPARE(activated.first().at(0).toString(), QStringLiteral("status"));
        QMetaObject::invokeMethod(pie, "dismiss");

        // Recall: the notifications' history on a hold, the list on a tap.
        QSignalSpy clicked(m_view, SIGNAL(recallClicked()));
        QSignalSpy history(m_view, SIGNAL(recallMenuRequested()));
        const QPoint recall = m_view->property("recallRect").toRectF().center().toPoint();
        finger.press(recall);
        QTRY_COMPARE(history.size(), 1);
        finger.lift();
        QCOMPARE(history.size(), 1);
        QCOMPARE(clicked.size(), 0);
        finger.tap(recall);
        QCOMPARE(clicked.size(), 1);
        QCOMPARE(history.size(), 1);
        // The overview button has no right-click: held, it is pressed, as before.
        QSignalSpy overview(m_view, SIGNAL(overviewUnavailable()));
        finger.press(m_view->property("overviewRect").toRectF().center().toPoint());
        QTest::qWait(700);
        finger.lift();
        QCOMPARE(overview.size(), 1);

        // With a pie open, a finger on an icon goes over to its pie and
        // chooses there in the same stroke.
        finger.tap(band);
        QTRY_COMPARE(openPie(), QStringLiteral("status"));
        finger.press(m_view->property("clockRect").toRectF().center().toPoint());
        QCOMPARE(openPie(), QStringLiteral("home"));
        const int chosen = activated.size();
        finger.move(slicePoint(pie, labels(pie).first()));
        finger.lift();
        QVERIFY(activated.size() == chosen + 1 || pie->property("levels").toList().size() == 2);
        QMetaObject::invokeMethod(pie, "dismiss");

        // The clock's own hold is the move, as before: lifted without moving
        // it stays where it is, with no pie.
        const QString placement = m_controller->property("placement").toString();
        finger.press(m_view->property("clockRect").toRectF().center().toPoint());
        QTRY_COMPARE(m_view->property("dragging").toString(), QStringLiteral("timepiece"));
        finger.lift();
        QVERIFY(!pie->property("open").toBool());
        QCOMPARE(m_controller->property("placement").toString(), placement);
        // And dragged, it moves.
        finger.press(m_view->property("clockRect").toRectF().center().toPoint());
        QTRY_COMPARE(m_view->property("dragging").toString(), QStringLiteral("timepiece"));
        finger.move(QPoint(640, 30));
        finger.lift();
        QCOMPARE(m_controller->property("placement").toString(), QStringLiteral("top-center"));
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
    }

    // Holds are judged by the touch's own times: on a busy computer the slide
    // after a hold is handled before the hold's timer. On the clock that was
    // a stroke into home, which chose the slice it ended on.
    void aSlideAfterALateHoldIsNoStroke()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QSignalSpy activated(m_view, SIGNAL(activated(QString, QVariant, QString, QVariant)));
        const QString placement = m_controller->property("placement").toString();
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        Finger finger(w);
        finger.press(clock);
        QThread::msleep(700);
        finger.move(clock + QPoint(0, -200));
        QCOMPARE(m_view->property("dragging").toString(), QStringLiteral("timepiece"));
        QVERIFY(!pie->property("open").toBool());
        finger.lose(); // back where it was
        QCOMPARE(m_view->property("dragging").toString(), QString());
        QCOMPARE(m_controller->property("placement").toString(), placement);

        QVariant r;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("app/StatusNotifierItem")));
        const QPoint icon = r.toRectF().center().toPoint();
        finger.press(icon);
        QThread::msleep(600);
        finger.move(icon + QPoint(0, -30));
        QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("app:app/StatusNotifierItem"));
        finger.lose();
        QCOMPARE(activated.size(), 0);
        QMetaObject::invokeMethod(pie, "dismiss");
        QTRY_VERIFY(!m_view->property("carrying").toBool());
    }

    // The vocabulary's rule 4: a second finger, or a touch the compositor
    // takes, ends the first one's press with nothing chosen.
    void aSecondFingerOrALostTouchCancels()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *tray = m_root->property("tray").value<QObject *>();
        QObject *pie = m_view->property("pie").value<QObject *>();
        QSignalSpy activated(m_view, SIGNAL(activated(QString, QVariant, QString, QVariant)));
        QSignalSpy trayActivated(m_view, SIGNAL(trayActivated(QString)));
        QSignalSpy clicked(m_view, SIGNAL(recallClicked()));
        QSignalSpy history(m_view, SIGNAL(recallMenuRequested()));
        const auto iconAt = [&](const QString &id) {
            QVariant r;
            QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, id));
            return r.toRectF().center().toPoint();
        };
        const QString app = QStringLiteral("app/StatusNotifierItem");
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        const QPoint band = bandPoint(m_view->property("statusBandRect").toRectF()).toPoint();
        const QPoint recall = m_view->property("recallRect").toRectF().center().toPoint();
        const QString placement = m_controller->property("placement").toString();
        const double zoom = m_view->property("zoomScale").toDouble();
        Finger finger(w);
        for (const bool lost : {false, true}) {
            const auto interrupt = [&](QPoint from) {
                if (lost) {
                    finger.lose();
                } else {
                    finger.second(from + QPoint(10, -300));
                }
            };
            for (const QPoint &p : {clock, band, recall, iconAt(QStringLiteral("volume")), iconAt(app)}) {
                finger.press(p);
                interrupt(p);
                QTest::qWait(700); // no hold either
                QVERIFY(!pie->property("open").toBool());
                QVERIFY(!m_view->property("pressing").toBool());
                QVERIFY(!m_controller->property("held").toBool());
                if (!lost) {
                    finger.liftBoth();
                }
                QVERIFY(!pie->property("open").toBool());
            }
            // While it is carried: back where it was.
            finger.press(clock);
            QTRY_COMPARE(m_view->property("dragging").toString(), QStringLiteral("timepiece"));
            finger.move(QPoint(640, 100));
            interrupt(QPoint(640, 400));
            QCOMPARE(m_view->property("dragging").toString(), QString());
            if (!lost) {
                finger.liftBoth();
            }
            QCOMPARE(m_controller->property("placement").toString(), placement);
            QTRY_COMPARE(m_view->property("dragShiftY").toDouble(), 0.0);
            // In the menu its hold opened: nothing is chosen, and the menu stays.
            finger.press(iconAt(app));
            QTRY_COMPARE(m_view->property("openPie").toString(), QStringLiteral("app:") + app);
            finger.move(slicePoint(pie, QStringLiteral("Open")));
            interrupt(QPoint(640, 400));
            QVERIFY(!pie->property("held").toBool());
            if (!lost) {
                finger.liftBoth();
            }
            QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("app:") + app);
            QMetaObject::invokeMethod(pie, "dismiss");
        }
        QCOMPARE(m_view->property("zoomScale").toDouble(), zoom);
        QCOMPARE(tray->property("lastEvent").toString(), QString());
        QCOMPARE(activated.size() + trayActivated.size() + clicked.size() + history.size(), 0);
        // And a finger works after both.
        finger.tap(recall);
        QCOMPARE(clicked.size(), 1);
        // The bead, dragged: back where it was, and still folded.
        QMetaObject::invokeMethod(m_controller, "setWindows",
                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 800}, true)}));
        QTRY_COMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
        const QPoint bead = m_view->property("clockRect").toRectF().center().toPoint();
        finger.press(bead);
        finger.move(QPoint(300, 400));
        QCOMPARE(m_view->property("dragging").toString(), QStringLiteral("bead"));
        finger.second(QPoint(600, 400));
        finger.liftBoth();
        QCOMPARE(m_view->property("dragging").toString(), QString());
        QTRY_COMPARE(m_view->property("clockRect").toRectF().center().toPoint(), bead);
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
        finger.tap(bead);
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("open-bead"));
    }

    // A pinch over an open pie is still the pie's, with the first finger on
    // its slices (rule 1.15).
    void aPinchOverAnOpenPieStaysThePies()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        const auto reset = qScopeGuard([&] { QMetaObject::invokeMethod(m_view, "resetZooms"); });
        const double zoom = m_view->property("zoomScale").toDouble();
        const auto radius = [&] { return pie->property("levels").toList().first().toMap().value(QStringLiteral("radius")).toDouble(); };
        Finger finger(w);
        finger.tap(m_view->property("clockRect").toRectF().center().toPoint());
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("home"));
        const double before = radius();
        const QPoint middle(640, 660);
        finger.press(middle - QPoint(40, 0));
        finger.second(middle + QPoint(40, 0));
        finger.pinch(middle - QPoint(70, 0), middle + QPoint(70, 0));
        finger.liftBoth();
        QTRY_VERIFY(radius() > before * 1.2);
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("home"));
        QCOMPARE(m_view->property("zoomScale").toDouble(), zoom);
        QMetaObject::invokeMethod(pie, "dismiss");
    }

    // The parts follow each other along the edge with no overlap, for every
    // face, after every way of getting anywhere (the maintainer, 2026-12-16:
    // the wide clock lay over the notification and overview buttons after a
    // move from a side edge to a corner of the bottom edge). The clock's part
    // is the clock, and the footprint is all the parts together.
    void partsFollowEachOther()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        const QStringList faces{QStringLiteral("minimal"), QStringLiteral("classic"), QStringLiteral("detailed"),
                                QStringLiteral("digital"), QStringLiteral("wide-digital")};
        const QStringList places{QStringLiteral("right-top"), QStringLiteral("bottom-left"), QStringLiteral("left-bottom"), QStringLiteral("top-right"),
                                 QStringLiteral("right-bottom"), QStringLiteral("top-left"), QStringLiteral("left-top"), QStringLiteral("bottom-right"),
                                 QStringLiteral("bottom-center"), QStringLiteral("top-center")};
        QStringList bad;
        int checked = 0;
        const auto check = [&](const QString &where) {
            ++checked;
            const QRectF fp = m_controller->property("footprint").toRectF();
            const QRectF clock = m_view->property("clockRect").toRectF();
            const bool side = m_controller->property("vertical").toBool();
            const auto from = [&](const QRectF &q) { return side ? q.top() : q.left(); };
            const auto to = [&](const QRectF &q) { return side ? q.bottom() : q.right(); };
            const auto near = [](qreal a, qreal b) { return std::abs(a - b) < 0.01; };
            if (m_controller->property("presence").toString() == u"bead") {
                if (!near(fp.width(), clock.width()) || !near(fp.height(), clock.height()) || !near(fp.x(), clock.x()) || !near(fp.y(), clock.y())) {
                    bad << where + QStringLiteral(": the bead is not its footprint");
                }
                return;
            }
            qreal at = from(fp);
            const QVariant segments = m_view->property("segments");
            const QVariantList list = segments.canConvert<QJSValue>() ? segments.value<QJSValue>().toVariant().toList() : segments.toList();
            QVERIFY(list.size() >= 4);
            for (const QVariant &v : list) {
                const QString name = v.toMap().value(QStringLiteral("name")).toString();
                const qreal len = v.toMap().value(QStringLiteral("len")).toDouble();
                QRectF drawn;
                if (name == u"clock") drawn = clock;
                else if (name == u"recall") drawn = m_view->property("recallRect").toRectF();
                else if (name == u"overview") drawn = m_view->property("overviewRect").toRectF();
                else if (len > 0) drawn = m_view->property(name == u"before" ? "beforeBandRect" : "afterBandRect").toRectF();
                if (len > 0 && (!near(from(drawn), at) || !near(to(drawn), at + len))) {
                    bad << QStringLiteral("%1: %2 is at %3 to %4, its part at %5 to %6").arg(where, name).arg(from(drawn)).arg(to(drawn)).arg(at).arg(at + len);
                }
                at += len;
            }
            if (!near(at, to(fp))) {
                bad << QStringLiteral("%1: the parts end at %2, the footprint at %3").arg(where).arg(at).arg(to(fp));
            }
            const QPointF c = m_controller->property("clock").toPointF();
            if (!near(c.x(), clock.center().x()) || !near(c.y(), clock.center().y())) {
                bad << where + QStringLiteral(": the clock is not where the core has it");
            }
            if (fp.left() < 0 || fp.top() < 0 || fp.right() > 1280 || fp.bottom() > 800) {
                bad << where + QStringLiteral(": off the screen");
            }
        };
        const auto place = [&](const QString &p) { m_controller->setProperty("defaultPlacement", p); };
        // Every placement to every other, for every face, set as the host's
        // D-Bus and the Move reel do.
        for (const QString &face : faces) {
            m_view->setProperty("face", face);
            for (const QString &a : places) {
                for (const QString &b : places) {
                    if (a == b) {
                        continue;
                    }
                    place(a);
                    place(b);
                    QCOMPARE(m_controller->property("placement").toString(), b);
                    check(face + QStringLiteral(": ") + a + QStringLiteral(" to ") + b);
                }
            }
        }
        // Another face, a zoom, an icon more, and into the bead and back (also
        // opened there), at every placement.
        const QVariantList full{window(QStringLiteral("editor"), {0, 0, 1280, 800}, true)};
        for (const QString &p : places) {
            place(p);
            for (const QString &face : faces + faces) {
                m_view->setProperty("face", face);
                check(p + QStringLiteral(", face ") + face);
                m_view->setProperty("zoom", 1.5);
                check(p + QStringLiteral(", zoomed, ") + face);
                m_view->setProperty("zoom", 1.0);
                m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume"), QStringLiteral("battery")});
                check(p + QStringLiteral(", an icon more, ") + face);
                m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume")});
                QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, full));
                QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
                check(p + QStringLiteral(", bead, ") + face);
                QMetaObject::invokeMethod(m_controller, "moveBead", Q_ARG(qreal, p.contains(u"left") ? 2.0 : 1278.0), Q_ARG(qreal, 300.0));
                check(p + QStringLiteral(", bead on a side edge, ") + face);
                QMetaObject::invokeMethod(m_controller, "openBead");
                QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("open-bead"));
                check(p + QStringLiteral(", opened there, ") + face);
                QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{}));
                check(p + QStringLiteral(", back, ") + face);
            }
        }
        // While its own pie is open it holds still, and a face chosen there
        // still gets its room.
        for (const QString &p : {QStringLiteral("bottom-left"), QStringLiteral("bottom-right"), QStringLiteral("right-top"), QStringLiteral("bottom-center")}) {
            place(p);
            m_controller->setProperty("held", true);
            for (const QString &face : faces + faces) {
                m_view->setProperty("face", face);
                check(p + QStringLiteral(", pie open, face ") + face);
            }
            m_controller->setProperty("held", false);
            check(p + QStringLiteral(", pie closed"));
        }
        const auto report = [&] {
            return QStringLiteral("%1 wrong in %2 places\n").arg(bad.size()).arg(checked) + bad.mid(0, 40).join(u'\n');
        };
        QVERIFY2(bad.isEmpty(), qPrintable(report()));
        // Dragged there by hand: held still, carried, let go (rule 4.15).
        m_view->setProperty("holdMs", 20);
        for (const QString &face : {QStringLiteral("wide-digital"), QStringLiteral("classic")}) {
            m_view->setProperty("face", face);
            for (const auto &[a, b] : {std::pair{"right-top", "bottom-left"}, {"bottom-left", "right-top"}, {"left-bottom", "top-right"}, {"top-right", "left-bottom"},
                                       {"right-bottom", "top-left"}, {"left-top", "bottom-right"}, {"bottom-right", "left-top"}, {"right-top", "bottom-center"}}) {
                place(QString::fromLatin1(a));
                QVERIFY(QQuickTest::qWaitForPolish(w));
                QRectF target;
                QMetaObject::invokeMethod(m_controller, "footprintAt", Q_RETURN_ARG(QRectF, target), Q_ARG(QString, QString::fromLatin1(b)));
                const QString to = QString::fromLatin1(b);
                const QPoint from = m_view->property("clockRect").toRectF().center().toPoint();
                // Just inside the corner, nearer the target's own edge.
                QPointF drop = target.center();
                if (to.startsWith(u"left") || to.startsWith(u"right")) {
                    drop.setY(to.endsWith(u"top") ? 34 : 766);
                } else if (!to.endsWith(u"center")) {
                    drop.setX(to.endsWith(u"left") ? 34 : 1246);
                }
                QTest::mousePress(w, Qt::LeftButton, {}, from);
                QTRY_COMPARE(m_view->property("dragging").toString(), QStringLiteral("timepiece"));
                for (int i = 1; i <= 6; ++i) {
                    QTest::mouseMove(w, (QPointF(from) + (drop - QPointF(from)) * i / 6).toPoint());
                }
                QTest::mouseRelease(w, Qt::LeftButton, {}, drop.toPoint());
                QVERIFY(m_controller->property("placement").toString() != QString::fromLatin1(a));
                check(face + QStringLiteral(", dragged ") + QString::fromLatin1(a) + QStringLiteral(" to ") + m_controller->property("placement").toString());
            }
        }
        m_view->setProperty("holdMs", 600);
        place(QStringLiteral("bottom-center"));
        QVERIFY2(bad.isEmpty(), qPrintable(report()));
        QVERIFY(checked > 1000);
    }

    // Rule 4.3: every face draws and keeps the amber aim hand or pointer.
    void fiveFaces()
    {
        for (const QString &face : {QStringLiteral("minimal"), QStringLiteral("classic"), QStringLiteral("detailed"),
                                    QStringLiteral("digital"), QStringLiteral("wide-digital")}) {
            m_view->setProperty("face", face);
            QQuickItem *clock = m_view->findChild<QQuickItem *>(QStringLiteral("clock"));
            QVERIFY(clock);
            QQuickItem *hand = clock->findChild<QQuickItem *>(QStringLiteral("minuteHand"));
            QVERIFY2(hand, qPrintable(face));
            // Analog faces always show the amber hand; the digital ones show
            // the minutes as an arc that folds into the pointer on press.
            const bool analog = face == QStringLiteral("minimal") || face == QStringLiteral("classic") || face == QStringLiteral("detailed");
            QCOMPARE(hand->isVisible(), analog);
            QVERIFY(hand->height() > 10);
            if (const QByteArray out = qgetenv("TICKTOCK_TIMEPIECE_SNAPSHOT"); !out.isEmpty()) {
                auto *w = qobject_cast<QQuickWindow *>(m_root.data());
                QTest::qWait(30);
                const QRectF r = m_view->property("clockRect").toRectF().adjusted(-4, -4, 4, 4);
                QVERIFY(w->grabWindow().copy(r.toRect()).scaled(int(r.width() * 3), int(r.height() * 3)).save(
                    QString::fromLocal8Bit(out) + QStringLiteral("-face-") + face + QStringLiteral(".png")));
            }
        }
    }

    // Each face's bead is its own (the maintainer, 2026-12-16), and the wide
    // digital face is a capsule along every edge: 104 by 44 with its long
    // side along the edge, and as the bead 33 across (rule 4.22's 75 %) and
    // as long as its time needs. A face chosen while folded changes the bead
    // at once.
    void beadFollowsTheFace()
    {
        QQuickItem *face = findItem(m_view, QStringLiteral("clockFace"));
        QVERIFY(face);
        // In the clock's own size: 44 here is clockSize, whatever the screen's.
        const qreal unit = m_view->property("clockSize").toDouble() / 44;
        const auto is = [&](qreal width, qreal height) {
            const QSizeF s = m_view->property("clockRect").toRectF().size() / unit;
            if (std::abs(s.width() - width) < 0.01 && std::abs(s.height() - height) < 0.01) {
                return true;
            }
            qWarning() << "the clock is" << s << "for" << width << height;
            return false;
        };
        m_view->setProperty("face", QStringLiteral("wide-digital"));
        for (const QString place : {QStringLiteral("bottom-center"), QStringLiteral("top-left"), QStringLiteral("left-top"),
                                    QStringLiteral("left-bottom"), QStringLiteral("right-top"), QStringLiteral("right-bottom")}) {
            m_controller->setProperty("defaultPlacement", place);
            const bool side = place.startsWith(u"left") || place.startsWith(u"right");
            QVERIFY(side ? is(44, 104) : is(104, 44));
            QVERIFY(m_controller->property("footprint").toRectF().contains(m_view->property("clockRect").toRectF()));
        }
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
        QMetaObject::invokeMethod(m_controller, "setWindows",
                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 800}, true)}));
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
        // As long as the widest time of the day needs: shorter than 75 % of
        // the clock (78), long enough to stand its time up, and the same
        // whatever the time.
        const qreal length = m_view->property("beadLength").toDouble() / unit;
        QVERIFY2(length >= 57 && length < 70, qPrintable(QString::number(length)));
        for (const QTime t : {QTime(1, 11), QTime(0, 0), QTime(20, 48), QTime(23, 59)}) {
            m_view->setProperty("nowOverride", QDateTime(QDate(2026, 12, 16), t));
            QCOMPARE(m_view->property("beadLength").toDouble() / unit, length);
            QVERIFY(is(length, 33));
        }
        for (const QPointF to : {QPointF(640, 790), QPointF(1275, 300), QPointF(640, 5), QPointF(5, 400)}) {
            QMetaObject::invokeMethod(m_controller, "moveBead", Q_ARG(qreal, to.x()), Q_ARG(qreal, to.y()));
            const bool side = to.y() == 300 || to.y() == 400;
            QVERIFY(side ? is(33, length) : is(length, 33));
            const QRectF r = m_view->property("clockRect").toRectF();
            QCOMPARE(m_controller->property("footprint").toRectF(), r);
            QCOMPARE(m_view->property("inputRegion").toRectF(), r);
            for (const QString other : {QStringLiteral("minimal"), QStringLiteral("classic"), QStringLiteral("detailed"), QStringLiteral("digital")}) {
                m_view->setProperty("face", other);
                QVERIFY(is(33, 33));
                QCOMPARE(face->property("face").toString(), other);
                QVERIFY(face->property("compact").toBool());
                QCOMPARE(m_view->property("clockRect").toRectF().center(), r.center());
            }
            m_view->setProperty("face", QStringLiteral("wide-digital"));
            QTRY_COMPARE(m_view->property("drawnClockRect").toRectF(), r);
        }
    }

    // Every text of every face lies inside its plate with a margin (the
    // maintainer's report of 2026-12-16: the wide face cut off on a side
    // edge): on the bottom and both side edges, placed and as the bead, at
    // the usual, the smallest and the largest zoom, for the widest times,
    // dates and day names. Measured by the glyphs' ink (their outlines,
    // inkOf), against the disc or the capsule; in the digital faces against
    // the amber arc's inside. Also run at a ratio of 1.25 (CMakeLists.txt).
    void textInsideThePlate()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQuickItem *face = findItem(m_view, QStringLiteral("clockFace"));
        QVERIFY(face);
        // The widest short day names of every language Qt knows.
        QFont bold;
        bold.setBold(true);
        bold.setPixelSize(100);
        const QFontMetricsF metrics(bold);
        struct Day { QLocale locale; int day; qreal width; };
        std::vector<Day> days;
        for (const QLocale &l : QLocale::matchingLocales(QLocale::AnyLanguage, QLocale::AnyScript, QLocale::AnyTerritory)) {
            for (int d = 1; d <= 7; ++d) {
                days.push_back({l, d, metrics.horizontalAdvance(l.dayName(d, QLocale::ShortFormat).toUpper())});
            }
        }
        std::sort(days.begin(), days.end(), [](const Day &a, const Day &b) { return a.width > b.width; });
        QVERIFY(days.size() > 100);
        qInfo() << "widest day:" << days.front().locale.name() << days.front().locale.dayName(days.front().day, QLocale::ShortFormat);
        struct Now { QLocale locale; QDateTime time; QString choice = QStringLiteral("24"); bool says = false; };
        QList<Now> times;
        for (const Day &d : {days.front(), Day{QLocale(QLocale::English), 3, 0}, Day{QLocale(QLocale::German), 7, 0}}) {
            QDate date(2026, 12, 20); // a Sunday, two digits
            date = date.addDays(d.day % 7);
            for (const QTime t : {QTime(0, 0), QTime(4, 44), QTime(20, 8), QTime(23, 59)}) {
                times.append({d.locale, QDateTime(date, t)});
            }
        }
        // And with 12 hours: AM or PM in the region's words, beside the
        // widest times; also beside the widest day, before the time
        // (Korean), as long as they get ("e paradites" in Albanian, and past
        // what can be shown in Kangri and Nepali).
        struct Half { QLocale locale; bool says; };
        for (const Half &half : {Half{QLocale(QLocale::English, QLocale::UnitedStates), true}, Half{QLocale(QLocale::Spanish, QLocale::Mexico), true},
                                 Half{QLocale(QLocale::Korean), true}, Half{QLocale(QLocale::Albanian), false}, Half{QLocale(QLocale::Nepali, QLocale::India), false},
                                 Half{days.front().locale, false}}) {
            for (const QTime t : {QTime(0, 58), QTime(9, 5), QTime(22, 8)}) {
                times.append({half.locale, QDateTime(QDate(2026, 12, 16), t), QStringLiteral("12"), half.says});
            }
        }
        const std::function<void(QQuickItem *, QList<QQuickItem *> &)> texts = [&](QQuickItem *item, QList<QQuickItem *> &out) {
            if (!item->isVisible() || item->opacity() == 0) {
                return;
            }
            if (item->inherits("QQuickText") && !item->property("text").toString().isEmpty()) {
                out.append(item);
            }
            for (QQuickItem *child : item->childItems()) {
                texts(child, out);
            }
        };
        const qreal minZoom = m_view->property("minZoom").toDouble(), maxZoom = m_view->property("maxZoom").toDouble();
        QStringList bad;
        int seen = 0;
        for (const QString name : {QStringLiteral("minimal"), QStringLiteral("classic"), QStringLiteral("detailed"),
                                   QStringLiteral("digital"), QStringLiteral("wide-digital")}) {
            m_view->setProperty("face", name);
            for (const QString place : {QStringLiteral("bottom-center"), QStringLiteral("left-bottom"), QStringLiteral("right-top")}) {
                for (const bool bead : {false, true}) {
                    QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{}));
                    m_controller->setProperty("defaultPlacement", place);
                    if (bead) {
                        QMetaObject::invokeMethod(m_controller, "setWindows",
                                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 800}, true)}));
                        const QPointF to = place.startsWith(u"left") ? QPointF(2, 400) : place.startsWith(u"right") ? QPointF(1278, 400) : QPointF(640, 798);
                        QMetaObject::invokeMethod(m_controller, "moveBead", Q_ARG(qreal, to.x()), Q_ARG(qreal, to.y()));
                    }
                    for (const qreal zoom : {1.0, 1.24, minZoom, maxZoom}) {
                        m_view->setProperty("zoom", zoom);
                        QTRY_COMPARE(m_view->property("drawnClockRect").toRectF(), m_view->property("clockRect").toRectF());
                        const QString where = QStringLiteral("%1 %2 %3 zoom %4").arg(name, place, bead ? QStringLiteral("bead") : QStringLiteral("placed")).arg(zoom);
                        for (const Now &now : std::as_const(times)) {
                            m_view->setProperty("timeLocale", now.locale);
                            m_view->setProperty("hourChoice", now.choice);
                            m_view->setProperty("nowOverride", now.time);
                            QVERIFY(QQuickTest::qWaitForPolish(w));
                            const qreal thick = std::min(face->width(), face->height()), unit = thick / 44;
                            // The plate's outline, moved in by a margin.
                            qreal margin = (name == u"wide-digital" ? 2.5 : 1) * unit;
                            if (name == u"digital") {
                                margin = face->property("arcInset").toDouble() + face->property("arcWidth").toDouble() / 2; // clear of the arc
                            }
                            const qreal rad = thick / 2;
                            QList<QQuickItem *> found;
                            texts(face, found);
                            QList<QRectF> inks;
                            for (QQuickItem *t : std::as_const(found)) {
                                ++seen;
                                const QString text = t->property("text").toString();
                                const QRectF ink = t->mapRectToItem(face, inkOf(t));
                                for (const QPointF p : {ink.topLeft(), ink.topRight(), ink.bottomLeft(), ink.bottomRight()}) {
                                    const QPointF core(qBound(rad, p.x(), face->width() - rad), qBound(rad, p.y(), face->height() - rad));
                                    if (QLineF(p, core).length() > rad - margin) {
                                        bad << QStringLiteral("%1: \"%2\" %3 past the plate's margin").arg(where, text).arg(QLineF(p, core).length() - rad + margin, 0, 'f', 1);
                                        break;
                                    }
                                }
                                for (const QRectF &other : std::as_const(inks)) {
                                    if (name.endsWith(u"digital") && other.intersects(ink)) {
                                        bad << QStringLiteral("%1: \"%2\" over another text").arg(where, text);
                                    }
                                }
                                inks.append(ink);
                            }
                            // The day really is in that language.
                            if (name == u"wide-digital" && !bead) {
                                const QString day = now.locale.dayName(now.time.date().dayOfWeek(), QLocale::ShortFormat).toUpper();
                                if (std::none_of(found.cbegin(), found.cend(), [&](QQuickItem *t) { return t->property("text").toString() == day; })) {
                                    bad << QStringLiteral("%1: no \"%2\"").arg(where, day);
                                }
                            }
                            // AM or PM where there is room, never in the bead
                            // and never with 24 hours.
                            if (name.endsWith(u"digital")) {
                                const QString word = now.choice == u"24" ? QString() : now.time.time().hour() < 12 ? now.locale.amText() : now.locale.pmText();
                                const bool there = std::any_of(found.cbegin(), found.cend(), [](QQuickItem *t) { return t->objectName().endsWith(u"Period"); });
                                const bool itsWord = std::any_of(found.cbegin(), found.cend(), [&](QQuickItem *t) { return t->property("text").toString() == word; });
                                const bool small = thick < 30; // too small to read
                                if (there && (bead || word.isEmpty() || !itsWord)) {
                                    bad << QStringLiteral("%1: AM or PM where it should not be").arg(where);
                                } else if (!there && !bead && !small && now.says) {
                                    bad << QStringLiteral("%1: no \"%2\"").arg(where, word);
                                }
                            }
                            if (name.endsWith(u"digital") && found.isEmpty()) {
                                bad << where + QStringLiteral(": no text at all");
                            }
                        }
                    }
                    m_view->setProperty("zoom", 1.0);
                }
            }
        }
        bad.removeDuplicates();
        QVERIFY2(bad.isEmpty(), qPrintable(QString::number(bad.size()) + QStringLiteral(" at ratio ") + QString::number(w->effectiveDevicePixelRatio()) + u'\n' + bad.mid(0, 40).join(u'\n')));
        QVERIFY(seen > 500);
    }

    // The time as Plasma writes it (the maintainer, 2026-12-16): the region's
    // 12 or 24 hours, unless Plasma's digital clock has a choice of its own.
    void timeFormat_data()
    {
        QTest::addColumn<QLocale>("locale");
        QTest::addColumn<QString>("choice");
        QTest::addColumn<QString>("nine");
        QTest::addColumn<QString>("midnight");
        QTest::addColumn<QString>("noon");
        const QString region = QStringLiteral("region"), twelve = QStringLiteral("12"), full = QStringLiteral("24");
        const QLocale us(QLocale::English, QLocale::UnitedStates), german(QLocale::German);
        QTest::newRow("us") << us << region << "9:05 AM" << "12:58 AM" << "12:58 PM";
        QTest::newRow("us, 24 chosen") << us << full << "09:05" << "00:58" << "12:58";
        QTest::newRow("german") << german << region << "09:05" << "00:58" << "12:58";
        QTest::newRow("german, 12 chosen") << german << twelve << "9:05 AM" << "12:58 AM" << "12:58 PM";
        QTest::newRow("canadian french") << QLocale(QLocale::French, QLocale::Canada) << region << "09:05" << "00:58" << "12:58"; // its format is "HH 'h' mm"
        const QLocale korean(QLocale::Korean);
        QTest::newRow("korean") << korean << region << korean.amText() + QStringLiteral(" 9:05") << korean.amText() + QStringLiteral(" 12:58") << korean.pmText() + QStringLiteral(" 12:58");
        QTest::newRow("c") << QLocale::c() << region << "09:05" << "00:58" << "12:58";
    }
    void timeFormat()
    {
        QFETCH(QLocale, locale);
        QFETCH(QString, choice);
        QFETCH(QString, nine);
        QFETCH(QString, midnight);
        QFETCH(QString, noon);
        m_view->setProperty("timeLocale", locale);
        m_view->setProperty("hourChoice", choice);
        m_view->setProperty("face", QStringLiteral("wide-digital"));
        QQuickItem *face = findItem(m_view, QStringLiteral("clockFace"));
        const bool twelve = nine.contains(QStringLiteral("9:05")) && !nine.contains(QStringLiteral("09:05"));
        QObject *format = m_view->property("timeFormat").value<QObject *>();
        QVERIFY(format);
        const auto call = [&](const char *function, const QString &arg) {
            QVariant out;
            QMetaObject::invokeMethod(format, function, Q_RETURN_ARG(QVariant, out), Q_ARG(QVariant, arg));
            return out.toString();
        };
        const double length = m_view->property("beadLength").toDouble();
        for (const auto &[at, text] : {std::pair{QTime(9, 5), nine}, {QTime(0, 58), midnight}, {QTime(12, 58), noon}}) {
            m_view->setProperty("nowOverride", QDateTime(QDate(2026, 12, 16), at));
            // What the screen reader says, and the digits on the face.
            QCOMPARE(m_view->property("timeText").toString(), text);
            const QString digits = face->property("timeText").toString();
            QVERIFY2(text.contains(digits) && !digits.contains(u' '), qPrintable(digits));
            QCOMPARE(face->property("periodText").toString().isEmpty(), !twelve);
            QCOMPARE(m_view->property("beadLength").toDouble(), length); // steady
            QAccessibleInterface *a = QAccessible::queryAccessibleInterface(findItem(m_view, QStringLiteral("clock")));
            QVERIFY(a);
            QCOMPARE(a->text(QAccessible::Description), text);
            // A stored schedule time, there and back.
            const QString stored = at.toString(QStringLiteral("HH:mm"));
            QCOMPARE(call("fromStored", stored), text);
            QCOMPARE(call("toStored", text), stored);
        }
        // Typed in other ways, whatever the region.
        QCOMPARE(call("toStored", QStringLiteral("9 pm")), QStringLiteral("21:00"));
        QCOMPARE(call("toStored", QStringLiteral("12am")), QStringLiteral("00:00"));
        QCOMPARE(call("toStored", QStringLiteral("12:30 P.M.")), QStringLiteral("12:30"));
        QCOMPARE(call("toStored", QStringLiteral("21:05")), QStringLiteral("21:05"));
        for (const char *no : {"", "pm", "9", "13:00 pm", "0:10 am", "9:75 am", "24:01", "9:05 xm", "9:5 am"}) {
            QCOMPARE(call("toStored", QString::fromLatin1(no)), QString());
        }
    }

    // The detailed face drew for nearly half of every second (2026-12-16):
    // its minute hand swung 0.1 degrees each second. It steps there now, and
    // swings as before for the aim and for a whole minute. The seconds are
    // kept only while the second hand can be seen.
    void secondsCostOneStep()
    {
        QQuickItem *face = findItem(m_view, QStringLiteral("clockFace"));
        QVERIFY(face);
        m_view->setProperty("ownTimer", false);
        m_view->setProperty("motionScale", 1.0);
        m_view->setProperty("face", QStringLiteral("detailed"));
        const auto at = [&](int minute, int second) { m_view->setProperty("nowOverride", QDateTime(QDate(2026, 12, 16), QTime(10, minute, second))); };
        const auto angle = [&] { return face->property("handAngle").toDouble(); };
        at(10, 0);
        QTRY_COMPARE(angle(), 60.0);
        at(10, 1);
        QCOMPARE(angle(), 60.1);
        at(10, 2);
        QCOMPARE(angle(), 60.2);
        at(20, 0);
        QVERIFY(angle() < 120); // on its way
        QTRY_COMPARE(angle(), 120.0);

        const auto seen = [&] { return m_view->property("secondsSeen").toBool(); };
        QVERIFY(seen());
        m_view->setProperty("exposed", false);
        QVERIFY(!seen());
        m_view->setProperty("exposed", true);
        QVERIFY(seen());
        m_view->setProperty("face", QStringLiteral("classic"));
        QVERIFY(!seen());
        m_view->setProperty("face", QStringLiteral("detailed"));
        QVariantMap full = window(QStringLiteral("video"), {0, 0, 1280, 800}, false);
        full[QStringLiteral("fullscreen")] = true;
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{full}));
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("behind"));
        QVERIFY(!seen());
    }

    // What is wrong with the clock in the frame drawn now: its outline, its
    // plate and everything on the plate must agree (the maintainer,
    // 2026-12-16: "All animations need to adapt to the selected clock face").
    QStringList frameProblems(QQuickItem *clock, QQuickItem *face, QQuickItem *plate)
    {
        QStringList bad;
        const auto near = [](qreal a, qreal b) { return std::abs(a - b) < 0.02; };
        const QRectF drawn = m_view->property("drawnClockRect").toRectF();
        if (!near(drawn.width(), clock->width()) || !near(drawn.height(), clock->height()) || !near(plate->width(), clock->width())
            || !near(plate->height(), clock->height())) {
            bad << QStringLiteral("the plate is not the outline");
        }
        const qreal rad = std::min(plate->width(), plate->height()) / 2;
        if (!near(plate->property("radius").toDouble(), rad)) {
            bad << QStringLiteral("the plate's ends are not round");
        }
        const auto inside = [&](const QPointF &p, qreal margin) {
            const QPointF core(qBound(rad, p.x(), plate->width() - rad), qBound(rad, p.y(), plate->height() - rad));
            return QLineF(p, core).length() <= rad - margin;
        };
        QList<std::pair<QString, QRectF>> inks;
        const std::function<void(QQuickItem *, qreal)> walk = [&](QQuickItem *item, qreal opacity) {
            opacity *= item->opacity();
            if (!item->isVisible() || opacity < 0.03 || item == plate) {
                return;
            }
            if (item->inherits("QQuickText") && !item->property("text").toString().isEmpty()) {
                const QString text = item->property("text").toString();
                const QRectF ink = inkOf(item);
                for (const QPointF p : {ink.topLeft(), ink.topRight(), ink.bottomLeft(), ink.bottomRight()}) {
                    if (!inside(item->mapToItem(plate, p), 0.5)) {
                        bad << QStringLiteral("\"%1\" leaves the plate").arg(text);
                        break;
                    }
                }
                const QRectF at = item->mapRectToItem(face, ink);
                for (const auto &[other, r] : std::as_const(inks)) {
                    if (r.adjusted(0.5, 0.5, -0.5, -0.5).intersects(at)) {
                        bad << QStringLiteral("\"%1\" lies over \"%2\"").arg(text, other);
                    }
                }
                inks.append({text, at});
            } else if (item->objectName() == u"minutesBar" || item->objectName() == u"aimPointer") {
                for (const QPointF p : {QPointF(0, 0), QPointF(item->width(), 0), QPointF(0, item->height()), QPointF(item->width(), item->height())}) {
                    if (!inside(item->mapToItem(plate, p), 0)) {
                        bad << item->objectName() + QStringLiteral(" leaves the plate");
                        break;
                    }
                }
            }
            for (QQuickItem *child : item->childItems()) {
                walk(child, opacity);
            }
        };
        walk(face, 1);
        return bad;
    }

    // Every change of the clock's shape or look, frame by frame, for the five
    // faces on the bottom and the right edge: the fold into the bead, opening
    // it, its refold, back home, the bead settling onto another edge, one face
    // becoming another (placed and folded), and the press and the release of
    // the home pie. The outline goes from the one shape to the other without
    // a jump, and nothing leaves the plate on the way.
    void shapesMoveTogether()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QQuickItem *clock = findItem(m_view, QStringLiteral("clock"));
        QQuickItem *face = findItem(m_view, QStringLiteral("clockFace"));
        QQuickItem *plate = findItem(m_view, QStringLiteral("plate"));
        QVERIFY(clock && face && plate);
        m_view->setProperty("nowOverride", QDateTime(QDate(2026, 11, 28), QTime(20, 48, 17)));
        m_controller->setProperty("rebeadDelay", 60);
        auto restore = qScopeGuard([&] {
            m_controller->setProperty("rebeadDelay", 6000);
            m_view->setProperty("motionScale", 0.0);
        });
        const QStringList faces{QStringLiteral("minimal"), QStringLiteral("classic"), QStringLiteral("detailed"),
                                QStringLiteral("digital"), QStringLiteral("wide-digital")};
        QStringList bad;
        int frames = 0;
        const auto settled = [&] {
            return !m_view->property("morphing").toBool() && !m_view->property("turning").toBool()
                && m_view->property("drawnClockRect").toRectF() == m_view->property("clockRect").toRectF();
        };
        // Runs `change` and looks at each frame until it has settled (and at
        // least `least` ms). `shape`: the outline must be seen on its way.
        const auto watch = [&](const QString &what, bool shape, int least, const std::function<void()> &change) {
            const QSizeF from = m_view->property("drawnClockRect").toRectF().size();
            QElapsedTimer look;
            look.start();
            change();
            QElapsedTimer timer;
            timer.start();
            int between = 0;
            qreal jump = 0;
            QSizeF last = from;
            QTest::qWait(1);
            qint64 unseen = look.restart();
            const QSizeF to = m_view->property("clockRect").toRectF().size();
            while ((!settled() || timer.elapsed() < least) && timer.elapsed() < 5000) {
                const QSizeF now = m_view->property("drawnClockRect").toRectF().size();
                const qreal whole = std::hypot(to.width() - from.width(), to.height() - from.height());
                if (whole > 1) {
                    const qreal step = std::hypot(now.width() - last.width(), now.height() - last.height()) / whole;
                    jump = std::max(jump, step);
                    between += now != from && now != to;
                }
                last = now;
                for (const QString &p : frameProblems(clock, face, plate)) {
                    bad << what + QStringLiteral(" at %1 ms: ").arg(timer.elapsed()) + p;
                }
                ++frames;
                QTest::qWait(6);
                unseen = std::max(unseen, look.restart());
            }
            if (!settled()) {
                bad << what + QStringLiteral(": never settled");
            }
            for (const QString &p : frameProblems(clock, face, plate)) {
                bad << what + QStringLiteral(", settled: ") + p;
            }
            // On a busy machine this process can stand still for longer than a
            // whole fold (160 ms here), and the outline is then not seen on
            // its way. 40 ms is less than a fold needs for a step of 0.6.
            if (shape && unseen > 40) {
                qInfo().noquote() << what + QStringLiteral(": not looked at for %1 ms, the outline's steps are not judged").arg(unseen);
            } else if (shape && (between < 4 || jump > 0.6)) {
                bad << what + QStringLiteral(": the outline jumps (%1 frames between, the largest step %2)").arg(between).arg(jump);
            }
        };
        // Over a slice beside the clock, at another pixel each time: the pie's
        // input area (tick-tock-input) remembers where it last saw the
        // pointer, also from when the pie was last open, and takes a pointer
        // back at that very pixel for one that has not moved.
        int presses = 0;
        const auto aside = [&](const QPoint &c, const QString &at) {
            return c + (at.startsWith(u"right") ? QPoint(-120, 40) : QPoint(60, -120)) + QPoint(0, ++presses % 20);
        };
        // Covers every placement without being maximized: the bead stays on
        // the edge it is on.
        const QVariantList cover{window(QStringLiteral("big"), {0, 0, 1280, 799})};
        const auto windows = [&](const QVariantList &list) {
            QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, list));
        };
        for (const QString &place : {QStringLiteral("bottom-center"), QStringLiteral("right-top")}) {
            m_view->setProperty("motionScale", 0.0);
            m_controller->setProperty("defaultPlacement", place);
            QTRY_VERIFY(settled());
            m_view->setProperty("motionScale", 0.5);
            for (const QString &f : faces) {
                const QString here = f + QStringLiteral(", ") + place + QStringLiteral(": ");
                m_view->setProperty("face", f);
                QTest::qWait(60);
                QTRY_VERIFY(settled());
                watch(here + QStringLiteral("fold"), true, 0, [&] { windows(cover); });
                QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
                // The Timepiece pie from the bead (a right-click): its pointer
                // leaves from the bead's own arc or bar.
                watch(here + QStringLiteral("press on the bead"), false, 260, [&] {
                    const QPoint c = m_view->property("clockRect").toRectF().center().toPoint();
                    QTest::mouseMove(w, c);
                    QTest::mouseClick(w, Qt::RightButton, {}, c);
                    QVERIFY(pie->property("open").toBool());
                    QTest::mouseMove(w, aside(c, place));
                });
                watch(here + QStringLiteral("release on the bead"), false, 260, [&] { QMetaObject::invokeMethod(pie, "dismiss"); });
                watch(here + QStringLiteral("open the bead"), true, 0, [&] { QMetaObject::invokeMethod(m_controller, "openBead"); });
                // Left alone it folds back (here after 60 ms).
                QTRY_COMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
                watch(here + QStringLiteral("refold"), false, 0, [] {});
                watch(here + QStringLiteral("settle on the other edge"), f == u"wide-digital", 0, [&] {
                    const bool side = place.startsWith(u"right");
                    QMetaObject::invokeMethod(m_controller, "moveBead", Q_ARG(qreal, side ? 640.0 : 1278.0), Q_ARG(qreal, side ? 798.0 : 300.0));
                });
                watch(here + QStringLiteral("back home"), true, 0, [&] { windows({}); });
                QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("placed"));
                // The press: the minutes fold into the pointer, it swings to
                // a slice, and back on the release.
                QTest::qWait(60);
                QTRY_VERIFY(settled());
                QQuickItem *pointer = findItem(face, QStringLiteral("aimPointer"));
                QVERIFY(pointer);
                const bool digits = f.endsWith(u"digital");
                watch(here + QStringLiteral("press"), false, 260, [&] {
                    const QPoint c = m_view->property("clockRect").toRectF().center().toPoint();
                    QTest::mouseMove(w, c);
                    QTest::mouseClick(w, Qt::LeftButton, {}, c);
                    QVERIFY(pie->property("open").toBool());
                    QTest::mouseMove(w, aside(c, place));
                });
                QCOMPARE(pointer->isVisible(), digits);
                if (digits) {
                    // It stands on the outline, where the line from the
                    // centre to the aim crosses it.
                    const QPointF at = pointer->mapToItem(plate, QPointF(pointer->width() / 2, pointer->height() / 2));
                    const QPointF centre(plate->width() / 2, plate->height() / 2);
                    const double angle = std::fmod(std::atan2(at.x() - centre.x(), centre.y() - at.y()) * 180 / M_PI + 360, 360);
                    const double aim = clock->property("aimAngle").toDouble();
                    QVERIFY2(std::abs(std::remainder(angle - aim, 360)) < 1, qPrintable(here + QString::number(angle) + u' ' + QString::number(aim)));
                }
                watch(here + QStringLiteral("release"), false, 260, [&] { QMetaObject::invokeMethod(pie, "dismiss"); });
                QVERIFY(!pointer->isVisible());
            }
            // One face becomes another: placed, then as the bead.
            for (const bool bead : {false, true}) {
                windows(bead ? cover : QVariantList{});
                QTRY_VERIFY(settled());
                for (const QString &a : faces) {
                    for (const QString &b : faces) {
                        if (a == b) {
                            continue;
                        }
                        m_view->setProperty("motionScale", 0.0);
                        m_view->setProperty("face", a);
                        QTest::qWait(60);
                        QTRY_VERIFY(settled());
                        m_view->setProperty("motionScale", 0.5);
                        const bool shape = (a == u"wide-digital") != (b == u"wide-digital");
                        watch(place + (bead ? QStringLiteral(" bead, ") : QStringLiteral(", ")) + a + QStringLiteral(" to ") + b, shape, 0,
                              [&] { m_view->setProperty("face", b); });
                    }
                }
            }
            windows({});
        }
        m_view->setProperty("motionScale", 0.0);
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
        QVERIFY2(bad.isEmpty(), qPrintable(QStringLiteral("%1 problems in %2 frames\n").arg(bad.size()).arg(frames) + bad.mid(0, 60).join(u'\n')));
        QVERIFY(frames > 500);
    }

    // The hold's line runs round the clock's own outline (the maintainer,
    // 2026-12-16), the disc or the capsule, by length.
    void holdRingFollowsTheOutline()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QQuickItem *ring = findItem(w->contentItem(), QStringLiteral("holdRing"));
        QVERIFY(ring);
        for (const QString &face : {QStringLiteral("classic"), QStringLiteral("wide-digital")}) {
            m_view->setProperty("face", face);
            for (const QString &place : {QStringLiteral("bottom-center"), QStringLiteral("right-top")}) {
                m_controller->setProperty("defaultPlacement", place);
                const QRectF c = m_view->property("clockRect").toRectF();
                QTRY_COMPARE(ring->property("outline").toRectF(), c);
                const double r = std::min(c.width(), c.height()) / 2 + 3;
                QCOMPARE(ring->property("radius").toDouble(), r);
                QVERIFY(qAbs(ring->property("length").toDouble() - (2 * M_PI * r + 2 * qAbs(c.width() - c.height()))) < 0.01);
                const QRectF box(ring->x(), ring->y(), ring->width(), ring->height());
                QVERIFY(box.contains(c.adjusted(-4, -4, 4, 4)));
                QCOMPARE(box.center(), c.center());
            }
        }
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
    }

    // The wide clock's ends are the clock too, on every edge: a click there
    // opens the home pie, which stays open with nothing chosen, and the aim
    // hand keeps the time until the pointer leaves the capsule.
    void wideClockEndsAreTheClock()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        QSignalSpy activated(m_view, SIGNAL(activated(QString, QVariant, QString, QVariant)));
        QQuickItem *clock = m_view->findChild<QQuickItem *>(QStringLiteral("clock"));
        m_view->setProperty("face", QStringLiteral("wide-digital"));
        for (const QString place : {QStringLiteral("bottom-center"), QStringLiteral("right-top"), QStringLiteral("left-bottom")}) {
            m_controller->setProperty("defaultPlacement", place);
            QTRY_COMPARE(m_view->property("drawnClockRect").toRectF(), m_view->property("clockRect").toRectF());
            QVERIFY(QQuickTest::qWaitForPolish(w));
            const QRectF r = m_view->property("clockRect").toRectF();
            const bool side = r.height() > r.width();
            for (const int end : {-1, 1}) {
                const QPoint p = (r.center() + (side ? QPointF(0, end * 46) : QPointF(end * 46, 0))).toPoint();
                QTest::mouseMove(w, p);
                QTest::mouseClick(w, Qt::LeftButton, {}, p);
                QVERIFY2(pie->property("open").toBool(), qPrintable(place));
                QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("home"));
                QCOMPARE(activated.size(), 0);
                QTest::mouseMove(w, p + QPoint(side ? 1 : 0, side ? 0 : 1));
                QVERIFY2(!clock->property("aimsAtPointer").toBool(), qPrintable(place));
                // Off the capsule, into the fan.
                const QPoint out = place == u"bottom-center" ? QPoint(0, -120) : place == u"right-top" ? QPoint(-120, 0) : QPoint(120, 0);
                QTest::mouseMove(w, r.center().toPoint() + out);
                QVERIFY2(clock->property("aimsAtPointer").toBool(), qPrintable(place));
                QMetaObject::invokeMethod(pie, "dismiss");
                QTRY_VERIFY(!pie->property("open").toBool());
            }
        }
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
    }

    // The hands turn about their own middle at any size, antialiased.
    void handsPivotCentredWhenZoomed()
    {
        m_view->setProperty("face", QStringLiteral("detailed"));
        m_view->setProperty("zoom", 1.5);
        QQuickItem *clock = m_view->findChild<QQuickItem *>(QStringLiteral("clock"));
        QVERIFY(clock);
        for (const QString &name : {QStringLiteral("hourHand"), QStringLiteral("minuteHand"), QStringLiteral("secondHand")}) {
            QQuickItem *hand = clock->findChild<QQuickItem *>(name);
            QVERIFY2(hand, qPrintable(name));
            QVERIFY(hand->antialiasing());
            // The foot of the hand's middle line is the face's centre, at any angle.
            QTRY_VERIFY2(QLineF(hand->mapToItem(hand->parentItem(), QPointF(hand->width() / 2, hand->height())),
                                QPointF(hand->parentItem()->width() / 2, hand->parentItem()->height() / 2)).length() < 0.01,
                         qPrintable(name));
        }
    }

    // LW-40 (pie-engine#111): what a pie draws dimmed is recorded for the Pies
    // settings preview under the id System Settings knows it by, not its
    // menu's root id: the status menu (root "status") as timepiece-status,
    // the Timepiece pie (root "tray") as timepiece. The placeholder home menu
    // is never recorded, so it cannot replace the home pie's record. Every
    // id has a descriptor here, so a record under a wrong id would show.
    void dimsRecordedUnderThePieId()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *pie = m_view->property("pie").value<QObject *>();
        if (pie->metaObject()->indexOfProperty("pieId") < 0) {
            QSKIP("the pie engine predates pieId (pie-engine#111)");
        }
        // The test's own data and state folders (tests/CMakeLists.txt).
        const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        const QString stateFile = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/ticktockstaterc"_s;
        QVERIFY2(data.contains(u"renderer-data"_s) && stateFile.contains(u"renderer-state"_s), qPrintable(data + u' ' + stateFile));
        QVERIFY(QDir().mkpath(data + u"/tick-tock/pies"_s));
        for (const QString &id : {u"timepiece"_s, u"timepiece-status"_s, u"status"_s, u"tray"_s, u"home"_s}) {
            QFile descriptor(data + u"/tick-tock/pies/"_s + id + u".json"_s);
            QVERIFY(descriptor.open(QIODevice::WriteOnly));
            descriptor.write("{}");
        }
        QFile::remove(stateFile);
        const auto recorded = [&] {
            QFile file(stateFile);
            QStringList keys;
            if (file.open(QIODevice::ReadOnly)) {
                bool inGroup = false;
                for (const QByteArray &line : file.readAll().split('\n')) {
                    if (line.startsWith('[')) {
                        inGroup = line.trimmed() == "[DimmedSlices]";
                    } else if (inGroup && line.contains('=')) {
                        keys << QString::fromUtf8(line.left(line.indexOf('=')));
                    }
                }
            }
            keys.sort();
            return keys.join(u' ');
        };
        // The placeholder home menu first: a pie after it records again.
        QVERIFY(!m_view->property("home").value<QObject *>());
        for (const QString kind : {u"home"_s, u"status"_s, u"tray"_s}) {
            QVariant opened;
            QVERIFY(QMetaObject::invokeMethod(m_view, "openFan", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, kind), Q_ARG(QVariant, false),
                                              Q_ARG(QVariant, QVariant()), Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant())));
            QVERIFY2(opened.toBool(), qPrintable(kind));
            QTRY_VERIFY(pie->property("open").toBool());
            QCOMPARE(pie->property("recordDims").toBool(), kind != u"home"_s);
            QMetaObject::invokeMethod(pie, "dismiss");
            QTRY_VERIFY(!pie->property("open").toBool());
        }
        QTRY_COMPARE(recorded(), u"timepiece timepiece-status"_s);
        QTest::qWait(50);
        QCOMPARE(recorded(), u"timepiece timepiece-status"_s);
        // What the preview reads: the hide delay has no binding here, so the
        // Notifications ring dims it.
        QVariantMap dimmed;
        QVERIFY(QMetaObject::invokeMethod(pie, "dimmedSlices", Q_RETURN_ARG(QVariantMap, dimmed), Q_ARG(QString, u"timepiece"_s),
                                          Q_ARG(QStringList, QStringList{u"notifications"_s})));
        QVERIFY2(dimmed.contains(u"delay"_s), qPrintable(QStringList(dimmed.keys()).join(u' ')));
    }

    // After unlocking, The Timepiece arrives from where the lock screen had
    // the person's picture and the halves of the band (the maintainer,
    // 2026-12-20): the first picture is the lock screen's last, the last one
    // The Timepiece as it belongs, and in between the input region and what
    // the host publishes never move.
    void arrivesFromTheLockScreen_data()
    {
        QTest::addColumn<QString>("placement");
        QTest::addColumn<QString>("face");
        QTest::addColumn<bool>("bead");
        for (const char *p : {"bottom-center", "bottom-left", "bottom-right", "top-center", "top-right", "left-top", "left-bottom", "right-top", "right-bottom"}) {
            QTest::addRow("%s", p) << QString::fromLatin1(p) << u"classic"_s << false;
        }
        QTest::newRow("wide") << u"bottom-center"_s << u"wide-digital"_s << false;
        QTest::newRow("wide-upright") << u"left-bottom"_s << u"wide-digital"_s << false;
        QTest::newRow("bead") << u"bottom-center"_s << u"classic"_s << true;
        QTest::newRow("wide-bead") << u"right-top"_s << u"wide-digital"_s << true;
    }
    void arrivesFromTheLockScreen()
    {
        QFETCH(QString, placement);
        QFETCH(QString, face);
        QFETCH(bool, bead);
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        m_view->setProperty("nowOverride", QDateTime::fromString(u"2026-12-20T10:08:00"_s, Qt::ISODate));
        m_view->setProperty("alwaysShown", QStringList{u"volume"_s, u"network"_s, u"battery"_s});
        m_view->setProperty("face", face);
        m_controller->setProperty("defaultPlacement", placement);
        QTRY_COMPARE(m_controller->property("placement").toString(), placement);
        if (bead) {
            QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, {window(u"a"_s, QRectF(0, 0, 1280, 800), true)}));
            QTRY_COMPARE(m_controller->property("presence").toString(), u"bead"_s);
        }
        QTest::qWait(400); // whatever still settles: every time is 0 here
        m_view->setProperty("motionScale", 1.0);
        QTest::qWait(50);
        const QImage rest = w->grabWindow();
        const QRectF input = m_view->property("inputRegion").toRectF();
        const QRectF clockRect = m_view->property("clockRect").toRectF();

        const QRectF left(18, 739, 118, 36), right(1114, 739, 148, 36);
        QVERIFY(prepareArrival(left, right));
        QVERIFY(m_view->property("arriving").toBool());
        const auto half = [this](bool low) {
            QVariant r;
            QMetaObject::invokeMethod(m_view, "arrivalHalfRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, low));
            return r.toRectF();
        };
        QCOMPARE(m_view->property("arrivalDisc").toRectF(), QRectF(592, 300, 96, 96));
        QCOMPARE(half(true), left);
        QCOMPARE(half(false), right);
        // What is drawn is there too, and nothing of The Timepiece yet.
        auto *picture = findItem(m_view, u"arrivalPicture"_s);
        QVERIFY(picture && picture->isVisible());
        QCOMPARE(picture->mapRectToItem(m_view, picture->boundingRect()), QRectF(592, 300, 96, 96));
        const QImage first = w->grabWindow();
        for (const QPoint at : {QPoint(597, 348), QPoint(640, 330), left.center().toPoint(), right.center().toPoint()}) {
            QVERIFY2(first.pixelColor(at * first.devicePixelRatio()) != rest.pixelColor(at * first.devicePixelRatio()), qPrintable(u"%1,%2"_s.arg(at.x()).arg(at.y())));
        }
        const QPointF spot = clockRect.center();
        if (!QRectF(left).contains(spot) && !QRectF(right).contains(spot)) {
            QCOMPARE(first.pixelColor((spot * first.devicePixelRatio()).toPoint()), first.pixelColor(400, 200));
        }

        // On the way: on the screen, each part nearer its place all the time,
        // and only the drawing.
        double away = 1e9;
        for (double t = 0; t < 1; t += 0.05) {
            m_view->setProperty("arrivalT", t);
            const QRectF disc = m_view->property("arrivalDisc").toRectF();
            const double off = QLineF(disc.center(), spot).length();
            QVERIFY2(off <= away + 0.01, qPrintable(u"at %1: %2 after %3"_s.arg(t).arg(off).arg(away)));
            away = off;
            for (const QRectF &r : {disc, half(true), half(false)}) {
                QVERIFY2(QRectF(-1, -1, 1282, 802).contains(r), qPrintable(u"at %1"_s.arg(t)));
            }
            QCOMPARE(m_view->property("inputRegion").toRectF(), input);
            QCOMPARE(m_view->property("clockRect").toRectF(), clockRect);
            if (const QByteArray out = qgetenv("TICKTOCK_TIMEPIECE_SNAPSHOT"); !out.isEmpty()) {
                w->grabWindow().save(u"%1-arrival-%2-%3.png"_s.arg(QString::fromLocal8Bit(out), QString::fromLatin1(QTest::currentDataTag())).arg(qRound(t * 100), 3, 10, QLatin1Char('0')));
            }
        }
        QVERIFY(away < 0.1);
        // The end leaves nothing to jump: the last picture is The Timepiece's.
        m_view->setProperty("arrivalT", 0.9999);
        const auto unlike = [&rest](const QImage &image) {
            int n = 0;
            for (int y = 0; y < rest.height(); ++y) {
                for (int x = 0; x < rest.width(); ++x) {
                    const QColor a = rest.pixelColor(x, y), b = image.pixelColor(x, y);
                    n += std::abs(a.red() - b.red()) > 24 || std::abs(a.green() - b.green()) > 24 || std::abs(a.blue() - b.blue()) > 24;
                }
            }
            return n;
        };
        const QImage last = w->grabWindow();
        if (const QByteArray out = qgetenv("TICKTOCK_TIMEPIECE_SNAPSHOT"); !out.isEmpty()) {
            last.save(QString::fromLocal8Bit(out) + u"-last.png"_s);
            rest.save(QString::fromLocal8Bit(out) + u"-rest.png"_s);
        }
        const int before = unlike(last);
        QVERIFY2(before <= 30, qPrintable(u"%1 pixels change as it ends"_s.arg(before)));

        // Played: the way takes its 900 ms, frame by frame.
        QCOMPARE(m_view->property("arrivalMs").toInt(), 900);
        m_view->setProperty("arrivalT", 0.0);
        QSignalSpy steps(m_view, SIGNAL(arrivalTChanged()));
        QElapsedTimer clock;
        clock.start();
        QMetaObject::invokeMethod(m_view, "playArrival");
        QTRY_VERIFY(!m_view->property("arriving").toBool());
        QVERIFY2(clock.elapsed() >= 800, qPrintable(QString::number(clock.elapsed())));
        QVERIFY2(steps.size() >= 10, qPrintable(QString::number(steps.size())));
        QVERIFY(!findItem(m_view, u"arrivalPicture"_s));
        QTest::qWait(20);
        QCOMPARE(unlike(w->grabWindow()), 0);
    }

    // A press, a pie, a new place, a window in the way: The Timepiece as it
    // belongs, at once. And where there is no clock to arrive at, none of it.
    void arrivalEndsAtOnce()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        m_view->setProperty("motionScale", 1.0);
        QObject *pie = m_view->property("pie").value<QObject *>();
        const auto half = [this] {
            if (!prepareArrival(QRectF(18, 739, 118, 36), QRectF(1114, 739, 148, 36))) {
                return false;
            }
            QMetaObject::invokeMethod(m_view, "playArrival");
            return QTest::qWaitFor([this] { return m_view->property("arrivalT").toDouble() > 0.3; }) && m_view->property("arriving").toBool();
        };
        const auto done = [this] {
            return !m_view->property("arriving").toBool() && m_view->property("arrivalT").toDouble() == 1 && m_view->property("entrance").toDouble() == 1;
        };
        // A pie, opened by the shortcut.
        QVERIFY(half());
        QVariant opened;
        QVERIFY(QMetaObject::invokeMethod(m_view, "openFan", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, u"status"_s), Q_ARG(QVariant, false),
                                          Q_ARG(QVariant, QVariant()), Q_ARG(QVariant, false), Q_ARG(QVariant, QVariant())));
        QVERIFY(opened.toBool());
        QVERIFY(done());
        QVERIFY(!prepareArrival(QRectF(18, 739, 118, 36), QRectF(1114, 739, 148, 36))); // none with a pie open
        QMetaObject::invokeMethod(pie, "dismiss");
        // A press on what is left of it.
        QVERIFY(half());
        const QPoint at = m_view->property("recallRect").toRectF().center().toPoint();
        QTest::mouseMove(w, at);
        QTest::mouseClick(w, Qt::LeftButton, {}, at);
        QVERIFY(done());
        // A window over it: it dodges from where it belongs.
        QVERIFY(half());
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, {window(u"a"_s, QRectF(400, 500, 480, 300))}));
        QTRY_VERIFY(m_controller->property("placement").toString() != u"bottom-center"_s);
        QVERIFY(done());
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList()));
        QTRY_COMPARE(m_controller->property("placement").toString(), u"bottom-center"_s);
        QTRY_VERIFY(!m_view->property("morphing").toBool());
        // A fullscreen app: behind it there is nothing to arrive at.
        QVariantMap full = window(u"b"_s, QRectF(0, 0, 1280, 800));
        full.insert(u"fullscreen"_s, true);
        QVERIFY(half());
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, {full}));
        QTRY_COMPARE(m_controller->property("presence").toString(), u"behind"_s);
        QVERIFY(done());
        QVERIFY(!prepareArrival(QRectF(18, 739, 118, 36), QRectF(1114, 739, 148, 36)));
        QVERIFY(done());
    }

    // Ember Still, or no animations: a fade where it belongs, and no more.
    void arrivalWithoutMotion_data()
    {
        QTest::addColumn<double>("scale");
        QTest::addColumn<bool>("still");
        QTest::newRow("still") << 1.0 << true;
        QTest::newRow("animations off") << 0.0 << false;
    }
    void arrivalWithoutMotion()
    {
        QFETCH(double, scale);
        QFETCH(bool, still);
        m_view->setProperty("motionScale", scale);
        QVERIFY(prepareArrival(QRectF(18, 739, 118, 36), QRectF(1114, 739, 148, 36), still));
        auto *body = findItem(m_view, u"body"_s);
        QCOMPARE(body->opacity(), 0.0);
        QVERIFY(!m_view->property("arrivalMoves").toBool());
        QVERIFY(!findItem(m_view, u"arrivalPicture"_s));
        int between = 0;
        connect(body, &QQuickItem::opacityChanged, this, [&] { between += body->opacity() > 0.05 && body->opacity() < 0.95; });
        QMetaObject::invokeMethod(m_view, "playArrival");
        QTRY_VERIFY(!m_view->property("arriving").toBool());
        QCOMPARE(body->opacity(), 1.0);
        QVERIFY2(between >= 3, qPrintable(QString::number(between)));
    }

    void cleanup()
    {
        m_root.reset();
        m_component.reset();
    }

    // TICKTOCK_TIMEPIECE_SNAPSHOT_DIR=<dir>: the faces at rest, for people
    // (pictures of fonts and faces); skipped otherwise.
    void keyFramesOfTheFaces()
    {
        const QString dir = qEnvironmentVariable("TICKTOCK_TIMEPIECE_SNAPSHOT_DIR");
        if (dir.isEmpty())
            QSKIP("TICKTOCK_TIMEPIECE_SNAPSHOT_DIR is not set");
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        m_controller->setProperty("defaultPlacement", QStringLiteral("bottom-center"));
        w->setColor(QColor(0x1a, 0x1f, 0x29)); // a dark desktop, not the window's white
        for (const QString face : {QStringLiteral("classic"), QStringLiteral("digital"), QStringLiteral("wide-digital")}) {
            m_view->setProperty("face", face);
            QTest::qWait(600);
            const QRectF fp = m_controller->property("footprint").toRectF().adjusted(-24, -24, 24, 24);
            const qreal dpr = w->devicePixelRatio();
            const QImage all = w->grabWindow();
            const QRect crop(qRound(fp.x() * dpr), qRound(fp.y() * dpr), qRound(fp.width() * dpr), qRound(fp.height() * dpr));
            QVERIFY(all.copy(crop.intersected(all.rect())).save(dir + QStringLiteral("/timepiece-%1.png").arg(face)));
        }
    }

private:
    /// As the host calls it: the picture 96 across, in the upper middle.
    bool prepareArrival(const QRectF &left, const QRectF &right, bool still = false)
    {
        QVariant ok;
        const QVariantMap from{{u"picture"_s, QVariantMap{{u"x"_s, 640}, {u"y"_s, 348}, {u"d"_s, 96}}}, {u"left"_s, left}, {u"right"_s, right}, {u"still"_s, still}};
        QMetaObject::invokeMethod(m_view, "prepareArrival", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, from));
        return ok.toBool();
    }
    QQmlEngine m_engine;
    QScopedPointer<QQmlComponent> m_component;
    QScopedPointer<QObject> m_root;
    QObject *m_controller = nullptr;
    QQuickItem *m_view = nullptr;
};

QTEST_MAIN(RendererTest)
#include "renderer_test.moc"
