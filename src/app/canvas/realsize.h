// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef REALSIZE_H
#define REALSIZE_H

#include <QString>

class QScreen;

// The zoom at which a page shows at its paper's real size: the screen's pixels per inch, as the
// screen reports them, corrected by a calibration the user may make for that screen, for the 72
// points of an inch.
namespace RealSize
{

// The logical pixels per inch a screen reports, or the usual 96 when the report is not
// believable: missing, not finite, or outside 50 to 500.
qreal pixelsPerInch(qreal reported);

// The name a screen's calibration is kept under: its model and serial number where the system
// gives them, so the calibration follows the monitor to another port, otherwise its name, or
// "Unnamed" for a screen without one. Never empty.
QString screenKey(const QScreen *screen);

// How much longer a line is than the screen's report makes it, as a ruler shows it: 1 for a
// screen never calibrated. Kept in the settings file, group realSizeCalibration.
qreal calibration(const QScreen *screen);
// Keeps a calibration for the screen; 1 removes it.
void setCalibration(const QScreen *screen, qreal factor);

// The canvas zoom (logical pixels per point) at which the screen shows paper at its real size.
qreal zoomFor(const QScreen *screen);

}

#endif // REALSIZE_H
