// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "unlockarrival.h"

#include <QBrush>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPainter>
#include <QPointer>
#include <QThreadPool>

#include <cmath>
#include <fcntl.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcArrival, "org.ticktock.timepiece.arrival", QtInfoMsg)

namespace
{
constexpr qsizetype maxJson = 8192; // a path may take 4096 of it
constexpr double maxLength = 32768; // wider than any screen
constexpr qint64 maxFile = 32 * 1024 * 1024;
constexpr int maxSide = 16384;

/// A number from `least` to maxLength, or nothing.
bool number(const QJsonObject &o, QLatin1StringView key, double least, double &to)
{
    const QJsonValue v = o.value(key);
    if (!v.isDouble() || !std::isfinite(v.toDouble()) || v.toDouble() < least || v.toDouble() > maxLength) {
        return false;
    }
    to = v.toDouble();
    return true;
}

bool rect(const QJsonValue &v, QRectF &to)
{
    const QJsonObject o = v.toObject();
    double x, y, w, h;
    if (!number(o, "x"_L1, -maxLength, x) || !number(o, "y"_L1, -maxLength, y) || !number(o, "w"_L1, 4, w) || !number(o, "h"_L1, 4, h)) {
        return false;
    }
    to = QRectF(x, y, w, h);
    return true;
}
}

std::optional<UnlockCall> UnlockCall::read(const QString &json, QString *why)
{
    const auto no = [why](const QString &reason) -> std::optional<UnlockCall> {
        if (why) {
            *why = reason;
        }
        return std::nullopt;
    };
    if (json.size() > maxJson) {
        return no(u"too long"_s);
    }
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isObject()) {
        return no(u"not a JSON object"_s);
    }
    const QJsonObject o = doc.object();
    if (!o.value("v"_L1).isDouble() || o.value("v"_L1).toDouble() != 1) {
        return no(u"not version 1"_s);
    }
    UnlockCall call;
    call.screen = o.value("screen"_L1).toString();
    if (call.screen.isEmpty() || call.screen.size() > 128) {
        return no(u"no screen"_s);
    }
    const QJsonObject p = o.value("picture"_L1).toObject();
    double x, y;
    if (!number(p, "x"_L1, 0, x) || !number(p, "y"_L1, 0, y) || !number(p, "d"_L1, 8, call.diameter)) {
        return no(u"no place for the picture"_s);
    }
    call.middle = QPointF(x, y);
    if (const QJsonValue file = p.value("file"_L1); file.isString()) {
        call.file = file.toString();
    } else if (!file.isUndefined() && !file.isNull()) {
        return no(u"the picture's file is no text"_s);
    }
    if (!rect(o.value("left"_L1), call.left) || !rect(o.value("right"_L1), call.right)) {
        return no(u"no place for the halves"_s);
    }
    if (const QJsonValue still = o.value("still"_L1); still.isBool()) {
        call.still = still.toBool();
    } else if (!still.isUndefined()) {
        return no(u"still is neither true nor false"_s);
    }
    return call;
}

bool UnlockCall::fits(const QSizeF &screenSize) const
{
    // A pixel of room: the lock screen's numbers are rounded like anyone's.
    const QRectF all = QRectF(QPointF(), screenSize).adjusted(-1, -1, 1, 1);
    const QRectF picture(middle - QPointF(diameter, diameter) / 2, QSizeF(diameter, diameter));
    return all.contains(picture) && all.contains(left) && all.contains(right);
}

