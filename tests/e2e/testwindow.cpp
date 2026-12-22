// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// timepiece-test-window <title> [--player | --dialog | --notifications N | --screensaver]: a plain window for the
// end-to-end tests. With --dialog it also opens a dialog, "<title> dialog",
// transient for it (rule 4.17: a dialog counts as its parent). With --player
// it is also an MPRIS media player
// (org.mpris.MediaPlayer2.ticktocktest_<title>), owned by the window's own
// process, whose PlaybackStatus the test sets over D-Bus:
//   org.ticktock.TestWindow_<title> /Window org.ticktock.TestWindow.SetPlaying(bool)
// Where the window sits and whether it is maximized or fullscreen is set by
// the test through KWin scripting, as a person would by dragging.
//
// timepiece-test-window <title> --app-id <id>: the window's Wayland app_id
// is <id> (else timepiece-test-window).
// timepiece-test-window <title> --player-only <stem> <desktop entry>: no
// window, only a player, org.mpris.MediaPlayer2.<stem>, with that
// DesktopEntry and the same /Window control: a player in another process
// than its window, as a Flatpak app's (its bus name is its D-Bus proxy's).

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QPainter>
#include <QKeyEvent>
#include <QRasterWindow>

#include <cstdio>

#include <memory>

class Player : public QObject
{
    Q_OBJECT
public:
    explicit Player(const QString &title, const QString &desktopEntry = QStringLiteral("timepiece-test-window"))
        : m_title(title)
        , m_desktopEntry(desktopEntry)
    {
    }
    QString desktopEntry() const
    {
        return m_desktopEntry;
    }
    QString status() const
    {
        return m_playing ? QStringLiteral("Playing") : QStringLiteral("Stopped");
    }
    QString title() const
    {
        return m_title;
    }

public Q_SLOTS:
    void SetPlaying(bool playing)
    {
        m_playing = playing;
        QDBusMessage signal = QDBusMessage::createSignal(QStringLiteral("/org/mpris/MediaPlayer2"),
                                                         QStringLiteral("org.freedesktop.DBus.Properties"),
                                                         QStringLiteral("PropertiesChanged"));
        signal << QStringLiteral("org.mpris.MediaPlayer2.Player") << QVariantMap{{QStringLiteral("PlaybackStatus"), status()}} << QStringList();
        QDBusConnection::sessionBus().send(signal);
    }

private:
    QString m_title;
    QString m_desktopEntry;
    bool m_playing = false;
};

class MprisRoot : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
public:
    explicit MprisRoot(Player *p)
        : QDBusAbstractAdaptor(p)
        , m_p(p)
    {
    }
    QString identity() const
    {
        return m_p->title();
    }
    QString desktopEntry() const
    {
        return m_p->desktopEntry();
    }

private:
    Player *m_p;
};

class MprisPlayer : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
public:
    explicit MprisPlayer(Player *p)
        : QDBusAbstractAdaptor(p)
        , m_p(p)
    {
    }
    QString playbackStatus() const
    {
        return m_p->status();
    }

private:
    Player *m_p;
};

class Control : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.TestWindow")
public:
    explicit Control(Player *p)
        : QDBusAbstractAdaptor(p)
        , m_p(p)
    {
    }
public Q_SLOTS:
    void SetPlaying(bool playing)
    {
        m_p->SetPlaying(playing);
    }

private:
    Player *m_p;
};

// --notifications N: no window; a stand-in for tick-tock-notifications'
// org.ticktock.Notifications at /Notifications, with N waiting. SetWaiting
// changes the count (WaitingChanged); ToggleRecall and OpenHistory print
// their name on standard output. DoNotDisturb with DoNotDisturbChanged and
// SetDoNotDisturb, as tick-tock-notifications has them.
class Notifications : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Notifications")
    Q_PROPERTY(int Waiting READ waiting)
    Q_PROPERTY(bool DoNotDisturb READ doNotDisturb)
public:
    explicit Notifications(int waiting)
        : m_waiting(waiting)
    {
    }
    int waiting() const
    {
        return m_waiting;
    }
    bool doNotDisturb() const
    {
        return m_doNotDisturb;
    }
public Q_SLOTS:
    void SetDoNotDisturb(bool on)
    {
        if (on != m_doNotDisturb) {
            m_doNotDisturb = on;
            Q_EMIT DoNotDisturbChanged(on);
        }
    }
    void SetWaiting(int count)
    {
        m_waiting = count;
        Q_EMIT WaitingChanged(count);
    }
    void ToggleRecall()
    {
        said("ToggleRecall");
    }
    void OpenHistory()
    {
        said("OpenHistory");
    }
