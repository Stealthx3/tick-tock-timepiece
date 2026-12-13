// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// timepiece-test-edges: measures one band pill's outer tip in a Snapshot of
// The Timepiece's surface (TP-01). The surface is transparent, so a pixel's
// alpha is how much of it the band covers.
//
// Usage: timepiece-test-edges <png> <x,y,w,h band rect> <left|right|top|bottom>
//                             <label> [<crop prefix>]
//        timepiece-test-edges --fringe <png> <x,y,w,h> <label> [<crop prefix>]
//                             (text without colour fringes, TP-13; see fringe())
//        timepiece-test-edges --hand <png> <cx,cy> <angle> <width> <from,to> <label> [<crop prefix>]
//                             (a clock hand's long edges are anti-aliased at any
//                             device pixel ratio; see hand())
// The side is where the band's outer end is. Writes "check <label>-<name>
// ok|FAIL ..." and "info ..." lines (session.sh appends them to its result):
//   round-end        the outer end is a semicircle, half the band's
//                    thickness in radius (the maintainer, 2026-12-12): each
//                    row's covered length is the circle's, within 0.6 px (an
//                    angled end, or a blunt nose, is not)
//   round-aa         the curve is anti-aliased: every row where it is steep
//                    (more than 0.7 of the radius from the middle, its edge
//                    crossing a pixel or more) has a partly covered pixel,
//                    and so do most rows (an aliased curve has none); a row
//                    where it is nearly upright may land on a pixel edge
//   straight-edges   the long edges, along a stretch of the band, each lie
//                    on a pixel boundary (within 0.15 px, read from the
//                    coverage across them), with at most two partly covered
//                    rows: a crisp edge, though a renderer may ramp it
//   ticks-even       the clock's ticks along the inner edge are evenly spaced
// With a crop prefix it also writes the tip over a light background (the
// sticky note's cream, #f7eac0) at 1x and at 8x, nearest and smooth.
#include <QColor>
#include <QHash>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QRect>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <tuple>

namespace
{
QImage transposed(const QImage &in)
{
    QImage out(in.height(), in.width(), in.format());
    for (int y = 0; y < in.height(); ++y) {
        const auto *row = reinterpret_cast<const QRgb *>(in.constScanLine(y));
        for (int x = 0; x < in.width(); ++x) {
            reinterpret_cast<QRgb *>(out.scanLine(x))[y] = row[x];
        }
    }
    return out;
}

QString label;
int failures = 0;

void check(const char *name, bool ok, const QString &detail)
{
    std::printf("check %s-%s %s %s\n", qPrintable(label), name, ok ? "ok" : "FAIL", qPrintable(detail));
    failures += ok ? 0 : 1;
}
} // namespace

