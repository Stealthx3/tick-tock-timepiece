// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "lockoverlay.h"

#include <LayerShellQt/Window>

#include <QBackingStore>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#ifdef TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE // Qt's private Gui headers are there
#include <qpa/qplatformnativeinterface.h>
#endif

#include <cmath>

using namespace Qt::StringLiterals;

namespace
{
QColor withAlpha(QColor c, qreal a)
{
    c.setAlphaF(a);
    return c;
}
}

/// One layer surface over the lock screen, made empty as the lock begins and
/// given its one picture by a call: no keyboard, and an input region of one
/// pixel off the surface, so no pointer or touch either. Its own backing
/// store: nothing is drawn on it, so nothing is shown, until draw().
class LockOverlay::Part : public QWindow
{
public:
    enum Kind { Picture, Left, Right };

    Part(LockOverlay *owner, QScreen *screen, const QRect &area, Kind kind)
        : m_owner(owner)
        , m_area(area)
        , m_kind(kind)
    {
        setSurfaceType(QSurface::RasterSurface);
        setFlags(Qt::FramelessWindowHint | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus);
        QSurfaceFormat transparent = format();
        transparent.setAlphaBufferSize(8);
        setFormat(transparent);
        setScreen(screen);
        setGeometry(QRect(screen->geometry().topLeft() + area.topLeft(), area.size()));
        auto *layer = LayerShellQt::Window::get(this);
        layer->setCloseOnDismissed(false);
        layer->setLayer(LayerShellQt::Window::LayerOverlay);
        layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorLeft));
        layer->setMargins(QMargins(area.x(), area.y(), 0, 0));
        layer->setExclusiveZone(-1);
        layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        layer->setScope(u"dock"_s); // no window effect opens it
#ifdef TICKTOCK_TIMEPIECE_LAYERSHELL_SCREEN
        layer->setScreen(screen);
#endif
        setMask(QRegion(-1, -1, 1, 1));
        m_store = std::make_unique<QBackingStore>(this);
    }
    ~Part() override
    {
        m_store.reset();
    }

    /// Its picture, now, or as soon as the compositor has answered.
    void draw()
    {
        wanted = true;
        if (isExposed()) {
            paint();
        }
    }
    bool wanted = false; ///< A call's picture is to be on it.
    bool drawn = false;

protected:
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::Expose && wanted && !drawn && isExposed()) {
            paint();
        }
        return QWindow::event(e);
    }

private:
    void paint()
    {
        const QRect all(QPoint(), size());
        m_store->resize(size());
        m_store->beginPaint(all);
        {
            QPainter p(m_store->paintDevice());
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.fillRect(all, Qt::transparent);
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
            p.translate(-QPointF(m_area.topLeft()));
            if (m_kind == Picture) {
                paintPicture(p, m_owner->m_look);
            } else {
                paintHalf(p, m_owner->m_look, m_kind == Left, 1 / devicePixelRatio());
            }
        }
        m_store->endPaint();
        m_store->flush(all);
        drawn = true;
        QTimer::singleShot(0, m_owner, &LockOverlay::check); // the frame is sent
    }

    LockOverlay *m_owner;
    QRect m_area;
    Kind m_kind;
    std::unique_ptr<QBackingStore> m_store;
};

LockOverlay::LockOverlay(std::function<void(wl_surface *)> allow, QObject *parent)
    : QObject(parent)
    , m_allow(std::move(allow))
{
}

LockOverlay::~LockOverlay() = default;

bool LockOverlay::possible()
{
#ifdef TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE
    return true;
#else
    return false;
#endif
}

void LockOverlay::prepare(QScreen *screen, const LockScreenAreas &areas)
{
#ifdef TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE
    auto *native = QGuiApplication::platformNativeInterface();
    const QRect all(QPoint(), screen->size());
    const std::pair<QRectF, Part::Kind> parts[] = {{areas.picture, Part::Picture}, {areas.left, Part::Left}, {areas.right, Part::Right}};
    for (const auto &[area, kind] : parts) {
        const QRect rect = area.toAlignedRect().intersected(all);
        if (rect.isEmpty()) {
            continue;
        }
        auto part = std::make_unique<Part>(this, screen, rect, kind);
        part->show();
        // Its shell surface is there, and it has no picture: allowed while it
        // is not mapped.
        if (auto *surface = static_cast<wl_surface *>(native ? native->nativeResourceForWindow("surface", part.get()) : nullptr)) {
            m_allow(surface);
            m_parts.push_back(std::move(part));
        }
    }
#else
    Q_UNUSED(screen)
    Q_UNUSED(areas)
#endif
}

bool LockOverlay::prepared() const
{
    return !m_parts.empty();
}

bool LockOverlay::show(const QString &screen, const OverlayLook &look, const std::function<void(OverlayLook &)> &ready)
{
    std::vector<Part *> mine;
    for (const auto &part : m_parts) {
        if (!part->wanted && part->screen() && part->screen()->name() == screen) {
            mine.push_back(part.get());
        }
    }
    if (mine.size() != 3) {
        return false;
    }
    m_look = look;
    m_told = false;
    if (ready) {
        ready(m_look);
    }
    for (Part *part : mine) {
        part->draw();
    }
    return true;
}

void LockOverlay::hide()
{
    m_parts.clear();
}

