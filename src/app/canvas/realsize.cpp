// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/realsize.h"
#include "app/appsettings.h"

#include <QScreen>

#include <cmath>

namespace
{
const QString Group = QStringLiteral("realSizeCalibration");
constexpr qreal UsualPixelsPerInch = 96.0;
constexpr qreal PointsPerInch = 72.0;

QString settingsKey(const QScreen *screen)
{
    return Group + QLatin1Char('/') + RealSize::screenKey(screen);
}
}

namespace RealSize
{

qreal pixelsPerInch(qreal reported)
{
    if (!std::isfinite(reported) || reported < 50.0 || reported > 500.0) {
        return UsualPixelsPerInch;
    }
    return reported;
}

QString screenKey(const QScreen *screen)
{
    QString key = screen->serialNumber().isEmpty() ? screen->name() : screen->model() + QLatin1Char(' ') + screen->serialNumber();
    // A slash would make a group of the key, a backslash is QSettings' own escape.
    key.replace(QLatin1Char('/'), QLatin1Char('_'));
    key.replace(QLatin1Char('\\'), QLatin1Char('_'));
    // A screen the system names not at all still needs a key of its own in the group.
    return key.isEmpty() ? QStringLiteral("Unnamed") : key;
}

qreal calibration(const QScreen *screen)
{
    bool ok = false;
    const qreal factor = AppSettings().value(settingsKey(screen), 1.0).toReal(&ok);
    return ok && std::isfinite(factor) && factor > 0 ? factor : 1.0;
}

void setCalibration(const QScreen *screen, qreal factor)
{
    AppSettings settings;
    if (factor == 1.0) {
        settings.remove(settingsKey(screen));
    } else {
        settings.setValue(settingsKey(screen), factor);
    }
}

qreal zoomFor(const QScreen *screen)
{
    return pixelsPerInch(screen->physicalDotsPerInch()) * calibration(screen) / PointsPerInch;
}

}
