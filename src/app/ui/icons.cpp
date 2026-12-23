// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/icons.h"
#include "core/formats/qinkdoc.h"

#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QPixmapCache>
#include <QSvgRenderer>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace
{

// The Breeze text, accent and negative colours in the bundled icons, which QInk replaces.
constexpr char BreezeTextColor[] = "#232629";
constexpr char BreezeAccentColor[] = "#3daee9";
constexpr char BreezeNegativeColor[] = "#da4453";

// The colours of an icon in a mode, from the application's palette: its lines, and the accent
// that marks a part of some icons (as Breeze's own theme takes the desktop's accent colour).
// Breeze's red, which the palette has nothing for, stays, but in the modes of one colour.
struct IconColors {
    QColor foreground;
    QColor accent;
    QColor negative; // delete and remove
};

IconColors iconColors(QIcon::Mode mode)
{
    const QPalette palette = QGuiApplication::palette();
    switch (mode) {
    case QIcon::Disabled: {
        const QColor color = palette.color(QPalette::Disabled, QPalette::WindowText);
        return {color, color, color};
    }
    case QIcon::Selected: {
        const QColor color = palette.color(QPalette::Active, QPalette::HighlightedText);
        return {color, color, color};
    }
    case QIcon::Normal:
    case QIcon::Active:
        break;
    }
    return {palette.color(QPalette::Active, QPalette::WindowText), palette.color(QPalette::Active, QPalette::Highlight), QColor(BreezeNegativeColor)};
}

// An icon drawn on demand in the colours of the mode it is shown in. Its pixmaps are cached by
// size and colours, so a palette change draws them anew.
class PaletteIconEngine final : public QIconEngine
{
public:
    using Draw = std::function<void(QPainter &painter, const QRectF &rect, const IconColors &colors)>;

    PaletteIconEngine(QString id, Draw draw)
        : m_id(std::move(id))
        , m_draw(std::move(draw))
    {
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State) override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        m_draw(*painter, QRectF(rect), iconColors(mode));
        painter->restore();
    }

    // Qt asks for the pixmap in device pixels, at the size times the display scale.
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        const IconColors colors = iconColors(mode);
        const QString key = QStringLiteral("qink-icon:%1:%2x%3:%4:%5:%6")
                                .arg(m_id)
                                .arg(size.width())
                                .arg(size.height())
                                .arg(colors.foreground.rgba(), 8, 16, QLatin1Char('0'))
                                .arg(colors.accent.rgba(), 8, 16, QLatin1Char('0'))
                                .arg(colors.negative.rgba(), 8, 16, QLatin1Char('0'));
        QPixmap pixmap;
        if (QPixmapCache::find(key, &pixmap)) {
            return pixmap;
        }
        pixmap = QPixmap(size);
        pixmap.fill(Qt::transparent);
        {
            QPainter painter(&pixmap);
            paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        }
        QPixmapCache::insert(key, pixmap);
        return pixmap;
    }

    QIconEngine *clone() const override
    {
        return new PaletteIconEngine(m_id, m_draw);
    }

    QString key() const override
    {
        return QStringLiteral("QInkPaletteIcon");
    }

private:
    QString m_id;
    Draw m_draw;
};

QByteArray bundledSvg(const QString &name)
{
    static QHash<QString, QByteArray> files;
    auto it = files.find(name);
    if (it == files.end()) {
        QFile file(QStringLiteral(":/toolbar/%1.svg").arg(name));
        it = files.insert(name, file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray());
    }
    return it.value();
}

} // namespace