namespace
{
// Ember's lock screen at the login (tick-tock-shell's EmberLockScreenUi.qml),
// in the lengths of tick-tock-themes' Geometry.js. When those change, a call
// that no longer matches has no overlay: the picture blinks once, nothing worse.
constexpr double least = 2.0 / 3; // Geometry.least
constexpr double avatar = 160; // login.avatar.size
constexpr double loginTop = 400.0 / 1080; // login.top
constexpr double lift = 100 - avatar / 2; // lock.picture.radius above the login's picture
constexpr double dateTop = 290.0 / 1080, dateBelow = 26; // lock.top.date, lock.top.below
constexpr double bandUp = 58, bandHeight = 48, bandSide = 24, bandReach = 10, coreWidth = 120; // lock.band
constexpr double slack = 1.5; // the lock screen's rounding, and ours

/// Geometry.unitFor: a share of the height where the screen has no scale of its own.
double unitFor(double height, double scale)
{
    return std::abs(scale - 1) < 0.005 ? std::max(least, height / 1080) : 1;
}
/// The lowest the picture's middle is with a picture `u` times the login's.
double lowestMiddle(double h, double ru, double u)
{
    const double column = std::max(h * dateTop + dateBelow * ru + 2 * lift * u, h * loginTop);
    return column + (avatar / 2 - lift) * u;
}
}

LockScreenAreas UnlockCall::areas(const LockScreenSpace &space)
{
    const double w = space.size.width(), h = space.size.height();
    const double unit = unitFor(h, space.scale);
    const double ru = std::min(unit, std::min(h / 1080, w / 1280));
    const double largest = avatar * unit + slack;
    const double reach = 0.625 * largest + 3; // the ring of ticks, and a little
    const QRectF screen(QPointF(), space.size);
    const double top = h - (bandUp + bandHeight / 2) * ru - slack - 2;
    const double inner = (coreWidth / 2 - bandReach) * ru - slack - 2;
    return {QRectF(QPointF(w / 2 - slack - reach, 0), QPointF(w / 2 + slack + reach, lowestMiddle(h, ru, largest / avatar) + slack + reach)).intersected(screen),
            QRectF(QPointF(0, top), QPointF(w / 2 - inner, h)).intersected(screen),
            QRectF(QPointF(w / 2 + inner, top), QPointF(w, h)).intersected(screen)};
}

bool UnlockCall::asOnTheLockScreen(const LockScreenSpace &space, QString *why) const
{
    const auto no = [why](const QString &reason) {
        if (why) {
            *why = reason;
        }
        return false;
    };
    const double w = space.size.width(), h = space.size.height();
    if (w < 64 || h < 64 || !fits(space.size)) {
        return no(u"not on its screen"_s);
    }
    const double unit = unitFor(h, space.scale);
    const double ru = std::min(unit, std::min(h / 1080, w / 1280)); // the lock screen's `ru`
    // The picture: the login's, or smaller where the login has to fit.
    if (diameter > avatar * unit + slack) {
        return no(u"the picture is larger than the login's"_s);
    }
    if (std::abs(middle.x() - w / 2) > slack) {
        return no(u"the picture is not in the middle"_s);
    }
    // Its column is no lower than the login's top, or than right under the
    // clock; the field and the messages are in it, under the picture.
    if (middle.y() > lowestMiddle(h, ru, diameter / avatar) + slack || middle.y() < diameter / 2 - slack) {
        return no(u"the picture is lower than the lock screen has it"_s);
    }
    // The halves: the band's height, in the bottom corners, apart from the middle.
    const double top = h - (bandUp + bandHeight / 2) * ru;
    const double inner = (coreWidth / 2 - bandReach) * ru;
    for (const QRectF &half : {left, right}) {
        if (std::abs(half.height() - bandHeight * ru) > slack || std::abs(half.y() - top) > slack) {
            return no(u"a half is not where the band's are"_s);
        }
    }
    if (std::abs(left.x() - bandSide * ru) > slack || std::abs(right.right() - (w - bandSide * ru)) > slack
        || left.right() > w / 2 - inner + slack || right.x() < w / 2 + inner - slack) {
        return no(u"a half is not in its corner"_s);
    }
    return true;
}

