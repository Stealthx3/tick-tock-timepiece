// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "displaylayout.h"

#include <KScreen/Config>
#include <KScreen/ConfigMonitor>
#include <KScreen/GetConfigOperation>
#include <KScreen/Mode>
#include <KScreen/Output>
#include <KScreen/SetConfigOperation>

#include <QLoggingCategory>
#include <QRect>

#include <algorithm>

Q_LOGGING_CATEGORY(lcDisplay, "org.ticktock.timepiece.display", QtInfoMsg)

namespace Displays
{
QList<Placement> arrange(QList<Screen> screens, const QString &mode)
{
    QList<Placement> out;
    if (screens.size() < 2) {
        return out;
    }
    std::stable_sort(screens.begin(), screens.end(), [](const Screen &a, const Screen &b) {
        return a.pos.x() < b.pos.x();
    });
    const auto primary = std::find_if(screens.cbegin(), screens.cend(), [](const Screen &s) {
        return s.primary;
    });
    const int primaryId = primary != screens.cend() ? primary->id : screens.first().id;
    if (mode == QLatin1String("extend")) {
        int x = 0;
        for (const Screen &s : std::as_const(screens)) {
            out << Placement{s.id, true, QPoint(x, 0), 0, s.id == primaryId};
            x += s.logical.width();
        }
    } else if (mode == QLatin1String("mirror")) {
        for (const Screen &s : std::as_const(screens)) {
            out << Placement{s.id, true, QPoint(0, 0), s.id == primaryId ? 0 : primaryId, s.id == primaryId};
        }
    } else if (mode == QLatin1String("only-this") || mode == QLatin1String("only-other")) {
        int keep = primaryId;
        if (mode == QLatin1String("only-other")) {
            for (const Screen &s : std::as_const(screens)) {
                if (s.id != primaryId) {
                    keep = s.id;
                    break;
                }
            }
        }
        for (const Screen &s : std::as_const(screens)) {
            out << Placement{s.id, s.id == keep, QPoint(0, 0), 0, s.id == keep};
        }
    }
    return out;
}

QString current(const QList<Screen> &screens)
{
    if (screens.size() < 2) {
        return {};
    }
    QList<Screen> on;
    for (const Screen &s : screens) {
        if (s.enabled) {
            on << s;
        }
    }
    if (on.size() == 1) {
        return on.first().primary ? QStringLiteral("only-this") : QStringLiteral("only-other");
    }
    if (on.size() < 2) {
        return {};
    }
    const bool mirrored = std::any_of(on.cbegin(), on.cend(), [](const Screen &s) {
        return s.replicationSource != 0;
    });
    return mirrored ? QStringLiteral("mirror") : QStringLiteral("extend");
}
}

struct DisplayLayout::Private {
    KScreen::ConfigPtr config;
    KScreen::Output::AutoRotatePolicy unlockedPolicy = KScreen::Output::AutoRotatePolicy::InTabletMode;
};

namespace
{
QSize logicalSize(const KScreen::OutputPtr &o)
{
    if (o->isEnabled() && o->geometry().isValid()) {
        return o->geometry().size();
    }
    const KScreen::ModePtr mode = o->preferredMode() ? o->preferredMode() : o->currentMode();
    if (!mode) {
        return QSize(1920, 1080);
    }
    const qreal scale = o->scale() > 0 ? o->scale() : 1;
    return (QSizeF(mode->size()) / scale).toSize();
}

KScreen::OutputPtr builtIn(const KScreen::ConfigPtr &config)
{
    for (const KScreen::OutputPtr &o : config->outputs()) {
        if (o->isConnected() && o->type() == KScreen::Output::Panel) {
            return o;
        }
    }
    return {};
}
}

DisplayLayout::DisplayLayout(QObject *parent)
    : QObject(parent)
    , d(new Private)
{
    read();
}

DisplayLayout::~DisplayLayout()
{
    delete d;
}

