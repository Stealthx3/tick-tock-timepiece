// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "lockoverlay.h"

#include <LayerShellQt/Window>

#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QTimer>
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

/// What the picture's part covers: its ring of ticks reaches a quarter of
/// the diameter past the picture's edge.
QRectF pictureArea(const OverlayLook &look)
{
    const double r = look.diameter * 0.625 + 2;
    return {look.middle - QPointF(r, r), QSizeF(2 * r, 2 * r)};
}
}

/// One small layer surface over the lock screen: no keyboard, and an input
/// region of one pixel off the surface, so no pointer or touch either.
class LockOverlay::Part : public QRasterWindow
{
public:
    Part(LockOverlay *owner, QScreen *screen, const QRect &area, std::function<void(QPainter &, qreal)> paint)
        : m_owner(owner)
        , m_area(area)
        , m_paint(std::move(paint))
    {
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
    }
    bool drawn = false;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(QRect(QPoint(), size()), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        p.translate(-QPointF(m_area.topLeft()));
        m_paint(p, 1 / devicePixelRatio());
        if (!std::exchange(drawn, true)) {
            // After this returns the frame is sent.
            QTimer::singleShot(0, m_owner, [owner = m_owner] {
                if (owner->drawn()) {
                    Q_EMIT owner->allDrawn();
                }
            });
        }
    }

private:
    LockOverlay *m_owner;
    QRect m_area;
    std::function<void(QPainter &, qreal)> m_paint;
};

LockOverlay::LockOverlay(std::function<void(wl_surface *)> allow, QObject *parent)
    : QObject(parent)
    , m_allow(std::move(allow))
{
}

LockOverlay::~LockOverlay() = default;

void LockOverlay::show(QScreen *screen, const OverlayLook &look, const std::function<void(OverlayLook &)> &ready)
{
    hide();
    m_look = look;
    const QRect all(QPoint(), screen->size());
    const auto area = [&all](const QRectF &r) {
        return r.toAlignedRect().adjusted(-2, -2, 2, 2).intersected(all);
    };
    m_parts.push_back(std::make_unique<Part>(this, screen, area(pictureArea(look)), [this](QPainter &p, qreal px) {
        paintPicture(p, m_look, px);
    }));
    for (const bool low : {true, false}) {
        m_parts.push_back(std::make_unique<Part>(this, screen, area(low ? look.left : look.right), [this, low](QPainter &p, qreal px) {
            paintHalf(p, m_look, low, px);
        }));
    }
#ifdef TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE
    auto *native = QGuiApplication::platformNativeInterface();
    for (const auto &part : m_parts) {
        part->show();
        // Its shell surface is there, its first buffer comes after the
        // compositor's configure: allowed while it is not mapped.
        if (auto *surface = static_cast<wl_surface *>(native ? native->nativeResourceForWindow("surface", part.get()) : nullptr)) {
            m_allow(surface);
        }
    }
#endif
    if (ready) {
        ready(m_look);
    }
}

bool LockOverlay::possible()
{
#ifdef TICKTOCK_TIMEPIECE_CAN_COMMIT_STATE
    return true;
#else
    return false;
#endif
}

void LockOverlay::hide()
{
    m_parts.clear();
}

bool LockOverlay::isVisible() const
{
    return !m_parts.empty();
}

bool LockOverlay::drawn() const
{
    return !m_parts.empty() && std::all_of(m_parts.cbegin(), m_parts.cend(), [](const auto &part) {
        return part->drawn;
    });
}

QString LockOverlay::state() const
{
    if (m_parts.empty()) {
        return {};
    }
    QRegion input;
    for (const auto &part : m_parts) {
        // An input region of one pixel off the surface: none on it.
        input += part->mask().intersected(QRect(QPoint(), part->size()));
    }
    const QScreen *s = m_parts.front()->screen();
    return u"%1|%2"_s.arg(s ? s->name() : QString(), input.isEmpty() ? u"none"_s : u"%1 rects"_s.arg(input.rectCount()));
}

void LockOverlay::paintPicture(QPainter &p, const OverlayLook &look, qreal)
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