QImage readUnlockPicture(const QString &path, int side)
{
    if (!path.startsWith(u'/') || path.size() > 4096 || path.contains(QChar(u'\0'))) {
        return {};
    }
    // Opened without waiting (a FIFO would hold it), then looked at: what is
    // read is what was checked.
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
    if (fd < 0) {
        return {};
    }
    struct stat st;
    QFile file;
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > maxFile
        || !file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return {};
    }
    QImageReader reader(&file);
    reader.setDecideFormatFromContent(true);
    // Plain pictures only: no SVG and the like, which can be programs of a kind.
    static const QList<QByteArray> plain{"png", "jpeg", "jpg", "webp", "gif", "bmp"};
    const QSize size = reader.size();
    if (!plain.contains(reader.format()) || !size.isValid() || size.isEmpty() || size.width() > maxSide || size.height() > maxSide) {
        return {};
    }
    reader.setAutoTransform(true);
    if (size.width() > side && size.height() > side) {
        reader.setScaledSize(size.scaled(side, side, Qt::KeepAspectRatioByExpanding));
    }
    QImage image = reader.read();
    if (image.isNull()) {
        return {};
    }
    image = image.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QImage round(side, side, QImage::Format_ARGB32_Premultiplied);
    round.fill(Qt::transparent);
    QPainter painter(&round);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    QBrush brush(image);
    brush.setTransform(QTransform::fromTranslate((side - image.width()) / 2, (side - image.height()) / 2));
    painter.setBrush(brush);
    painter.drawEllipse(round.rect());
    return round;
}

QStringList UnlockArrival::faceFiles()
{
    QStringList files;
    if (const passwd *pw = ::getpwuid(::geteuid())) {
        files << u"/var/lib/AccountsService/icons/"_s + QString::fromLocal8Bit(pw->pw_name);
        files << QString::fromLocal8Bit(pw->pw_dir) + u"/.face.icon"_s;
    }
    const QString home = QDir::homePath() + u"/.face.icon"_s;
    if (!files.contains(home)) {
        files << home;
    }
    return files;
}

bool UnlockArrival::isGreeterProcess(qint64 pid, qint64 compositor)
{
    if (pid <= 0 || compositor <= 0 || pid == compositor) {
        return false;
    }
    const QByteArray proc = QByteArray("/proc/") + QByteArray::number(pid);
    // "pid (name) state ppid ...": the name may hold anything, so from its last ")".
    QFile stat(QString::fromLatin1(proc + "/stat"));
    if (!stat.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray line = stat.read(4096);
    const qsizetype after = line.lastIndexOf(')');
    const QList<QByteArray> fields = line.mid(after + 2).split(' ');
    if (after < 0 || fields.size() < 2 || fields.at(1).toLongLong() != compositor) {
        return false;
    }
    // What it runs: its program's file, where that can be read (a greeter may
    // keep others out of it), else the name the kernel has for it.
    char exe[4096];
    const QByteArray link = proc + "/exe";
    const ssize_t n = ::readlink(link.constData(), exe, sizeof exe - 1);
    if (n > 0) {
        QByteArray path(exe, n);
        if (path.endsWith(" (deleted)")) { // updated while it runs
            path.chop(10);
        }
        return path.endsWith("/kscreenlocker_greet");
    }
    QFile comm(QString::fromLatin1(proc + "/comm"));
    return comm.open(QIODevice::ReadOnly) && comm.read(64).trimmed() == "kscreenlocker_g"; // 15 characters
}

UnlockArrival::UnlockArrival(QObject *parent)
    : QObject(parent)
{
    m_old.setSingleShot(true);
    m_old.setInterval(goodFor);
    connect(&m_old, &QTimer::timeout, this, [this] {
        qCInfo(lcArrival) << "the lock did not end: no arrival";
        forget();
        endOverlay(u"the lock did not end"_s);
        Q_EMIT calledOff();
    });
    m_overlayLimit.setSingleShot(true);
    m_overlayLimit.setTimerType(Qt::PreciseTimer);
    m_overlayLimit.setInterval(overlayFor);
    connect(&m_overlayLimit, &QTimer::timeout, this, [this] {
        endOverlay(u"its time is up"_s);
    });
    m_isGreeter = [this](const QString &sender) {
        return !sender.isEmpty() && m_greeters.contains(sender);
    };
    // Plasma says it from two paths; only the owner of the name is heard.
    const QString service = u"org.freedesktop.ScreenSaver"_s;
    auto bus = QDBusConnection::sessionBus();
    bus.connect(service, QString(), service, u"ActiveChanged"_s, this, SLOT(onActiveChanged(bool)));
    const QString dbus = u"org.freedesktop.DBus"_s;
    bus.connect(dbus, u"/org/freedesktop/DBus"_s, dbus, u"NameOwnerChanged"_s, this, SLOT(onNameOwnerChanged(QString, QString, QString)));
    // Started (or started again) while the screen is locked.
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(QDBusMessage::createMethodCall(service, u"/ScreenSaver"_s, service, u"GetActive"_s), 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        const QDBusPendingReply<bool> reply = *call;
        if (!m_locked && !reply.isError() && reply.value()) {
            m_locked = true;
            lockBegins();
        }
    });
}

