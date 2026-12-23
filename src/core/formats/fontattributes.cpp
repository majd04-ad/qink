// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/fontattributes.h"
#include "core/formats/numbertext.h"
#include "core/model/page.h"

#include <QXmlStreamAttributes>
#include <QXmlStreamWriter>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace QInkDoc::FontAttributes
{

namespace
{

constexpr int LightestWeight = 1;
constexpr int HeaviestWeight = 1000;
constexpr int NormalStretch = 100;
constexpr int MostStretch = 4000; // as QFont takes

// A font with nothing of the application's font but its family and size: a file's text looks the
// same whatever font the desktop uses.
QFont plainFont()
{
    QFont font;
    font.setWeight(QFont::Normal);
    font.setStyle(QFont::StyleNormal);
    font.setStretch(QFont::AnyStretch);
    font.setUnderline(false);
    font.setStrikeOut(false);
    font.setStyleName(QString());
    return font;
}

void setWeight(QFont &font, int weight)
{
    font.setWeight(static_cast<QFont::Weight>(std::clamp(weight, LightestWeight, HeaviestWeight)));
}

// A weight as Qt 5 counted, from 0 to 99: that of the nearest it had a name for.
int weightOfQt5(int weight)
{
    constexpr std::array<std::pair<int, int>, 9> Weights = {{{0, 100}, {12, 200}, {25, 300}, {50, 400}, {57, 500}, {63, 600}, {75, 700}, {81, 800}, {87, 900}}};
    const auto nearest = std::min_element(Weights.begin(), Weights.end(), [weight](const auto &a, const auto &b) {
        return std::abs(a.first - weight) < std::abs(b.first - weight);
    });
    return nearest->second;
}

void setSize(QFont &font, QStringView text)
{
    if (const std::optional<double> size = NumberText::read(text); isUsableSize(size)) {
        font.setPointSizeF(*size);
    }
}

} // namespace

void write(QXmlStreamWriter &writer, const QFont &font)
{
    writer.writeAttribute(QStringLiteral("family"), font.family());
    // A pixel of a font sized in pixels is a page unit, as a point is.
    writer.writeAttribute(QStringLiteral("size"), QString::number(font.pointSizeF() > 0 ? font.pointSizeF() : font.pixelSize()));
    writer.writeAttribute(QStringLiteral("weight"), QString::number(static_cast<int>(font.weight())));
    if (font.style() != QFont::StyleNormal) {
        writer.writeAttribute(QStringLiteral("slant"), font.style() == QFont::StyleItalic ? QStringLiteral("italic") : QStringLiteral("oblique"));
    }
    if (font.stretch() != QFont::AnyStretch && font.stretch() != NormalStretch) {
        writer.writeAttribute(QStringLiteral("stretch"), QString::number(font.stretch()));
    }
    if (font.underline()) {
        writer.writeAttribute(QStringLiteral("underline"), QStringLiteral("true"));
    }
    if (font.strikeOut()) {
        writer.writeAttribute(QStringLiteral("strikeout"), QStringLiteral("true"));
    }
    if (!font.styleName().isEmpty()) {
        writer.writeAttribute(QStringLiteral("face"), font.styleName());
    }
}

bool isUsableSize(std::optional<double> size)
{
    return size && *size > 0.0 && *size <= Page::MaxSide;
}

QFont read(const QXmlStreamAttributes &attributes)
{
    if (!attributes.hasAttribute(QLatin1String("family")) && !attributes.hasAttribute(QLatin1String("size"))) {
        return fromQtString(attributes.value(QLatin1String("font")));
    }
    QFont font = plainFont();
    if (const QStringView family = attributes.value(QLatin1String("family")); !family.isEmpty()) {
        font.setFamily(family.toString());
    }
    setSize(font, attributes.value(QLatin1String("size")));
    bool ok = false;
    if (const int weight = attributes.value(QLatin1String("weight")).toInt(&ok); ok) {
        setWeight(font, weight);
    }
    const QStringView slant = attributes.value(QLatin1String("slant"));
    font.setStyle(slant == u"italic" ? QFont::StyleItalic : slant == u"oblique" ? QFont::StyleOblique : QFont::StyleNormal);
    if (const int stretch = attributes.value(QLatin1String("stretch")).toInt(&ok); ok && stretch > 0) {
        font.setStretch(std::min(stretch, MostStretch));
    }
    font.setUnderline(attributes.value(QLatin1String("underline")) == u"true");
    font.setStrikeOut(attributes.value(QLatin1String("strikeout")) == u"true");
    font.setStyleName(attributes.value(QLatin1String("face")).toString());
    return font;
}

QFont fromQtString(QStringView text)
{
    // family, size in points, size in pixels, style hint, weight, style, underline, strikeout, fixed
    // pitch, 0; Qt 6 then: capitalization, letter spacing's type and its value, word spacing,
    // stretch, strategy. Both may have the style's name next, and Qt 6.11 has more after it.
    const QList<QStringView> fields = text.split(u',');
    constexpr qsizetype Qt5Fields = 10;
    constexpr qsizetype Qt6Fields = 16;
    const auto number = [&fields](qsizetype i) {
        return i < fields.size() ? fields.at(i).toInt() : 0;
    };
    QFont font = plainFont();
    if (!fields.first().isEmpty()) {
        font.setFamily(fields.first().toString());
    }
    if (fields.size() > 1) {
        setSize(font, fields.at(1));
    }
    if (fields.size() < Qt5Fields) {
        return font;
    }
    if (number(2) > 0 && isUsableSize(number(2))) {
        font.setPixelSize(number(2));
    }
    const bool qt6 = fields.size() >= Qt6Fields;
    setWeight(font, qt6 ? number(4) : weightOfQt5(number(4)));
    font.setStyle(number(5) == 1 ? QFont::StyleItalic : number(5) == 2 ? QFont::StyleOblique : QFont::StyleNormal);
    font.setUnderline(number(6) != 0);
    font.setStrikeOut(number(7) != 0);
    if (qt6 && number(14) > 0) {
        font.setStretch(std::min(number(14), MostStretch));
    }
    const qsizetype face = qt6 ? Qt6Fields : Qt5Fields;
    if (face < fields.size()) {
        font.setStyleName(fields.at(face).toString());
    }
    return font;
}

} // namespace QInkDoc::FontAttributes
