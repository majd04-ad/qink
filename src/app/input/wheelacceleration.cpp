// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/input/wheelacceleration.h"

WheelAcceleration::WheelAcceleration(WheelTuning tuning)
    : m_tuning(tuning)
{
}

qreal WheelAcceleration::notch(qint64 ms)
{
    const qint64 since = ms - m_lastMs;
    if (!m_any || since > m_tuning.resetMs) {
        m_factor = 1;
    } else if (since <= m_tuning.quickMs) {
        m_factor = qMin(m_tuning.maximum, m_factor + m_tuning.growth);
    }
    m_lastMs = ms;
    m_any = true;
    return m_factor;
}

const WheelTuning &WheelAcceleration::tuning() const
{
    return m_tuning;
}
