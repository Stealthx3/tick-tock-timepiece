// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "homemusic.h"
#include "homelink.h"

#include <QLoggingCategory>
#include <QMetaObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QVariant>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcHomeMusic, "ticktock.timepiece.home.music")

HomeMusic::HomeMusic(QQmlEngine *engine, QObject *timepiece, HomeLink *home, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_timepiece(timepiece)
    , m_pie(timepiece->property("pie").value<QObject *>())
    , m_home(home)
{
    connect(timepiece, SIGNAL(fanOpening(QString)), this, SLOT(onFanOpening(QString)));
    connect(home, &HomeLink::itemChanged, this, &HomeMusic::onItemChanged);
    connect(home, &HomeLink::ran, this, &HomeMusic::onRan);
}

void HomeMusic::onFanOpening(const QString &kind)
{
    // Before the fan reads home's menu (Timepiece.qml, openFan()).
    if (kind != "home"_L1 || m_tried || !m_timepiece || !m_home || !m_home->hostMenuAvailable()) {
        return;
    }
    m_tried = true;
    auto *controls = m_timepiece->property("controls").value<QObject *>();
    if (!controls || controls->metaObject()->indexOfProperty("mediaSource") < 0 || !m_pie || m_pie->metaObject()->indexOfProperty("pendingPath") < 0
        || m_pie->metaObject()->indexOfMethod("setItem(QStringList,QString)") < 0) {
        qCInfo(lcHomeMusic) << "no music control in this tick-tock-controls or tick-tock-pie-engine: Music is a plain action";
        return;
    }
    QQmlComponent component(m_engine);
    component.setData("import QtQml\nimport org.ticktock.controls.desktop\n"
                      "QtObject {\n"
                      "    readonly property MediaPlayerSource source: MediaPlayerSource {}\n"
                      "    readonly property MediaVolume volume: MediaVolume { source: media.source }\n"
                      "    id: media\n"
                      "}\n",
                      QUrl());
    QObject *media = component.create();
    if (!media) {
        qCWarning(lcHomeMusic) << "no media player source (is org.ticktock.controls.desktop installed?):" << component.errorString().trimmed();
        return;
    }
    media->setParent(this);
    // The control's volume dial turns this binding.
    auto bindings = m_timepiece->property("bindings").value<QList<QObject *>>();
    bindings << media->property("volume").value<QObject *>();
    m_timepiece->setProperty("bindings", QVariant::fromValue(bindings));
    controls->setProperty("mediaSource", media->property("source"));
    m_home->setShowsMusic(true);
    qCInfo(lcHomeMusic) << "the home fan has the music control";
}

bool HomeMusic::showsHome() const
{
    return m_timepiece && m_pie && m_pie->property("open").toBool() && m_timepiece->property("openPie").toString() == "home"_L1
        && m_timepiece->property("homeSource").toString() == "tick-tock-home"_L1;
}

void HomeMusic::onItemChanged(const QString &path, const QString &item)
{
    if (!showsHome()) {
        return; // the next fan reads the menu again
    }
    bool set = false;
    QMetaObject::invokeMethod(m_pie, "setItem", Q_RETURN_ARG(bool, set), Q_ARG(QStringList, path.split(u'/', Qt::SkipEmptyParts)), Q_ARG(QString, item));
    qCInfo(lcHomeMusic) << path << (set ? "changed in the open fan" : "not changed in the open fan:") << (set ? QString() : m_pie->property("lastError").toString());
}

void HomeMusic::onRan(const QString &path, const QString &error)
{
    // Only the fan that still waits for it: the person may have closed that
    // one, and opened another.
    if (showsHome() && m_pie->property("pendingPath").toStringList() == path.split(u'/', Qt::SkipEmptyParts)) {
        QMetaObject::invokeMethod(m_pie, "done", Q_ARG(QString, error));
    }
}
