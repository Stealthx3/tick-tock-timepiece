// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A stand-in for the lock screen's greeter, for the e2e case lockoverlay only.
// The Timepiece draws over the lock screen only for the greeter's own call:
// a child of KWin (the owner of org.kde.KWin) that runs kscreenlocker_greet.
// So this is built under that name, and the case's KWin starts it in place
// of the session, which it runs as its own child:
//
//   kscreenlocker_greet <session command...>
//
// It exits with the session. On the session's bus, org.ticktock.test.Greeter
// /Greeter Send(s) sends UnlockFrom(s) to The Timepiece from this connection,
// without waiting for an answer, as the lock screen does.

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>
#include <QProcess>

using namespace Qt::StringLiterals;

class Greeter : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.test.Greeter")

public Q_SLOTS:
    void Send(const QString &json)
    {
        QDBusMessage call = QDBusMessage::createMethodCall(u"org.ticktock.Timepiece"_s, u"/Timepiece"_s, u"org.ticktock.Timepiece"_s, u"UnlockFrom"_s);
        call.setAutoStartService(false);
        call << json;
        QDBusConnection::sessionBus().send(call);
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QStringList args = app.arguments().mid(1);
    if (args.isEmpty()) {
        qCritical("usage: kscreenlocker_greet <session command...>");
        return 2;
    }
    Greeter greeter;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(u"/Greeter"_s, &greeter, QDBusConnection::ExportAllSlots) || !bus.registerService(u"org.ticktock.test.Greeter"_s)) {
        qCritical("kscreenlocker_greet (stand-in): not on the session bus");
        return 2;
    }
    QProcess session;
    session.setProcessChannelMode(QProcess::ForwardedChannels);
    QObject::connect(&session, &QProcess::finished, &app, [](int code) {
        QCoreApplication::exit(code);
    });
    QObject::connect(&session, &QProcess::errorOccurred, &app, [](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            QCoreApplication::exit(2);
        }
    });
    const QString program = args.takeFirst();
    session.start(program, args);
    return app.exec();
}

#include "greeter.moc"
