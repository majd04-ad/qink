// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/loadprogress.h"

#include <algorithm>
#include <cmath>

namespace QInkDoc
{

void LoadProgress::report(qreal fraction)
{
    const qreal whole = m_from + (m_to - m_from) * std::clamp(fraction, 0.0, 1.0);
    const int percent = std::clamp(static_cast<int>(std::floor(whole * 100.0 + 1e-9)), 0, 100);
    if (percent > m_percent) {
        m_percent = percent;
        if (onPercent) {
            onPercent(percent);
        }
    }
}

void LoadProgress::setPart(qreal from, qreal to)
{
    m_from = from;
    m_to = to;
}

void LoadProgress::cancel()
{
    m_cancelled = true;
}

bool LoadProgress::cancelled() const
{
    return m_cancelled;
}

}
