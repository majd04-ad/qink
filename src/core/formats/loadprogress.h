// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOADPROGRESS_H
#define LOADPROGRESS_H

#include <QtGlobal>

#include <atomic>
#include <functional>

namespace QInkDoc
{

// How far reading a file has come, and whether it is to stop. Reported on the reading thread,
// cancelled from any thread.
class LoadProgress
{
public:
    // Called with 0-100 each time the whole percent grows, on the reading thread.
    std::function<void(int percent)> onPercent;
    // Reading has come this far through the part of the work set by setPart (0-1 of it).
    void report(qreal fraction);
    // The share of the whole work that the next reports are about: from, to in 0-1.
    void setPart(qreal from, qreal to);
    void cancel();
    bool cancelled() const;

private:
    std::atomic_bool m_cancelled = false;
    qreal m_from = 0.0;
    qreal m_to = 1.0;
    int m_percent = -1;
};

}

#endif // LOADPROGRESS_H
