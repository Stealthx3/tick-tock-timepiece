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
// The side is where the band's outer end is. Writes "check <label>-<name>
// ok|FAIL ..." and "info ..." lines (session.sh appends them to its result):
//   diagonal-aa      each row across both chamfers has a partly covered
//                    pixel (anti-aliased), and its covered length changes by
//                    the same amount from row to row (the edge is straight)
//   straight-edges   the long edges, along a stretch of the band, are each
//                    one whole row: nothing partly covered
//   nose             the blunt nose is one whole column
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

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen"); // no window: only images
    QGuiApplication app(argc, argv);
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
    // Its long edges, on a column clear of the chamfer.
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

    // (b) The straight edges: nothing partly covered across them, along 9 px.
    QStringList soft;
    for (int x = clear - 4; x <= clear + 4; ++x) {
        for (int y = top - 3; y <= bottom + 3; ++y) {
            if (partial(alpha(x, y))) {
                soft << QStringLiteral("%1,%2=%3").arg(x).arg(y).arg(alpha(x, y), 0, 'f', 2);
            }
        }
    }
    check("straight-edges", soft.isEmpty(), soft.isEmpty() ? QStringLiteral("whole rows") : soft.mid(0, 6).join(QLatin1Char(' ')));

    // (b) The nose: its middle stretch is one whole column.
    soft.clear();
    for (int y = top + int(std::ceil(0.3 * t)) + 1; y <= top + int(std::floor(0.7 * t)) - 1; ++y) {
        for (int x = nose - 3; x <= nose + 3; ++x) {
            if (partial(alpha(x, y))) {
                soft << QStringLiteral("%1,%2=%3").arg(x).arg(y).arg(alpha(x, y), 0, 'f', 2);
            }
        }
    }
    check("nose", soft.isEmpty(), soft.isEmpty() ? QStringLiteral("whole column") : soft.mid(0, 6).join(QLatin1Char(' ')));

    // (a) The chamfers: each row has a partly covered pixel, and its covered
    // length steps evenly row to row (the slope; an aliased edge steps by
    // whole pixels). The first and last row, at the corners, are left out.
    const int rise = int(std::floor(0.3 * t));
    QStringList rows, bad;
    for (const int dir : {1, -1}) {
        const QString which = dir > 0 ? QStringLiteral("upper") : QStringLiteral("lower");
        QList<double> lengths;
        for (int i = 1; i < rise; ++i) {
            const int y = dir > 0 ? top + i : bottom - i;
            double sum = 0;
            bool hasPartial = false;
            for (int x = clear; x <= nose + 3; ++x) {
                sum += alpha(x, y);
                hasPartial = hasPartial || (alpha(x, y) > 0.1 && alpha(x, y) < 0.9);
            }
            lengths << sum;
            if (!hasPartial) {
                bad << QStringLiteral("row %1 has no partly covered pixel").arg(y);
            }
        }
        if (lengths.size() < 3) {
            bad << QStringLiteral("only %1 chamfer rows").arg(lengths.size());
            continue;
        }
        const double mean = (lengths.last() - lengths.first()) / (lengths.size() - 1);
        QStringList steps;
        for (qsizetype i = 1; i < lengths.size(); ++i) {
            const double step = lengths[i] - lengths[i - 1];
            steps << QString::number(step, 'f', 2);
            if (std::abs(step - mean) > 0.35) {
                bad << QStringLiteral("%1 chamfer step %2 vs %3").arg(which).arg(step, 0, 'f', 2).arg(mean, 0, 'f', 2);
            }
        }
        rows << QStringLiteral("%1 %2").arg(which, steps.join(QLatin1Char(' ')));
    }
    std::printf("info %s chamfer steps: %s\n", qPrintable(label), qPrintable(rows.join(QStringLiteral("; "))));
    check("diagonal-aa", bad.isEmpty(), bad.isEmpty() ? QStringLiteral("anti-aliased, even") : bad.mid(0, 4).join(QStringLiteral("; ")));

    // (c) The ticks: a row just inside the inner edge, on the side with ticks.
    QString tickInfo;
    bool ticksOk = false;
    for (const int y : {top + 3, bottom - 3}) {
        const int from = std::max(0, r.left() + 2), to = nose - qRound(0.8 * t) - 2;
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
        const QRect crop(nose - qRound(0.8 * t) - 8, top - 4, qRound(0.8 * t) + 14, t + 8);
        QImage over(crop.size(), QImage::Format_ARGB32);
        over.fill(QColor(0xf7, 0xea, 0xc0));
        QPainter(&over).drawImage(0, 0, img.copy(crop));
        over.save(prefix + QStringLiteral("-1x.png"));
        over.scaled(crop.size() * 8, Qt::IgnoreAspectRatio, Qt::FastTransformation).save(prefix + QStringLiteral("-8x-nearest.png"));
        over.scaled(crop.size() * 8, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).save(prefix + QStringLiteral("-8x-smooth.png"));
    }
    return 0;
}
