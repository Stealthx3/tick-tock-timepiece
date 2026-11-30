// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Timepiece.qml with windows reported by hand (offscreen): it sits at bottom
// center with the clock in the middle and a status band beside it; the status
// pie and the clock's home fan open from them; a window over it makes it
// dodge, a maximized one makes it a bead.

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>

#include <cmath>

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
QStringList labels(QObject *pie)
{
    QStringList out;
    for (const QVariant &v : pie->property("levels").toList().last().toMap().value(QStringLiteral("slices")).toList()) {
        out << v.toMap().value(QStringLiteral("label")).toString();
    }
    return out;
}
} // namespace

class RendererTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_component.reset(new QQmlComponent(&m_engine));
        m_component->setData(R"(
            import QtQuick
            import org.ticktock.timepiece
            Window {
                width: 1280; height: 800; visible: true
                property alias controller: tp
                property alias view: view
                property alias tray: fakeTray
                TimepieceController { id: tp }
                Timepiece { id: view; anchors.fill: parent; controller: tp; motionScale: 0; tray: fakeTray }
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

    // Rule 4.13: clicking the status band opens the status pie, a fan of
    // eight from the band, left to right.
    void statusPieOpensFromTheBand()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        const QPointF b = center(m_view->property("statusBandRect").toRectF());
        QTest::mouseClick(w, Qt::LeftButton, {}, b.toPoint());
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
        // A fan facing into the screen, apex on the band.
        QCOMPARE(level.value(QStringLiteral("form")).toInt(), 1); // EdgeFan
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
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{window(QStringLiteral("a"), {400, 500, 500, 300})}));
        QCOMPARE(m_controller->property("placement").toString(), QStringLiteral("bottom-right"));
        QVERIFY(m_controller->property("dodged").toBool());
        QVERIFY(!m_controller->property("footprint").toRectF().intersects(QRectF(400, 500, 500, 300)));
        // Aligned to the corner: the clock at the corner end.
        const QRectF clock = m_view->property("clockRect").toRectF();
        QVERIFY(clock.right() >= m_controller->property("footprint").toRectF().right() - 1);
        QMetaObject::invokeMethod(m_controller, "setWindows", Q_ARG(QVariantList, QVariantList{}));
        QCOMPARE(m_controller->property("placement").toString(), QStringLiteral("bottom-center"));
    }

    void recallButtonCountAndClicks()
    {
        // tick-tock-notifications owns the count and the clicks (rules 6.3, 6.6, 6.7).
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        const QRectF recall = m_view->property("recallRect").toRectF();
        const QRectF clock = m_view->property("clockRect").toRectF();
        QCOMPARE(recall.width(), 32.0);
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
        QMetaObject::invokeMethod(m_controller, "setWindows",
                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 800}, true)}));
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("bead"));
        const QRectF bead = m_view->property("inputRegion").toRectF();
        QCOMPARE(bead.width(), 44.0);
        m_controller->setProperty("rebeadDelay", 200);
        QMetaObject::invokeMethod(m_controller, "setWindows",
                                  Q_ARG(QVariantList, QVariantList{window(QStringLiteral("editor"), {0, 0, 1280, 800}, true)}));
        QTest::mouseClick(w, Qt::LeftButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        QCOMPARE(m_controller->property("presence").toString(), QStringLiteral("open-bead"));
        QTRY_COMPARE_WITH_TIMEOUT(m_controller->property("presence").toString(), QStringLiteral("bead"), 2000);
    }

    // Rules 4.12 and 4.14: a tray app asking for attention shows with its
    // icon; a click activates it; a right-click opens its own menu as a fan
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
        QVERIFY(pie->property("open").toBool());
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

    // A Passive tray app does not show by default; Always show brings it in.
    void trayVisibility()
    {
        QObject *tray = m_root->property("tray").value<QObject *>();
        tray->setProperty("items", QVariantList{QVariantMap{{QStringLiteral("id"), QStringLiteral("quiet")},
                                                            {QStringLiteral("title"), QStringLiteral("Quiet")},
                                                            {QStringLiteral("status"), QStringLiteral("Passive")}}});
        QVariant r;
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("quiet")));
        QVERIFY(r.toRectF().isEmpty());
        m_view->setProperty("alwaysShown", QStringList{QStringLiteral("volume"), QStringLiteral("quiet")});
        QMetaObject::invokeMethod(m_view, "iconRect", Q_RETURN_ARG(QVariant, r), Q_ARG(QVariant, QStringLiteral("quiet")));
        QVERIFY(!r.toRectF().isEmpty());
    }

    // Rule 4.15: right-clicking the clock opens the Tray pie, seven slices
    // left to right; Clock face changes the face (rule 4.3); Always show
    // flips an icon; Move moves The Timepiece.
    void trayPie()
    {
        auto *w = qobject_cast<QQuickWindow *>(m_root.data());
        QObject *pie = m_view->property("pie").value<QObject *>();
        const QPoint clock = m_view->property("clockRect").toRectF().center().toPoint();
        QTest::mouseClick(w, Qt::RightButton, {}, clock);
        QVERIFY(pie->property("open").toBool());
        QCOMPARE(m_view->property("openPie").toString(), QStringLiteral("tray"));
        QCOMPARE(labels(pie).join(u'|'), QStringLiteral("Move|Size|Clock face|Always show|Order|Notifications|Configure…"));
        QVERIFY(pie->property("levels").toList().first().toMap().value(QStringLiteral("hubless")).toBool());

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

        // Move, Top left.
        QTest::mouseClick(w, Qt::RightButton, {}, m_view->property("clockRect").toRectF().center().toPoint());
        p = slicePoint(pie, QStringLiteral("Move"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(labels(pie).size(), 10);
        p = slicePoint(pie, QStringLiteral("Top left"));
        QTest::mouseMove(w, p);
        QTest::mouseClick(w, Qt::LeftButton, {}, p);
        QCOMPARE(m_controller->property("defaultPlacement").toString(), QStringLiteral("top-left"));
        QCOMPARE(m_controller->property("placement").toString(), QStringLiteral("top-left"));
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

    void cleanup()
    {
        m_root.reset();
        m_component.reset();
    }

private:
    QQmlEngine m_engine;
    QScopedPointer<QQmlComponent> m_component;
    QScopedPointer<QObject> m_root;
    QObject *m_controller = nullptr;
    QQuickItem *m_view = nullptr;
};

QTEST_MAIN(RendererTest)
#include "renderer_test.moc"
