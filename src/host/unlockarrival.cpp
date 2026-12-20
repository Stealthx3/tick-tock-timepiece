// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "unlockarrival.h"

#include <QBrush>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFile>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPainter>
#include <QPointer>
#include <QThreadPool>

#include <cmath>
#include <fcntl.h>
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

UnlockArrival::UnlockArrival(QObject *parent)
    : QObject(parent)
{
    m_old.setSingleShot(true);
    m_old.setInterval(goodFor);
    connect(&m_old, &QTimer::timeout, this, [this] {
        qCInfo(lcArrival) << "the lock did not end: no arrival";
        forget();
        Q_EMIT calledOff();
    });
    // Plasma says it from two paths; only the owner of the name is heard.
    const QString service = u"org.freedesktop.ScreenSaver"_s;
    auto bus = QDBusConnection::sessionBus();
    bus.connect(service, QString(), service, u"ActiveChanged"_s, this, SLOT(onActiveChanged(bool)));
    // Started (or started again) while the screen is locked.
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(QDBusMessage::createMethodCall(service, u"/ScreenSaver"_s, service, u"GetActive"_s), 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        const QDBusPendingReply<bool> reply = *call;
        m_locked = m_locked || (!reply.isError() && reply.value());
    });
}

void UnlockArrival::forget()
{
    m_old.stop();
    m_call.reset();
    ++m_generation;
}

void UnlockArrival::take(const QString &json)
{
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
    if (m_locked) { // Else there is nothing to get ready for out of sight.
        Q_EMIT coming(*m_call);
    }
    // Off this thread: a home folder on a network can take its time.
    QThreadPool::globalInstance()->start([self = QPointer<UnlockArrival>(this), app = QCoreApplication::instance(), file = m_call->file, generation = m_generation] {
        const QImage image = file.isEmpty() ? QImage() : readUnlockPicture(file, 512);
        QMetaObject::invokeMethod(app, [self, image, generation] {
            if (self && self->m_generation == generation) {
                Q_EMIT self->picture(image);
            }
        });
    });
}

void UnlockArrival::onActiveChanged(bool active)
{
    const bool changed = active != m_locked;
    m_locked = active;
    if (active) {
        if (changed) {
            forget();
            Q_EMIT calledOff();
        }
        return;
    }
    if (m_call) {
        const UnlockCall call = *m_call;
        // The picture may still be on its way: not a new generation.
        m_old.stop();
        m_call.reset();
        Q_EMIT arrived(call);
    }
}
