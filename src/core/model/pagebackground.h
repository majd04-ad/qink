// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PAGEBACKGROUND_H
#define PAGEBACKGROUND_H

#include <QColor>
#include <QList>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <optional>
#include <utility>

class QPainter;

namespace QInkDoc
{

// The paper a page is printed with, as Xournal++ 1.3 has it: one of its styles, and its settings
// (its "config": the spacing, line width, margin, bold lines and colours) by Xournal++'s keys,
// as written. Drawn as Xournal++ draws it, with its defaults where a setting is missing or makes
// no sense.
class PageBackground
{
public:
    enum class Style {
        Plain,
        Ruled,
        Lined,
        Staves,
        Graph,
        Dotted,
        IsoDotted,
        IsoGraph
    };

    Style style = Style::Plain;
    // The settings in the order read, keys QInk does not know included, so that they are written
    // back as they were. A part without "=" has a null value: it is written back, but sets nothing.
    QList<std::pair<QString, QString>> config;

    // From Xournal++'s style name and config string ("k=v,k=v"). A style it does not know is
    // plain.
    static PageBackground fromXournal(QStringView style, QStringView config);
    // Xournal++'s name of the style: "plain", "ruled", …
    QString styleName() const;
    // Xournal++'s config string; empty when there are no settings.
    QString configString() const;
    bool operator==(const PageBackground &) const = default;

    // The settings in effect: the config's, or Xournal++'s default for the style. Lengths in
    // points. The spacing is 0 for the styles that have none (plain, staves).
    qreal spacing() const; // r1
    qreal lineWidth() const; // lw
    qreal margin() const; // m1
    bool roundMargin() const; // rm
    int boldInterval() const; // bli: every so many lines is bold, 0 for none
    qreal boldLineWidth() const; // blw
    // The colour of the lines (f1, or af1 on a dark page) and of the margin line (f2 or af2).
    QColor lineColor(const QColor &pageColor) const;
    QColor marginColor(const QColor &pageColor) const;

    void setSpacing(qreal points);
    // Sets the line colour of a page of that colour: f1 on a light page, af1 on a dark one.
    void setLineColor(const QColor &color, const QColor &pageColor);

    // Paints the paper: the page colour, then the lines or dots, in page coordinates (points),
    // with a painter that maps them to where the page is drawn. Only within region, in page
    // coordinates, or all of the page for a null region.
    void paint(QPainter &painter, QSizeF pageSize, const QColor &pageColor, QRectF region = QRectF()) const;

    // A light page, as Xournal++ tells: red, green and blue together above 0x180.
    static bool isLight(const QColor &color);

    // Xournal++'s Page menu, in its order and with its English names.
    struct Entry;
    static const QList<Entry> &xournalEntries();

private:
    std::optional<QString> value(QStringView key) const;
    void setValue(const QString &key, const QString &value);
    std::optional<qreal> number(QStringView key) const;
    std::optional<int> integer(QStringView key) const;
    std::optional<QColor> color(QStringView key) const;
};

struct PageBackground::Entry {
    const char *name;
    PageBackground background;
};

}

#endif // PAGEBACKGROUND_H