void UnlockArrival::forget()
{
    m_old.stop();
    m_call.reset();
    ++m_generation;
}

void UnlockArrival::take(const QString &json, const QString &sender)
{
    // While the lock screen's own call is drawn over it, nobody else's is
    // taken: the arrival goes on from where the drawing is.
    if (m_overlaid && sender != m_overlaySender) {
        qCWarning(lcArrival) << "UnlockFrom while the lock screen's is drawn over it: not taken";
        return;
    }
    endOverlay(u"another call"_s);
    QString why;
    const bool had = m_call.has_value();
    forget();
    m_call = UnlockCall::read(json, &why);
    if (!m_call) {
        qCWarning(lcArrival) << "UnlockFrom not read:" << why;
        if (had) {
            Q_EMIT calledOff();
        }
        return;
    }
    m_old.start();
    // The overlay first, before anything else is done for the call: the
    // greeter's window goes a few ms after it. With the picture read as the
    // lock began, or none.
    const QString file = m_call->file;
    const bool known = file.isEmpty() || m_faces.contains(file);
    const QImage image = m_faces.value(file);
    considerOverlay(*m_call, sender, image);
    if (m_call && m_locked) { // Else there is nothing to get ready for out of sight.
        Q_EMIT coming(*m_call);
    }
    if (!m_call) { // a slot called it off
        return;
    }
    if (known) {
        Q_EMIT picture(image);
    } else {
        // Off this thread: a home folder on a network can take its time.
        QThreadPool::globalInstance()->start([self = QPointer<UnlockArrival>(this), app = QCoreApplication::instance(), file, generation = m_generation] {
            const QImage image = readUnlockPicture(file, 512);
            QMetaObject::invokeMethod(app, [self, image, generation] {
                if (self && self->m_generation == generation) {
                    Q_EMIT self->picture(image);
                }
            });
        });
    }
}

void UnlockArrival::considerOverlay(const UnlockCall &call, const QString &sender, const QImage &picture)
{
    // Anyone on the session bus can call: only the lock screen's own call, as
    // the lock screen has it, is drawn over it (docs/status/2026-12-20-unlock-arrival.md).
    const auto refuse = [this](const QString &why) {
        m_overlayNote = u"refused: "_s + why;
        qCInfo(lcArrival).noquote() << "nothing over the lock screen:" << why;
    };
    if (!m_locked) {
        return refuse(u"the screen is not locked"_s);
    }
    if (call.still) {
        return refuse(u"Ember Still"_s);
    }
    if (m_overlayUsed) {
        return refuse(u"one for each lock"_s);
    }
    const std::optional<LockScreenSpace> space = m_screens ? m_screens(call.screen) : std::nullopt;
    if (!space) {
        return refuse(u"no such screen"_s);
    }
    QString why;
    if (!call.asOnTheLockScreen(*space, &why)) {
        return refuse(why);
    }
    if (!call.file.isEmpty() && !m_faces.contains(call.file)) {
        return refuse(u"not the person's picture"_s);
    }
    if (!m_isGreeter || !m_isGreeter(sender)) {
        return refuse(u"not from the lock screen"_s);
    }
    m_overlaid = true;
    m_overlayUsed = true;
    m_overlaySender = sender;
    m_overlayNote = u"shown"_s;
    m_overlayShown.start();
    m_overlayLimit.start();
    qCInfo(lcArrival) << "over the lock screen until the arrival's first frame";
    Q_EMIT overlay(call, picture);
}

