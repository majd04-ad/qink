// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/colorbutton.h"

#include <QPixmap>

namespace
{
constexpr QSize SwatchSize(64, 16);
}

ColorButton::ColorButton(QWidget *parent)
    : QPushButton(parent)
{
    setIconSize(SwatchSize);
    setAutoDefault(false); // Enter is the dialog's OK, here too
}

void ColorButton::setColor(const QColor &color)
{
    QPixmap swatch(SwatchSize);
    swatch.fill(color);
    setIcon(QIcon(swatch));
}
