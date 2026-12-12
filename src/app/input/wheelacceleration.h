// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef WHEELACCELERATION_H
#define WHEELACCELERATION_H

#include <QtGlobal>

// How quick wheel notches speed up, and how a notch's move is shown.
struct WheelTuning {
    qint64 quickMs = 100; // a notch this soon after the one before is quick
    qint64 resetMs = 300; // after this long without a notch, the speed starts again
    qreal growth = 0.5; // each quick notch moves this many steps more than the one before
    qreal maximum = 6; // steps a notch moves at most
    qreal animationMs = 100; // the view eases to where a notch takes it in this time
};

// Wheel notches that come quickly one after another move further each, so that spinning the
// wheel gets somewhere; a single notch, or notches given one by one, move one step.
class WheelAcceleration
{
public:
    explicit WheelAcceleration(WheelTuning tuning = {});

    // A notch at ms: how many steps it moves.
    qreal notch(qint64 ms);
    const WheelTuning &tuning() const;

private:
    WheelTuning m_tuning;
    qreal m_factor = 1;
    qint64 m_lastMs = 0;
    bool m_any = false;
};

#endif // WHEELACCELERATION_H