namespace Icons
{

QIcon themed(const QString &name)
{
    // Only the theme's icon of this very name: where a theme has none, Qt takes the icon of the
    // name without its last part, which shows draw-arrow for draw-arrow-double and go-down for
    // go-down-add-page. QInk's own shows instead.
    const QIcon icon = QIcon::fromTheme(name);
    return !icon.isNull() && icon.name() == name ? icon : bundled(name);
}

QIcon bundled(const QString &name)
{
    return QIcon(new PaletteIconEngine(QStringLiteral("bundled:") + name, [name](QPainter &painter, const QRectF &rect, const IconColors &colors) {
        QByteArray svg = bundledSvg(name);
        svg.replace(BreezeTextColor, colors.foreground.name(QColor::HexRgb).toLatin1());
        svg.replace(BreezeAccentColor, colors.accent.name(QColor::HexRgb).toLatin1());
        svg.replace(BreezeNegativeColor, colors.negative.name(QColor::HexRgb).toLatin1());
        QSvgRenderer renderer(svg);
        renderer.setAspectRatioMode(Qt::KeepAspectRatio);
        // A palette colour may be translucent, which an SVG colour cannot be.
        painter.setOpacity(colors.foreground.alphaF());
        renderer.render(&painter, rect);
    }));
}

QIcon colorSwatch(const QColor &color)
{
    return QIcon(
        new PaletteIconEngine(QStringLiteral("color:") + color.name(QColor::HexArgb), [color](QPainter &painter, const QRectF &rect, const IconColors &colors) {
            // A thin ring in the text colour shows white on a light toolbar and black on a dark one.
            const qreal outline = rect.width() / 24.0;
            const qreal diameter = rect.width() * 18.0 / 24.0;
            QRectF circle(0.0, 0.0, diameter, diameter);
            circle.moveCenter(rect.center());
            painter.setPen(QPen(colors.foreground, outline));
            painter.setBrush(color);
            painter.drawEllipse(circle);
        }));
}

QIcon penWidth(qreal width)
{
    return QIcon(new PaletteIconEngine(QStringLiteral("width:%1").arg(width), [width](QPainter &painter, const QRectF &rect, const IconColors &colors) {
        // Grows with the square root of the width, so that both the finest (0.42) and the
        // thickest (5.67) pens are told apart and fit.
        const qreal diameter = std::min(rect.width(), rect.width() * 0.33 * std::sqrt(width));
        QRectF dot(0.0, 0.0, diameter, diameter);
        dot.moveCenter(rect.center());
        painter.setPen(Qt::NoPen);
        painter.setBrush(colors.foreground);
        painter.drawEllipse(dot);
    }));
}

QIcon linePattern(const QVector<qreal> &pattern)
{
    QStringList lengths;
    for (const qreal length : pattern) {
        lengths.append(QString::number(length));
    }
    const auto draw = [pattern](QPainter &painter, const QRectF &rect, const IconColors &colors) {
        // Diagonally across, with round ends, as Stroke::paint draws a stroke.
        QPen pen(colors.foreground, rect.width() / 12.0);
        if (pattern != QInkDoc::solidLinePattern) {
            pen.setDashPattern(pattern);
        }
        pen.setCapStyle(Qt::RoundCap);
        painter.setPen(pen);
        const qreal margin = rect.width() / 8.0;
        painter.drawLine(QPointF(rect.left() + margin, rect.bottom() - margin), QPointF(rect.right() - margin, rect.top() + margin));
    };
    return QIcon(new PaletteIconEngine(QStringLiteral("pattern:") + lengths.join(QLatin1Char(',')), draw));
}

QIcon shapeFill(int fill)
{
    const auto draw = [fill](QPainter &painter, const QRectF &rect, const IconColors &colors) {
        // A square drawn as a shape is: its inside as see-through as the fill, under its outline.
        const qreal width = rect.width() / 12.0;
        const qreal margin = rect.width() / 6.0;
        const QRectF square = rect.adjusted(margin, margin, -margin, -margin);
        if (fill >= 0) {
            QColor inside = colors.foreground;
            inside.setAlphaF(inside.alphaF() * fill / 255.0);
            painter.fillRect(square, inside);
        }
        painter.setPen(QPen(colors.foreground, width));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(square);
    };
    return QIcon(new PaletteIconEngine(QStringLiteral("fill:") + QString::number(fill), draw));
}

} // namespace Icons
