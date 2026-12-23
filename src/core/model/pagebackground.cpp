// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: The Xournal++ developers (the drawing of the papers)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The papers are drawn as Xournal++ 1.3.8 draws them (src/core/view/background/ in its sources,
// GPL-2.0-or-later, by the Xournal++ developers): the same lengths, defaults, colours, line caps
// and index arithmetic, with QPainter where it has cairo.

#include "core/model/pagebackground.h"
#include "core/model/page.h"

#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace QInkDoc
{

namespace
{

// Xournal++'s colours (Colors::xopp_* in its util/Color.h).
const QColor Silver(0xbd, 0xbd, 0xbd);
const QColor DarkSlateGray(0x43, 0x43, 0x43);
const QColor DodgerBlue(0x40, 0xa0, 0xff);
const QColor DeepPink(0xff, 0x00, 0x80);
const QColor MidnightBlue(0x22, 0x00, 0x80);

// Ruled and staves: the space left free at the top and the bottom of the page.
constexpr qreal HeaderSize = 80.0;
constexpr qreal FooterSize = 60.0;
// Staves.
constexpr qreal StavesMargin = 50.0;
constexpr qreal StavesSpacing = 40.0; // between two staves
constexpr qreal StaffLinesSpacing = 5.0; // between the lines of a staff
// A spacing below this is no spacing: it would draw more lines than a page can show.
constexpr qreal MinimumSpacing = 1.0;

struct StyleName {
    PageBackground::Style style;
    const char *name;
};
constexpr StyleName StyleNames[] = {
    {PageBackground::Style::Plain, "plain"},
    {PageBackground::Style::Ruled, "ruled"},
    {PageBackground::Style::Lined, "lined"},
    {PageBackground::Style::Staves, "staves"},
    {PageBackground::Style::Graph, "graph"},
    {PageBackground::Style::Dotted, "dotted"},
    {PageBackground::Style::IsoDotted, "isodotted"},
    {PageBackground::Style::IsoGraph, "isograph"},
};

// Xournal++'s PlainBackgroundView::getIndexBounds: the first and last line numbers whose lines,
// step apart from 0, lie within min and max and at least margin inside 0 and length.
std::pair<int, int> indexBounds(qreal min, qreal max, qreal step, qreal margin, qreal length)
{
    // No length, width or spacing is past a page's longest side (usable()): these are ints.
    return {static_cast<int>(std::ceil(std::max(min, margin) / step)), static_cast<int>(std::floor(std::min(max, length - margin) / step))};
}

// The most dots drawn on a page. A crafted file may ask for one at each point of a page of 200
// inches: 200 million, minutes of drawing.
constexpr qreal MostDots = 2e6;

// A spacing for dots, made so many times wider that they are not more than MostDots, areaOfDot being
// the part of the page each has at a spacing of 1.
qreal spacingForDots(qreal spacing, QSizeF page, qreal areaOfDot)
{
    const qreal dots = page.width() * page.height() / (areaOfDot * spacing * spacing);
    return dots > MostDots ? spacing * std::ceil(std::sqrt(dots / MostDots)) : spacing;
}

// Whether a length of a paper's settings can be used: none is longer than a page can be.
bool usable(std::optional<qreal> length)
{
    return length && std::abs(*length) <= Page::MaxSide;
}

// A number at the start of a value, as an istringstream reads one: "24abc" is 24.
std::optional<qreal> leadingNumber(const QString &text)
{
    static const QRegularExpression pattern(QStringLiteral("^\\s*([+-]?(?:\\d+\\.?\\d*|\\.\\d+)(?:[eE][+-]?\\d+)?)"));
    const QRegularExpressionMatch match = pattern.match(text);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    bool ok = false;
    const qreal number = QLocale::c().toDouble(match.captured(1), &ok);
    if (!ok || !std::isfinite(number)) {
        return std::nullopt;
    }
    return number;
}

// Round dots of a diameter, each filled on its own: far quicker in Qt than one path of them all.
void fillDots(QPainter &painter, const QList<QPointF> &centres, const QColor &color, qreal diameter)
{
    if (diameter <= 0.0 || centres.isEmpty()) {
        return;
    }
    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    const qreal radius = diameter / 2.0;
    for (const QPointF &centre : centres) {
        painter.drawEllipse(centre, radius, radius);
    }
    painter.restore();
}

void strokeLines(QPainter &painter, const QPainterPath &path, const QColor &color, qreal width, Qt::PenCapStyle cap)
{
    if (width <= 0.0 || path.isEmpty()) {
        return; // as cairo, which draws nothing at width 0; Qt would draw a pixel wide
    }
    QPen pen(color, width, Qt::SolidLine, cap, Qt::MiterJoin);
    painter.strokePath(path, pen);
}

}

PageBackground PageBackground::fromXournal(QStringView style, QStringView config)
{
    PageBackground background;
    for (const StyleName &name : StyleNames) {
        if (style == QLatin1StringView(name.name)) {
            background.style = name.style;
        }
    }
    // As Xournal++'s BackgroundConfig: parts between commas, each a key and a value at its last
    // "=". A part without one is no setting, but is kept, with a null value, to be written back.
    for (QStringView part : config.split(u',')) {
        const qsizetype equals = part.lastIndexOf(u'=');
        if (equals < 0) {
            if (!part.isEmpty()) {
                background.config.append({part.toString(), QString()});
            }
            continue;
        }
        QString value = part.sliced(equals + 1).toString();
        if (value.isNull()) {
            value = QLatin1StringView(""); // "k=": an empty value, not a part without "="
        }
        background.config.append({part.first(equals).toString(), value});
    }
    return background;
}

QString PageBackground::styleName() const
{
    for (const StyleName &name : StyleNames) {
        if (name.style == style) {
            return QString::fromLatin1(name.name);
        }
    }
    return QStringLiteral("plain");
}

QString PageBackground::configString() const
{
    QStringList parts;
    for (const auto &[key, value] : config) {
        parts.append(value.isNull() ? key : key + u'=' + value);
    }
    return parts.join(u',');
}

std::optional<QString> PageBackground::value(QStringView key) const
{
    // The last one, as Xournal++ keeps the last of a key given twice; a part without "=" is none.
    for (auto it = config.crbegin(); it != config.crend(); ++it) {
        if (it->first == key && !it->second.isNull()) {
            return it->second;
        }
    }
    return std::nullopt;
}

void PageBackground::setValue(const QString &key, const QString &value)
{
    for (auto it = config.rbegin(); it != config.rend(); ++it) {
        if (it->first == key && !it->second.isNull()) {
            it->second = value;
            return;
        }
    }
    config.append({key, value});
}

std::optional<qreal> PageBackground::number(QStringView key) const
{
    const std::optional<QString> text = value(key);
    return text ? leadingNumber(*text) : std::nullopt;
}

std::optional<int> PageBackground::integer(QStringView key) const
{
    const std::optional<qreal> read = number(key);
    if (!read || std::abs(*read) > 1e9) {
        return std::nullopt;
    }
    return static_cast<int>(std::trunc(*read)); // "5.5" is 5, as an int is read
}

std::optional<QColor> PageBackground::color(QStringView key) const
{
    const std::optional<QString> text = value(key);
    if (!text) {
        return std::nullopt;
    }
    // AARRGGBB in hex, with or without 0x, as std::hex reads it. The alpha is not used: Xournal++
    // draws the lines opaque.
    static const QRegularExpression pattern(QStringLiteral("^\\s*(?:0[xX])?([0-9a-fA-F]{1,8})(?![0-9a-fA-F])"));
    const QRegularExpressionMatch match = pattern.match(*text);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    const uint argb = match.captured(1).toUInt(nullptr, 16);
    return QColor::fromRgb(QRgb(argb | 0xff000000u));
}

bool PageBackground::isLight(const QColor &color)
{
    return color.red() + color.green() + color.blue() > 0x180;
}

qreal PageBackground::spacing() const
{
    qreal fallback = 0.0;
    switch (style) {
    case Style::Ruled:
    case Style::Lined:
        fallback = 24.0;
        break;
    case Style::Graph:
    case Style::Dotted:
    case Style::IsoDotted:
    case Style::IsoGraph:
        fallback = 14.17; // 5 mm
        break;
    case Style::Plain:
    case Style::Staves:
        return 0.0;
    }
    const std::optional<qreal> read = number(u"r1");
    return usable(read) && *read >= MinimumSpacing ? *read : fallback;
}

qreal PageBackground::lineWidth() const
{
    const qreal fallback = style == Style::Dotted || style == Style::IsoDotted ? 1.5 : style == Style::IsoGraph ? 1.0 : 0.5;
    const std::optional<qreal> read = number(u"lw");
    return usable(read) && *read >= 0.0 ? *read : fallback;
}

qreal PageBackground::margin() const
{
    const qreal fallback = style == Style::Lined ? 72.0 : 0.0; // an inch; negative from the right
    const std::optional<qreal> read = number(u"m1");
    return usable(read) ? *read : fallback;
}

bool PageBackground::roundMargin() const
{
    return integer(u"rm").value_or(0) != 0;
}

int PageBackground::boldInterval() const
{
    const std::optional<int> read = integer(u"bli");
    return read && *read > 0 ? *read : 0;
}

qreal PageBackground::boldLineWidth() const
{
    const std::optional<qreal> read = number(u"blw");
    return usable(read) && *read >= 0.0 ? *read : 1.5;
}

QColor PageBackground::lineColor(const QColor &pageColor) const
{
    const bool light = isLight(pageColor);
    QColor fallback = light ? Silver : DarkSlateGray;
    if (style == Style::Ruled || style == Style::Lined) {
        fallback = light ? DodgerBlue : DarkSlateGray;
    } else if (style == Style::Staves) {
        fallback = light ? QColor(Qt::black) : QColor(Qt::white);
    }
    return color(light ? u"f1" : u"af1").value_or(fallback);
}

QColor PageBackground::marginColor(const QColor &pageColor) const
{
    const bool light = isLight(pageColor);
    return color(light ? u"f2" : u"af2").value_or(light ? DeepPink : MidnightBlue);
}

void PageBackground::setSpacing(qreal points)
{
    setValue(QStringLiteral("r1"), QString::number(points, 'g', 6));
}

void PageBackground::setLineColor(const QColor &color, const QColor &pageColor)
{
    const QString argb = QStringLiteral("0x%1").arg(color.rgb() | 0xff000000u, 8, 16, QLatin1Char('0'));
    setValue(isLight(pageColor) ? QStringLiteral("f1") : QStringLiteral("af1"), argb);
}

void PageBackground::paint(QPainter &painter, QSizeF pageSize, const QColor &pageColor, QRectF region) const
{
    const qreal pageWidth = pageSize.width();
    const qreal pageHeight = pageSize.height();
    const QRectF page(QPointF(0.0, 0.0), pageSize);
    // Cairo's clip extents in Xournal++.
    const QRectF clip = region.isNull() ? page : region.intersected(page);
    if (clip.isEmpty()) {
        return;
    }
    painter.save();
    painter.setClipRect(clip, Qt::IntersectClip);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(clip, pageColor); // PlainBackgroundView

    qreal minX = clip.left();
    qreal maxX = clip.right();
    qreal minY = clip.top();
    qreal maxY = clip.bottom();
    const qreal lw = lineWidth();
    const QColor foreground = lineColor(pageColor);
    QPainterPath path;

    switch (style) {
    case Style::Plain:
        break;

    case Style::Ruled:
    case Style::Lined: {
        // RuledBackgroundView
        const qreal lineSpacing = spacing();
        const auto [first, last] =
            indexBounds(minY - HeaderSize - 0.5 * lw, maxY - HeaderSize + 0.5 * lw, lineSpacing, 0.0, pageHeight - HeaderSize - FooterSize);
        for (int i = first; i <= last; ++i) {
            path.moveTo(minX, HeaderSize + i * lineSpacing);
            path.lineTo(maxX, HeaderSize + i * lineSpacing);
        }
        strokeLines(painter, path, foreground, lw, Qt::FlatCap);
        if (style == Style::Lined) {
            // LinedBackgroundView: the margin line, from top to bottom.
            qreal x = margin();
            if (x < 0) {
                x += pageWidth;
            }
            QPainterPath marginLine;
            marginLine.moveTo(x, 0.0);
            marginLine.lineTo(x, pageHeight);
            strokeLines(painter, marginLine, marginColor(pageColor), lw, Qt::FlatCap);
        }
        break;
    }

    case Style::Staves: {
        // StavesBackgroundView
        const qreal staffHeight = lw + 4 * StaffLinesSpacing;
        const qreal betweenStaves = StavesSpacing + staffHeight + 4 * lw;
        const auto [first, last] =
            indexBounds(minY - HeaderSize - staffHeight, maxY + 0.5 * lw - HeaderSize, betweenStaves, 0.0, pageHeight - HeaderSize - FooterSize);
        for (int i = first; i <= last; ++i) {
            const qreal offset = HeaderSize + i * betweenStaves;
            for (int line = 0; line < 5; ++line) {
                const qreal y = offset + line * StaffLinesSpacing;
                path.moveTo(StavesMargin, y);
                path.lineTo(pageWidth - StavesMargin, y);
            }
            path.lineTo(pageWidth - StavesMargin, offset);
            path.moveTo(StavesMargin, offset);
            path.lineTo(StavesMargin, offset + 4 * StaffLinesSpacing);
        }
        strokeLines(painter, path, foreground, lw, Qt::SquareCap);
        break;
    }

    case Style::Graph: {
        // GraphBackgroundView
        const qreal squareSize = spacing();
        const qreal marginWidth = margin();
        const int bold = boldInterval();
        const qreal boldWidth = boldLineWidth();
        if (marginWidth > 0.0) {
            minX = std::max(minX, marginWidth);
            maxX = std::min(maxX, pageWidth - marginWidth);
            minY = std::max(minY, marginWidth);
            maxY = std::min(maxY, pageHeight - marginWidth);
        }
        const qreal halfLineWidth = 0.5 * (bold > 0 ? boldWidth : lw);
        const qreal clearance = std::max(marginWidth, halfLineWidth);
        const auto [firstX, lastX] = indexBounds(minX - halfLineWidth, maxX + halfLineWidth, squareSize, clearance, pageWidth);
        const auto [firstY, lastY] = indexBounds(minY - halfLineWidth, maxY + halfLineWidth, squareSize, clearance, pageHeight);
        if (marginWidth > 0.0 && roundMargin()) {
            const auto [pageFirstX, pageLastX] =
                indexBounds(marginWidth - halfLineWidth, pageWidth - marginWidth + halfLineWidth, squareSize, clearance, pageWidth);
            const auto [pageFirstY, pageLastY] =
                indexBounds(marginWidth - halfLineWidth, pageHeight - marginWidth + halfLineWidth, squareSize, clearance, pageHeight);
            minX = std::max(minX, squareSize * pageFirstX);
            maxX = std::min(maxX, squareSize * pageLastX);
            minY = std::max(minY, squareSize * pageFirstY);
            maxY = std::min(maxY, squareSize * pageLastY);
        }
        // The lines whose number is (bold) or is not (thin) a multiple of the bold interval; all
        // of them without bold lines.
        const auto lines = [&](bool boldOnes) {
            QPainterPath lines;
            const auto wanted = [&](int i) {
                return bold <= 0 || (i % bold == 0) == boldOnes;
            };
            if (minY < maxY) {
                for (int i = firstX; i <= lastX; ++i) {
                    if (wanted(i)) {
                        lines.moveTo(i * squareSize, minY);
                        lines.lineTo(i * squareSize, maxY);
                    }
                }
            }
            if (minX < maxX) {
                for (int i = firstY; i <= lastY; ++i) {
                    if (wanted(i)) {
                        lines.moveTo(minX, i * squareSize);
                        lines.lineTo(maxX, i * squareSize);
                    }
                }
            }
            return lines;
        };
        strokeLines(painter, lines(false), foreground, lw, Qt::SquareCap);
        if (bold > 0) {
            strokeLines(painter, lines(true), foreground, boldWidth, Qt::SquareCap);
        }
        break;
    }

    case Style::Dotted: {
        // DottedBackgroundView: round dots, a zero-length line with round caps there, a filled
        // circle here.
        const qreal squareSize = spacingForDots(spacing(), pageSize, 1.0);
        const qreal halfLineWidth = 0.5 * lw;
        const auto [firstX, lastX] = indexBounds(minX - halfLineWidth, maxX + halfLineWidth, squareSize, halfLineWidth, pageWidth);
        const auto [firstY, lastY] = indexBounds(minY - halfLineWidth, maxY + halfLineWidth, squareSize, halfLineWidth, pageHeight);
        QList<QPointF> dots;
        for (int i = firstX; i <= lastX; ++i) {
            for (int j = firstY; j <= lastY; ++j) {
                dots.append(QPointF(i * squareSize, j * squareSize));
            }
        }
        fillDots(painter, dots, foreground, lw);
        break;
    }

    case Style::IsoDotted:
    case Style::IsoGraph: {
        // BaseIsometricBackgroundView
        // Two dots, one at a corner of each of two triangles, in a box of two columns by two rows.
        const qreal areaOfDot = std::sqrt(3.0) / 2.0;
        const qreal triangleSize = style == Style::IsoDotted ? spacingForDots(spacing(), pageSize, areaOfDot) : spacing();
        const qreal xstep = std::sqrt(3.0) / 2.0 * triangleSize;
        const qreal ystep = triangleSize / 2.0;
        const qreal isoMargin = triangleSize;
        int cols = static_cast<int>(std::floor((pageWidth - 2 * isoMargin) / xstep));
        int rows = static_cast<int>(std::floor((pageHeight - 2 * isoMargin) / ystep));
        const qreal contentWidth = cols * xstep;
        const qreal contentHeight = rows * ystep;
        qreal xOffset = (pageWidth - contentWidth) / 2;
        qreal yOffset = (pageHeight - contentHeight) / 2;
        const qreal halfLineWidth = 0.5 * lw;
        auto [firstX, lastX] = indexBounds(minX - halfLineWidth - xstep - xOffset, maxX + halfLineWidth + xstep - xOffset, xstep, 0.0, contentWidth);
        auto [firstY, lastY] = indexBounds(minY - halfLineWidth - ystep - yOffset, maxY + halfLineWidth + ystep - yOffset, ystep, 0.0, contentHeight);
        if ((firstY + firstX) % 2) {
            // The painted part starts with /\/\… above \/\/…, as the whole grid does.
            if (firstX) {
                --firstX;
            } else {
                --firstY;
            }
        }
        xOffset += firstX * xstep;
        yOffset += firstY * ystep;
        cols = lastX - firstX;
        rows = lastY - firstY;

        if (style == Style::IsoDotted) {
            // IsoDottedBackgroundView::paintGrid
            QList<QPointF> dots;
            for (int col = 0; col <= cols; ++col) {
                const qreal x = col * xstep;
                const bool evenCol = col % 2 == 0;
                const qreal yoffset = evenCol ? ystep : 0.0;
                const int rowsInCol = evenCol ? rows - 2 : rows;
                for (int row = 0; row <= rowsInCol; row += 2) {
                    dots.append(QPointF(xOffset + x, yOffset + yoffset + row * ystep));
                }
            }
            fillDots(painter, dots, foreground, lw);
            break;
        }

        // IsoGraphBackgroundView::paintGrid. Its round caps are drawn as flat ends with a dot on
        // each: the same, and many times quicker in Qt, whose round caps leave its fast line path.
        QList<QPointF> ends;
        const auto drawLine = [&](qreal x1, qreal y1, qreal x2, qreal y2) {
            path.moveTo(xOffset + x1, yOffset + y1);
            path.lineTo(xOffset + x2, yOffset + y2);
            ends.append(QPointF(xOffset + x1, yOffset + y1));
            ends.append(QPointF(xOffset + x2, yOffset + y2));
        };
        const qreal gridWidth = cols * xstep;
        const qreal gridHeight = rows * ystep;
        drawLine(0.0, 0.0, gridWidth, 0.0);
        drawLine(0.0, gridHeight, gridWidth, gridHeight);
        for (int col = 0; col <= cols; ++col) {
            const qreal x = col * xstep;
            drawLine(x, 0.0, x, gridHeight);
        }
        const int hdiags = static_cast<int>(std::floor(cols / 2));
        const int vdiags = static_cast<int>(std::floor(rows / 2));
        const int diags = hdiags + vdiags;
        const int hcorr = cols - 2 * hdiags;
        const int vcorr = rows - 2 * vdiags;
        for (int d = 0; d < diags + hcorr * vcorr; ++d) {
            qreal x1 = gridWidth, y1 = 0.0;
            if (d < hdiags) {
                x1 = xstep + d * 2 * xstep;
            } else {
                y1 = ystep + (d - hdiags) * 2 * ystep - hcorr * ystep;
            }
            qreal x2 = 0.0, y2 = gridHeight;
            if (d < vdiags) {
                y2 = ystep + d * 2 * ystep;
            } else {
                x2 = xstep + (d - vdiags) * 2 * xstep - vcorr * xstep;
            }
            drawLine(x1, y1, x2, y2);
        }
        for (int d = 0; d < diags; ++d) {
            qreal x1 = 0.0, y1 = 0.0;
            if (d < hdiags) {
                x1 = gridWidth - (xstep + d * 2 * xstep) - hcorr * xstep;
            } else {
                y1 = ystep + (d - hdiags) * 2 * ystep;
            }
            qreal x2 = gridWidth, y2 = gridHeight;
            if (d < vdiags) {
                y2 = ystep + d * 2 * ystep + hcorr * ystep;
            } else {
                x2 = gridWidth - (xstep + (d - vdiags) * 2 * xstep) + (vcorr - hcorr) * xstep;
            }
            drawLine(x1, y1, x2, y2);
        }
        strokeLines(painter, path, foreground, lw, Qt::FlatCap);
        fillDots(painter, ends, foreground, lw);
        break;
    }
    }
    painter.restore();
}

const QList<PageBackground::Entry> &PageBackground::xournalEntries()
{
    // Xournal++'s pagetemplates.ini.
    static const QList<Entry> entries{
        {"Plain", fromXournal(u"plain", u"")},
        {"Ruled", fromXournal(u"ruled", u"")},
        {"Ruled with vertical line", fromXournal(u"lined", u"")},
        {"Ruled with vertical line on the right", fromXournal(u"lined", u"m1=-72")},
        {"Staves", fromXournal(u"staves", u"")},
        {"Graph", fromXournal(u"graph", u"")},
        {"Dotted", fromXournal(u"dotted", u"")},
        {"Isometric Dotted", fromXournal(u"isodotted", u"")},
        {"Isometric Graph", fromXournal(u"isograph", u"")},
        {"Graph with border", fromXournal(u"graph", u"m1=40,rm=1")},
        {"Graph with border (bold every 5th)", fromXournal(u"graph", u"m1=20,rm=1,bli=5,blw=1")},
    };
    return entries;
}

}