/// --fringe <png> <x,y,w,h> <label> [<crop prefix>] (TP-13): text drawn
/// with gray anti-aliasing blends its colour and the ground's in step on
/// every channel; subpixel text splits the channels (red one side of a
/// stroke, blue the other). In the rectangle, the ground is the most common
/// colour and the ink the one farthest from it; every pixel in between must
/// sit at one blend on all three channels (within 0.15).
int fringe(int argc, char **argv)
{
    label = QString::fromLocal8Bit(argv[4]);
    QImage img(QString::fromLocal8Bit(argv[2]));
    const QStringList p = QString::fromLatin1(argv[3]).split(QLatin1Char(','));
    if (img.isNull() || p.size() != 4) {
        check("snapshot", false, QStringLiteral("no image or rect"));
        return 0;
    }
    img = img.convertToFormat(QImage::Format_ARGB32);
    const QRect r = QRect(p[0].toInt(), p[1].toInt(), p[2].toInt(), p[3].toInt()).intersected(img.rect());
    QHash<QRgb, int> counts;
    for (int y = r.top(); y <= r.bottom(); ++y) {
        for (int x = r.left(); x <= r.right(); ++x) {
            if (qAlpha(img.pixel(x, y)) == 255) {
                ++counts[img.pixel(x, y)];
            }
        }
    }
    QRgb ground = 0;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        if (it.value() > counts.value(ground)) {
            ground = it.key();
        }
    }
    const auto dist = [](QRgb a, QRgb b) { return std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b)) + std::abs(qBlue(a) - qBlue(b)); };
    QRgb ink = ground;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        if (dist(it.key(), ground) > dist(ink, ground)) {
            ink = it.key();
        }
    }
    std::printf("info %s: ground #%06x ink #%06x, %d colours\n", qPrintable(label), ground & 0xffffff, ink & 0xffffff, int(counts.size()));
    if (dist(ink, ground) < 60) {
        check("text-found", false, QStringLiteral("no text in the rectangle"));
        return 0;
    }
    int split = 0, blended = 0;
    double worst = 0;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        const QRgb c = it.key();
        if (c == ground || c == ink) {
            continue;
        }
        QList<double> t;
        for (const auto &[g, i, v] : {std::tuple{qRed(ground), qRed(ink), qRed(c)}, std::tuple{qGreen(ground), qGreen(ink), qGreen(c)},
                                      std::tuple{qBlue(ground), qBlue(ink), qBlue(c)}}) {
            if (std::abs(i - g) >= 40) { // a channel the two colours differ in
                t << double(v - g) / (i - g);
            }
        }
        if (t.size() < 2) {
            continue;
        }
        ++blended;
        const auto [lo, hi] = std::minmax_element(t.begin(), t.end());
        worst = std::max(worst, *hi - *lo);
        if (*hi - *lo > 0.15) {
            split += it.value();
        }
    }
    check("no-colour-fringes", split == 0,
          QStringLiteral("%1 blended colours, worst channel spread %2, %3 split pixels").arg(blended).arg(worst, 0, 'f', 2).arg(split));
    if (argc > 5) {
        const QString prefix = QString::fromLocal8Bit(argv[5]);
        const QImage crop = img.copy(r);
        crop.save(prefix + QStringLiteral("-1x.png"));
        crop.scaled(crop.size() * 8, Qt::IgnoreAspectRatio, Qt::FastTransformation).save(prefix + QStringLiteral("-8x-nearest.png"));
    }
    return 0;
}

