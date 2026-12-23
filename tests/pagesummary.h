// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PAGESUMMARY_H
#define PAGESUMMARY_H

#include "core/model/page.h"

#include <QString>
#include <QStringList>

// A page as text, to compare pages in tests: its size, colour and paper, and each element's kind
// and box (to a hundredth of a point).
inline QString pageSummary(const QInkDoc::Page &page)
{
    QStringList parts;
    parts << QStringLiteral("%1x%2 %3 %4[%5]")
                 .arg(page.width())
                 .arg(page.height())
                 .arg(page.backgroundColor().name(QColor::HexArgb), page.background().styleName(), page.background().configString());
    for (const auto &held : page.elements()) {
        const QInkDoc::Element &element = *held;
        const QRectF box = element.boundingRect();
        parts << QStringLiteral("%1 %2,%3 %4x%5")
                     .arg(QString::fromLatin1(typeid(element).name()))
                     .arg(box.x(), 0, 'f', 2)
                     .arg(box.y(), 0, 'f', 2)
                     .arg(box.width(), 0, 'f', 2)
                     .arg(box.height(), 0, 'f', 2);
    }
    return parts.join(u'\n');
}

#endif // PAGESUMMARY_H