void DisplayLayout::read()
{
    auto *op = new KScreen::GetConfigOperation();
    connect(op, &KScreen::ConfigOperation::finished, this, [this](KScreen::ConfigOperation *o) {
        if (o->hasError()) {
            qCInfo(lcDisplay) << "no KScreen config:" << o->errorString();
            return;
        }
        const bool first = !d->config;
        d->config = static_cast<KScreen::GetConfigOperation *>(o)->config();
        if (first) {
            KScreen::ConfigMonitor::instance()->addConfig(d->config);
            connect(KScreen::ConfigMonitor::instance(), &KScreen::ConfigMonitor::configurationChanged, this, &DisplayLayout::apply);
        }
        apply();
    });
}

void DisplayLayout::apply()
{
    if (!d->config) {
        return;
    }
    QList<Displays::Screen> screens;
    for (const KScreen::OutputPtr &o : d->config->outputs()) {
        if (o->isConnected()) {
            screens << Displays::Screen{o->id(), o->priority() == 1, o->isEnabled(), logicalSize(o), o->pos(), o->replicationSource()};
        }
    }
    const KScreen::OutputPtr panel = builtIn(d->config);
    const bool canRotate = panel && panel->capabilities().testFlag(KScreen::Output::Capability::AutoRotation);
    const bool locked = canRotate && panel->autoRotatePolicy() == KScreen::Output::AutoRotatePolicy::Never;
    if (canRotate && !locked) {
        d->unlockedPolicy = panel->autoRotatePolicy();
    }
    const QString mode = Displays::current(screens);
    if (!m_available || screens.size() != m_screens || mode != m_mode || canRotate != m_canRotate || locked != m_rotationLocked) {
        m_available = true;
        m_screens = int(screens.size());
        m_mode = mode;
        m_canRotate = canRotate;
        m_rotationLocked = locked;
        qCInfo(lcDisplay) << "screens" << m_screens << "mode" << m_mode << "rotation" << (canRotate ? (locked ? "locked" : "free") : "none");
        Q_EMIT changed();
    }
}

void DisplayLayout::setMode(const QString &mode)
{
    if (!d->config) {
        return;
    }
    QList<Displays::Screen> screens;
    for (const KScreen::OutputPtr &o : d->config->outputs()) {
        if (o->isConnected()) {
            screens << Displays::Screen{o->id(), o->priority() == 1, o->isEnabled(), logicalSize(o), o->pos(), o->replicationSource()};
        }
    }
    const QList<Displays::Placement> placements = Displays::arrange(screens, mode);
    if (placements.isEmpty()) {
        return;
    }
    KScreen::ConfigPtr config = d->config->clone();
    for (const Displays::Placement &p : placements) {
        const KScreen::OutputPtr o = config->output(p.id);
        if (!o) {
            continue;
        }
        if (p.enabled && !o->isEnabled() && o->currentModeId().isEmpty()) {
            o->setCurrentModeId(o->preferredModeId());
        }
        o->setEnabled(p.enabled);
        o->setPos(p.pos);
        o->setReplicationSource(p.replicationSource);
        if (p.primary) {
            o->setPriority(1);
        }
    }
    // The others keep their order after the primary.
    uint32_t next = 2;
    for (const KScreen::OutputPtr &o : config->outputs()) {
        if (o->isConnected() && o->isEnabled() && o->priority() != 1) {
            o->setPriority(next++);
        }
    }
    if (!KScreen::Config::canBeApplied(config)) {
        qCWarning(lcDisplay) << "the" << mode << "layout cannot be applied";
        return;
    }
    qCInfo(lcDisplay) << "display layout" << mode;
    new KScreen::SetConfigOperation(config);
}

void DisplayLayout::setRotationLocked(bool locked)
{
    if (!d->config || !m_canRotate) {
        return;
    }
    KScreen::ConfigPtr config = d->config->clone();
    const KScreen::OutputPtr panel = builtIn(config);
    if (!panel) {
        return;
    }
    panel->setAutoRotatePolicy(locked ? KScreen::Output::AutoRotatePolicy::Never : d->unlockedPolicy);
    qCInfo(lcDisplay) << "rotation" << (locked ? "locked" : "free");
    new KScreen::SetConfigOperation(config);
}