/// --hand <png> <cx,cy> <angle> <width> <from,to> <label> [<crop prefix>]
/// (the maintainer's workstation at scale 1.25, 2026-12-13): a clock hand,
/// all in the Snapshot's device pixels: from the centre (cx, cy) at `angle`
/// degrees clockwise from 12, `width` wide, measured from `from` to `to`
/// along it (clear of the hub and the tip). Its two long edges cross pixels
/// at a slant, so an anti-aliased hand leaves most pixels whose centre lies
/// within 0.3 px of an edge partly covered: a blend of the hand's colour and
/// the face's on the channel where they differ most. An aliased hand
/// (stairs) leaves them whole or empty.
///   hand-aa    at least 60 % of those pixels are a blend (0.1 to 0.9)
int hand(int argc, char **argv)
{
    label = QString::fromLocal8Bit(argv[7]);
    QImage img(QString::fromLocal8Bit(argv[2]));
    const QStringList c = QString::fromLatin1(argv[3]).split(QLatin1Char(','));
    const QStringList span = QString::fromLatin1(argv[6]).split(QLatin1Char(','));
    if (img.isNull() || c.size() != 2 || span.size() != 2) {
        check("snapshot", false, QStringLiteral("no image, centre or span"));
        return 0;
    }
    img = img.convertToFormat(QImage::Format_ARGB32);
    const double cx = c[0].toDouble(), cy = c[1].toDouble();
    const double a = QString::fromLatin1(argv[4]).toDouble() * M_PI / 180;
    const double half = QString::fromLatin1(argv[5]).toDouble() / 2;
    const double from = span[0].toDouble(), to = span[1].toDouble();
    const double ux = std::sin(a), uy = -std::cos(a); // along the hand
    const double nx = -uy, ny = ux; // across it
    const auto at = [&](double t, double d) {
        const int x = int(std::floor(cx + ux * t + nx * d)), y = int(std::floor(cy + uy * t + ny * d));
        return img.rect().contains(x, y) ? QColor::fromRgba(img.pixel(x, y)) : QColor();
    };
    // The hand's colour on its axis, the face's a little off each side.
    double ink[3] = {0, 0, 0}, face[3] = {0, 0, 0};
    int n = 0;
    for (double t = from; t <= to; t += 1) {
        const QColor i = at(t, 0), f1 = at(t, half + 2.5), f2 = at(t, -half - 2.5);
        ink[0] += i.redF(); ink[1] += i.greenF(); ink[2] += i.blueF();
        face[0] += (f1.redF() + f2.redF()) / 2; face[1] += (f1.greenF() + f2.greenF()) / 2; face[2] += (f1.blueF() + f2.blueF()) / 2;
        ++n;
    }
    if (n == 0) {
        check("hand-aa", false, QStringLiteral("empty span"));
        return 0;
    }
    int ch = 0;
    for (int k = 0; k < 3; ++k) {
        ink[k] /= n; face[k] /= n;
        if (std::abs(ink[k] - face[k]) > std::abs(ink[ch] - face[ch])) {
            ch = k;
        }
    }
    const double contrast = ink[ch] - face[ch];
    if (std::abs(contrast) < 0.2) {
        check("hand-aa", false, QStringLiteral("no contrast between hand and face (%1)").arg(contrast, 0, 'f', 2));
        return 0;
    }
    int near = 0, blend = 0;
    const int x0 = int(std::floor(std::min(cx + ux * from, cx + ux * to) - half - 2)), x1 = int(std::ceil(std::max(cx + ux * from, cx + ux * to) + half + 2));
    const int y0 = int(std::floor(std::min(cy + uy * from, cy + uy * to) - half - 2)), y1 = int(std::ceil(std::max(cy + uy * from, cy + uy * to) + half + 2));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (!img.rect().contains(x, y)) {
                continue;
            }
            const double px = x + 0.5 - cx, py = y + 0.5 - cy;
            const double t = px * ux + py * uy, d = px * nx + py * ny;
            if (t < from || t > to || std::abs(std::abs(d) - half) > 0.3) {
                continue;
            }
            const QColor q = QColor::fromRgba(img.pixel(x, y));
            const double v = (ch == 0 ? q.redF() : ch == 1 ? q.greenF() : q.blueF());
            const double cover = (v - face[ch]) / contrast;
            ++near;
            blend += cover > 0.1 && cover < 0.9 ? 1 : 0;
        }
    }
    check("hand-aa", near >= 6 && blend * 10 >= near * 6,
          QStringLiteral("%1 of %2 edge pixels blended (channel %3, contrast %4)").arg(blend).arg(near).arg(ch).arg(contrast, 0, 'f', 2));
    if (argc > 8) {
        const QString prefix = QString::fromLocal8Bit(argv[8]);
        const int r = int(std::ceil(to + 4));
        const QRect crop(int(cx) - r, int(cy) - r, 2 * r, 2 * r);
        QImage over(crop.size(), QImage::Format_ARGB32);
        over.fill(QColor(0xf7, 0xea, 0xc0));
        QPainter(&over).drawImage(0, 0, img.copy(crop));
        over.scaled(crop.size() * 8, Qt::IgnoreAspectRatio, Qt::FastTransformation).save(prefix + QStringLiteral("-8x-nearest.png"));
    }
    return 0;
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen"); // no window: only images
    QGuiApplication app(argc, argv);
    if (argc >= 8 && qstrcmp(argv[1], "--hand") == 0) {
        return hand(argc, argv);
    }
    if (argc >= 5 && qstrcmp(argv[1], "--fringe") == 0) {
        return fringe(argc, argv);
    }
    if (argc < 5) {
        std::fprintf(stderr, "usage: timepiece-test-edges <png> <x,y,w,h> <left|right|top|bottom> <label> [<crop prefix>]\n");
        return 2;
    }
    label = QString::fromLocal8Bit(argv[4]);
    QImage img(QString::fromLocal8Bit(argv[1]));
    const QStringList p = QString::fromLatin1(argv[2]).split(QLatin1Char(','));
    const QString side = QString::fromLatin1(argv[3]);
    if (img.isNull() || p.size() != 4) {
        check("snapshot", false, QStringLiteral("no image or rect"));
        return 0;
    }
    img = img.convertToFormat(QImage::Format_ARGB32);
    QRect r(p[0].toInt(), p[1].toInt(), p[2].toInt(), p[3].toInt());
    // Turn it so the band runs left to right with its outer end on the right.
    if (side == QLatin1String("top") || side == QLatin1String("bottom")) {
        img = transposed(img);
        r = QRect(r.y(), r.x(), r.height(), r.width());
    }
    if (side == QLatin1String("left") || side == QLatin1String("top")) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        img = img.flipped(Qt::Horizontal);