void UnlockArrival::endOverlay(const QString &why)
{
    if (!m_overlaid) {
        return;
    }
    m_overlaid = false;
    m_overlayLimit.stop();
    m_overlayNote = u"ended: %1, after %2 ms"_s.arg(why).arg(m_overlayShown.elapsed());
    qCInfo(lcArrival).noquote() << "over the lock screen no more:" << why << m_overlayShown.elapsed() << "ms";
    Q_EMIT overlayEnded();
}

void UnlockArrival::lockBegins()
{
    m_overlayUsed = false;
    lookForGreeter();
    readFaces();
    Q_EMIT lockBegan();
}

void UnlockArrival::readFaces()
{
    m_faces.clear();
    QThreadPool::globalInstance()->start([self = QPointer<UnlockArrival>(this), app = QCoreApplication::instance(), generation = m_lockGeneration] {
        QHash<QString, QImage> faces;
        for (const QString &file : faceFiles()) {
            if (QImage image = readUnlockPicture(file, 512); !image.isNull()) {
                faces.insert(file, image);
            }
        }
        QMetaObject::invokeMethod(app, [self, faces, generation] {
            if (self && self->m_locked && self->m_lockGeneration == generation) {
                self->m_faces = faces;
            }
        });
    });
}

void UnlockArrival::lookForGreeter()
{
    // The greeter is KWin's child (kscreenlocker): KWin first, then every
    // connection on the bus. One that comes later is looked at as it comes.
    m_greeters.clear();
    m_compositor = 0;
    auto bus = QDBusConnection::sessionBus();
    const auto generation = m_lockGeneration;
    auto *w = new QDBusPendingCallWatcher(bus.interface()->asyncCall(u"GetConnectionUnixProcessID"_s, u"org.kde.KWin"_s), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, generation](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        const QDBusPendingReply<uint> reply = *call;
        if (generation != m_lockGeneration || !m_locked || reply.isError()) {
            return;
        }
        m_compositor = reply.value();
        auto *names = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().interface()->asyncCall(u"ListNames"_s), this);
        connect(names, &QDBusPendingCallWatcher::finished, this, [this, generation](QDBusPendingCallWatcher *call) {
            call->deleteLater();
            const QDBusPendingReply<QStringList> reply = *call;
            if (generation != m_lockGeneration || reply.isError()) {
                return;
            }
            for (const QString &name : reply.value()) {
                if (name.startsWith(u':')) {
                    checkName(name);
                }
            }
        });
    });
}

void UnlockArrival::checkName(const QString &name)
{
    if (!m_locked || m_compositor <= 0) {
        return;
    }
    const auto generation = m_lockGeneration;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().interface()->asyncCall(u"GetConnectionUnixProcessID"_s, name), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, name, generation](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        const QDBusPendingReply<uint> reply = *call;
        if (generation == m_lockGeneration && m_locked && !reply.isError() && isGreeterProcess(reply.value(), m_compositor)) {
            qCInfo(lcArrival).noquote() << "the lock screen's greeter is" << name;
            m_greeters.insert(name);
        }
    });
}

void UnlockArrival::onNameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner)
{
    if (!name.startsWith(u':')) {
        return;
    }
    if (newOwner.isEmpty()) {
        m_greeters.remove(name);
    } else if (oldOwner.isEmpty()) {
        checkName(name); // a greeter started again
    }
}

void UnlockArrival::onActiveChanged(bool active)
{
    const bool changed = active != m_locked;
    m_locked = active;
    if (active) {
        if (changed) {
            ++m_lockGeneration;
            forget();
            endOverlay(u"locked again"_s);
            lockBegins();
            Q_EMIT calledOff();
        }
        return;
    }
    if (changed) {
        ++m_lockGeneration;
        m_greeters.clear();
        m_faces.clear(); // the arrival has its picture, if any
        Q_EMIT lockEnded();
    }
    if (m_call) {
        const UnlockCall call = *m_call;
        // The picture may still be on its way: not a new generation.
        m_old.stop();
        m_call.reset();
        Q_EMIT arrived(call);
    }
}