Q_SIGNALS:
    void WaitingChanged(int count);
    void DoNotDisturbChanged(bool on);

private:
    static void said(const char *what)
    {
        std::printf("%s\n", what);
        std::fflush(stdout);
    }
    int m_waiting;
    bool m_doNotDisturb = false;
};

// --screensaver: no window; a stand-in for Plasma's lock as D-Bus shows it,
// org.freedesktop.ScreenSaver at its two paths. SetActive locks and unlocks:
// only the signal, nothing on the screen.
class ScreenSaver : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")
public Q_SLOTS:
    bool GetActive() const
    {
        return m_active;
    }
    bool SetActive(bool active)
    {
        if (active != m_active) {
            m_active = active;
            Q_EMIT ActiveChanged(active);
        }
        return true;
    }
Q_SIGNALS:
    void ActiveChanged(bool active);

private:
    bool m_active = false;
};

class TestWindow : public QRasterWindow
{
public:
    explicit TestWindow(const QString &title)
    {
        setTitle(title);
        resize(400, 300);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter(this).fillRect(QRect(QPoint(), size()), QColor(0x6a, 0x7f, 0x8c));
    }
    // Keys it receives, for the tests ("key <text>" on standard output).
    void keyPressEvent(QKeyEvent *event) override
    {
        std::printf("key %s\n", qPrintable(event->text()));
        std::fflush(stdout);
    }
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc < 2) {
        return 2;
    }
    const QString title = QString::fromLocal8Bit(argv[1]);
    app.setDesktopFileName(argc > 3 && qstrcmp(argv[2], "--app-id") == 0 ? QString::fromLocal8Bit(argv[3]) : QStringLiteral("timepiece-test-window"));
    if (argc > 4 && qstrcmp(argv[2], "--player-only") == 0) {
        static Player only(title, QString::fromLocal8Bit(argv[4]));
        new MprisRoot(&only);
        new MprisPlayer(&only);
        new Control(&only);
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.registerObject(QStringLiteral("/org/mpris/MediaPlayer2"), &only);
        bus.registerObject(QStringLiteral("/Window"), &only);
        bus.registerService(QStringLiteral("org.ticktock.TestWindow_") + title);
        bus.registerService(QStringLiteral("org.mpris.MediaPlayer2.") + QString::fromLocal8Bit(argv[3]));
        return app.exec();
    }
    if (argc > 3 && qstrcmp(argv[2], "--notifications") == 0) {
        static Notifications notifications(QString::fromLocal8Bit(argv[3]).toInt());
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.registerObject(QStringLiteral("/Notifications"), &notifications, QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
        bus.registerService(QStringLiteral("org.ticktock.Notifications"));
        return app.exec();
    }
    if (argc > 2 && qstrcmp(argv[2], "--screensaver") == 0) {
        static ScreenSaver screenSaver;
        QDBusConnection bus = QDBusConnection::sessionBus();
        for (const QString &path : {QStringLiteral("/ScreenSaver"), QStringLiteral("/org/freedesktop/ScreenSaver")}) {
            bus.registerObject(path, &screenSaver, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
        }
        bus.registerService(QStringLiteral("org.freedesktop.ScreenSaver"));
        return app.exec();
    }
    TestWindow w(title);
    Player player(title);
    if (argc > 2 && qstrcmp(argv[2], "--player") == 0) {
        new MprisRoot(&player);
        new MprisPlayer(&player);
        new Control(&player);
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.registerObject(QStringLiteral("/org/mpris/MediaPlayer2"), &player);
        bus.registerObject(QStringLiteral("/Window"), &player);
        bus.registerService(QStringLiteral("org.ticktock.TestWindow_") + title);
        bus.registerService(QStringLiteral("org.mpris.MediaPlayer2.ticktocktest_") + title);
    }
    w.show();
    std::unique_ptr<TestWindow> dialog;
    if (argc > 2 && qstrcmp(argv[2], "--dialog") == 0) {
        dialog = std::make_unique<TestWindow>(title + QStringLiteral(" dialog"));
        dialog->setFlag(Qt::Dialog);
        dialog->setTransientParent(&w);
        dialog->resize(300, 200);
        dialog->show();
    }
    return app.exec();
}

#include "testwindow.moc"