bool LockOverlay::isVisible() const
{
    return std::any_of(m_parts.cbegin(), m_parts.cend(), [](const auto &part) {
        return part->drawn;
    });
}

bool LockOverlay::drawn() const
{
    bool any = false;
    for (const auto &part : m_parts) {
        if (part->wanted && !part->drawn) {
            return false;
        }
        any = any || part->wanted;
    }
    return any;
}

void LockOverlay::check()
{
    if (drawn() && !std::exchange(m_told, true)) {
        Q_EMIT allDrawn();
    }
}

QString LockOverlay::state() const
{
    QRegion input;
    QString screen;
    for (const auto &part : m_parts) {
        if (part->drawn) {
            // An input region of one pixel off the surface: none on it.
            input += part->mask().intersected(QRect(QPoint(), part->size()));
            screen = part->screen() ? part->screen()->name() : QString();
        }
    }
    if (!isVisible()) {
        return {};
    }
    return u"%1|%2"_s.arg(screen, input.isEmpty() ? u"none"_s : u"%1 rects"_s.arg(input.rectCount()));
}

void LockOverlay::paintPicture(QPainter &p, const OverlayLook &look)
{
    const double d = look.diameter;
    p.save();
    p.translate(look.middle);
    // The lock screen's ring of ticks round it, all lit.
    p.setPen(Qt::NoPen);
    p.setBrush(look.accent);
    for (int i = 0; i < 60; ++i) {
        const bool major = i % 5 == 0;
        const double w = d * (major ? 2.6 : 1.8) / 160, h = d * (major ? 14 : 9) / 160;
        p.save();
        p.rotate(6 * i);
        p.drawRoundedRect(QRectF(-w / 2, -d * 0.625, w, h), w / 2, w / 2);
        p.restore();
    }
    // The plate in its amber ring, drawn inside its edge as Qt Quick does.
    const double edge = d * 5 / 160;
    p.setBrush(look.raised);
    p.setPen(QPen(look.accent, edge));
    p.drawEllipse(QRectF(-d / 2 + edge / 2, -d / 2 + edge / 2, d - edge, d - edge));
    if (!look.picture.isNull()) {
        // Made smaller as a whole first, as the arrival's mipmaps do, not
        // sampled here and there.
        const double side = d - 2 * edge + 1;
        const qreal dpr = p.device() ? p.device()->devicePixelRatio() : 1;
        const int pixels = std::max(1, int(std::ceil(side * dpr)));
        p.drawImage(QRectF(-side / 2, -side / 2, side, side), look.picture.scaled(pixels, pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    } else {
        // The login screen's person (tick-tock-themes, startup/login/icons/person.svg).
        QPainterPath person;
        person.addEllipse(QPointF(12, 8), 4, 4);
        person.moveTo(4, 20.5);
        person.cubicTo(5.5, 16.5, 8.5, 14.5, 12, 14.5);
        person.cubicTo(15.5, 14.5, 18.5, 16.5, 20, 20.5);
        const double s = d * 70 / 160 / 24;
        p.scale(s, s);
        p.translate(-12, -12);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(look.text, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(person);
    }
    p.restore();
}

void LockOverlay::paintHalf(QPainter &p, const OverlayLook &look, bool low, qreal devicePixel)
{
    const QRectF r = low ? look.left : look.right;
    const double u = r.height() / 48;
    p.save();
    p.translate(r.topLeft());
    const double radius = std::min(r.width(), r.height()) / 2;
    p.setBrush(look.window);
    p.setPen(QPen(withAlpha(look.text, 0.14), devicePixel));
    p.drawRoundedRect(QRectF(devicePixel / 2, devicePixel / 2, r.width() - devicePixel, r.height() - devicePixel), radius - devicePixel / 2,
                      radius - devicePixel / 2);
    // As the lock screen draws it: its ticks along the bottom, what it shows on it.
    if (r.width() / std::max(1.0, r.height()) >= 2) {
        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(look.text, 0.28));
        const int ticks = std::max(0, int(std::floor((r.width() / u - 48) / 12)) + 1);
        for (int i = 0; i < ticks; ++i) {
            const double h = (i % 5 ? 5 : 9) * u;
            p.drawRect(QRectF((20 + 12 * i) * u, r.height() - h - 2 * u, devicePixel, h));
        }
        const double rowHeight = r.height() - 6 * u, icon = 22 * u;
        double x = 30 * u;
        const QList<QImage> glyphs = low ? look.leftGlyphs : (look.battery.isEmpty() ? QList<QImage>() : QList<QImage>{look.batteryGlyph});
        for (const QImage &glyph : glyphs) {
            if (!glyph.isNull()) {
                p.drawImage(QRectF(x, (rowHeight - icon) / 2, icon, icon), glyph);
            }
            x += icon + (low ? 20 : 14) * u;
        }
        if (!low && !look.battery.isEmpty()) {
            QFont font = look.font;
            font.setPixelSize(std::max(1, int(std::lround(16 * u))));
            p.setFont(font);
            p.setPen(withAlpha(look.text, 0.58));
            p.drawText(QRectF(x, 0, r.width(), rowHeight), Qt::AlignLeft | Qt::AlignVCenter, look.battery);
        }
    }
    p.restore();
}
