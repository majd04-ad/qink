// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ui/statustext.h"
#include "app/canvas/tools/shapetool.h"
#include "app/penpresets.h"

#include <QCoreApplication>
#include <QPageSize>
#include <QStringList>

#include <cmath>
#include <utility>

namespace StatusText
{
namespace
{
QString translated(const char *text)
{
    return QCoreApplication::translate("MainWindow", text);
}

bool isShape(Tool tool)
{
    return shapeOf(tool).has_value();
}

bool hasInside(Tool tool)
{
    const std::optional<Shape> shape = shapeOf(tool);
    return shape && ::hasInside(*shape);
}

// The pattern's name in Tools › Line Pattern; nothing for a solid line.
QString patternName(const QVector<qreal> &pattern)
{
    if (pattern.isEmpty() || pattern == QInkDoc::solidLinePattern) {
        return {};
    }
    for (const PenPresets::Pattern &preset : PenPresets::patterns()) {
        if (preset.pattern == pattern) {
            return translated(preset.name);
        }
    }
    return {};
}
}

QString paperName(QSizeF points)
{
    // The sizes the page settings dialog offers, by their short names.
    const std::pair<QPageSize::PageSizeId, const char *> papers[] = {{QPageSize::A0, "A0"},
                                                                     {QPageSize::A1, "A1"},
                                                                     {QPageSize::A2, "A2"},
                                                                     {QPageSize::A3, "A3"},
                                                                     {QPageSize::A4, "A4"},
                                                                     {QPageSize::A5, "A5"},
                                                                     {QPageSize::A6, "A6"},
                                                                     {QPageSize::Letter, "Letter"}};
    const auto near = [](QSizeF a, QSizeF b) {
        return std::abs(a.width() - b.width()) < 1.0 && std::abs(a.height() - b.height()) < 1.0;
    };
    for (const auto &[id, name] : papers) {
        const QSizeF paper = QPageSize(id).size(QPageSize::Point);
        if (near(points, paper) || near(points.transposed(), paper)) {
            return QString::fromLatin1(name);
        }
    }
    const auto millimetres = [](qreal length) {
        return QString::number(std::round(length * 25.4 / 72.0));
    };
    return translated(QT_TRANSLATE_NOOP("MainWindow", "%1 × %2 mm")).arg(millimetres(points.width()), millimetres(points.height()));
}

QString widthName(qreal width)
{
    for (const PenPresets::Width &preset : PenPresets::widths()) {
        if (std::abs(preset.width - width) < 0.005) {
            return translated(preset.name);
        }
    }
    return translated(QT_TRANSLATE_NOOP("MainWindow", "%1 pt")).arg(width);
}

QString toolDetails(Tool tool, const PenStyle &pen, bool pressure)
{
    QStringList parts;
    if (tool == Tool::PEN || tool == Tool::HIGHLIGHTER || isShape(tool)) {
        parts.append(widthName(pen.width));
    }
    if (tool == Tool::PEN || isShape(tool)) {
        const QString pattern = patternName(pen.pattern);
        if (!pattern.isEmpty()) {
            parts.append(pattern);
        }
    }
    if (tool == Tool::PEN) {
        parts.append(pressure ? translated(QT_TRANSLATE_NOOP("MainWindow", "Pressure")) : translated(QT_TRANSLATE_NOOP("MainWindow", "No Pressure")));
    }
    if (hasInside(tool) && pen.fill >= 0) {
        parts.append(pen.fill == 255 ? translated(QT_TRANSLATE_NOOP("MainWindow", "Solid Fill")) : translated(QT_TRANSLATE_NOOP("MainWindow", "Light Fill")));
    }
    if (tool == Tool::TEXT) {
        parts.append(translated(QT_TRANSLATE_NOOP("MainWindow", "%1 %2 pt")).arg(pen.font.family()).arg(pen.font.pointSizeF()));
    }
    return parts.join(QStringLiteral(" · "));
}

bool usesColor(Tool tool)
{
    return tool == Tool::PEN || tool == Tool::HIGHLIGHTER || isShape(tool) || tool == Tool::TEXT;
}

}