#else
        img = img.mirrored(true, false); // Qt 6.8 (Debian 13) has no flipped()
#endif
        r = QRect(img.width() - r.x() - r.width(), r.y(), r.width(), r.height());
    }
    const auto alpha = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= img.width() || y >= img.height()) {
            return 0.0;
        }
        return qAlpha(img.pixel(x, y)) / 255.0;
    };
    const auto partial = [](double a) { return a > 0.05 && a < 0.95; };

    // The nose: the band's last covered column on its middle row.
    const int yc = r.center().y();
    int nose = -1;
    for (int x = r.left(); x <= r.right() + 4; ++x) {
        if (alpha(x, yc) > 0.5) {
            nose = x;
        }
    }
    if (nose < 0) {
        check("snapshot", false, QStringLiteral("no band at %1,%2").arg(r.left()).arg(yc));
        return 0;
    }
    // Its long edges, on a column clear of the round end.
    const int clear = nose - qRound(1.4 * r.height());
    int top = -1, bottom = -1;
    for (int y = r.top() - 6; y <= r.bottom() + 6; ++y) {
        if (alpha(clear, y) > 0.5) {
            bottom = y;
            if (top < 0) {
                top = y;
            }
        }
    }
    const int t = bottom - top + 1;
    std::printf("info %s: nose x=%d, edges y=%d..%d (%d px thick, turned for %s)\n", qPrintable(label), nose, top, bottom, t, qPrintable(side));
    if (top < 0 || t < 8) {
        check("snapshot", false, QStringLiteral("no straight run at x=%1").arg(clear));
        return 0;
    }

    // (b) The straight edges, along 9 px: each lies on a pixel boundary. Its
    // position is read from the coverage across it (from a row clear
    // outside, one row further per empty share of a row), so an edge drawn
    // half a pixel off reads x.5 however it is anti-aliased, while a
    // renderer's narrow ramp across a whole-pixel edge (Qt's curve renderer
    // on Ubuntu 26.04: 0.11 outside, 0.91 inside) still reads whole. At most
    // two partly covered rows per edge.
    QStringList soft;
    double worst = 0;
    for (int x = clear - 4; x <= clear + 4; ++x) {
        double eTop = top - 3, eBottom = bottom - 2;
        int partTop = 0, partBottom = 0;
        for (int y = top - 3; y < top + 2; ++y) {
            eTop += 1 - alpha(x, y);
            partTop += partial(alpha(x, y)) ? 1 : 0;
        }
        for (int y = bottom - 2; y < bottom + 4; ++y) {
            eBottom += alpha(x, y);
            partBottom += partial(alpha(x, y)) ? 1 : 0;
        }
        const double offTop = std::abs(eTop - std::round(eTop)), offBottom = std::abs(eBottom - std::round(eBottom));
        worst = std::max({worst, offTop, offBottom});
        if (offTop > 0.15 || offBottom > 0.15 || partTop > 2 || partBottom > 2) {
            soft << QStringLiteral("x=%1: edges at %2 and %3, %4+%5 partly covered rows (%6,%7=%8 %6,%9=%10)")
                        .arg(x)
                        .arg(eTop, 0, 'f', 2)
                        .arg(eBottom, 0, 'f', 2)
                        .arg(partTop)
                        .arg(partBottom)
                        .arg(x)
                        .arg(top - 1)
                        .arg(alpha(x, top - 1), 0, 'f', 2)
                        .arg(top)
                        .arg(alpha(x, top), 0, 'f', 2);
        }
    }
    check("straight-edges", soft.isEmpty(),
          soft.isEmpty() ? QStringLiteral("on whole pixels (within %1 px)").arg(worst, 0, 'f', 2) : soft.mid(0, 3).join(QStringLiteral("; ")));

    // (a) The round end: a semicircle of radius t / 2 centred on the band's
    // middle line. Each row's covered length from the straight column is
    // the straight part plus the circle's half-chord there; the straight
    // part is measured on the middle row. The two rows at each long edge,
    // where the circle meets them almost flat, are left out.
    const double R = t / 2.0;
    const double mid = top + R;
    const auto covered = [&](int y) {
        double sum = 0;
        for (int x = clear; x <= nose + 3; ++x) {
            sum += alpha(x, y);
        }
        return sum;
    };
    const int ym = int(std::floor(mid - 0.5)); // a middle row
    const double dm = std::abs(ym + 0.5 - mid);
    const double straight = covered(ym) - std::sqrt(std::max(0.0, R * R - dm * dm));
    QStringList off, flat, shown;
    int rows = 0, softRows = 0;
    for (int y = top + 2; y <= bottom - 2; ++y) {
        const double d = std::abs(y + 0.5 - mid);
        const double want = straight + std::sqrt(std::max(0.0, R * R - d * d));
        const double got = covered(y);
        shown << QString::number(got - straight, 'f', 1);
        if (std::abs(got - want) > 0.6) {
            off << QStringLiteral("row %1 %2 vs %3").arg(y).arg(got - straight, 0, 'f', 2).arg(want - straight, 0, 'f', 2);
        }
        bool hasPartial = false;
        for (int x = clear; x <= nose + 3; ++x) {
            hasPartial = hasPartial || partial(alpha(x, y));
        }
        ++rows;
        softRows += hasPartial ? 1 : 0;
        if (!hasPartial && d >= 0.7 * R && d <= R - 1) {
            flat << QStringLiteral("row %1 has no partly covered pixel").arg(y);
        }
    }
    if (softRows < 0.8 * rows) {
        flat << QStringLiteral("only %1 of %2 rows anti-aliased").arg(softRows).arg(rows);
    }
    std::printf("info %s round end, half-chords by row (radius %.1f): %s\n", qPrintable(label), R, qPrintable(shown.join(QLatin1Char(' '))));
    check("round-end", off.isEmpty(), off.isEmpty() ? QStringLiteral("a semicircle") : off.mid(0, 4).join(QStringLiteral("; ")));
    check("round-aa", flat.isEmpty(), flat.isEmpty() ? QStringLiteral("anti-aliased, %1 of %2 rows").arg(softRows).arg(rows) : flat.mid(0, 4).join(QStringLiteral("; ")));

    // (c) The ticks: a row just inside the inner edge, on the side with ticks.
    QString tickInfo;
    bool ticksOk = false;
    for (const int y : {top + 3, bottom - 3}) {
        const int from = std::max(0, r.left() + 2), to = nose - qRound(0.5 * t) - 4;
        if (to - from < 12) {
            continue;
        }
        QList<int> lum;
        for (int x = from; x <= to; ++x) {
            lum << qGray(img.pixel(x, y));
        }
        QList<int> sorted = lum;
        std::sort(sorted.begin(), sorted.end());
        const int ground = sorted[sorted.size() / 2];
        QList<int> starts;
        for (qsizetype i = 0; i < lum.size(); ++i) {
            const bool on = std::abs(lum[i] - ground) > 8;
            const bool before = i > 0 && std::abs(lum[i - 1] - ground) > 8;
            if (on && !before) {
                starts << from + int(i);
            }
        }
        if (starts.size() < 3) {
            continue;
        }
        QList<int> gaps;
        for (qsizetype i = 1; i < starts.size(); ++i) {
            gaps << starts[i] - starts[i - 1];
        }
        const auto [lo, hi] = std::minmax_element(gaps.begin(), gaps.end());
        QStringList g;
        for (int v : gaps) {
            g << QString::number(v);
        }
        tickInfo = QStringLiteral("row %1: gaps %2").arg(y).arg(g.join(QLatin1Char(' ')));
        ticksOk = *hi - *lo == 0;
        break;
    }
    check("ticks-even", ticksOk, tickInfo.isEmpty() ? QStringLiteral("no ticks found") : tickInfo);

    // The tip over the sticky note's cream, for a person to look at.
    if (argc > 5) {
        const QString prefix = QString::fromLocal8Bit(argv[5]);
        const QRect crop(nose - t - 8, top - 4, t + 14, t + 8);
        QImage over(crop.size(), QImage::Format_ARGB32);
        over.fill(QColor(0xf7, 0xea, 0xc0));
        QPainter(&over).drawImage(0, 0, img.copy(crop));
        over.save(prefix + QStringLiteral("-1x.png"));
        over.scaled(crop.size() * 8, Qt::IgnoreAspectRatio, Qt::FastTransformation).save(prefix + QStringLiteral("-8x-nearest.png"));
        over.scaled(crop.size() * 8, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).save(prefix + QStringLiteral("-8x-smooth.png"));
    }
    return 0;
}
