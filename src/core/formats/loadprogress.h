// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOADPROGRESS_H
#define LOADPROGRESS_H

#include "core/formats/sizelimit.h"

#include <QString>
#include <QtGlobal>

#include <atomic>
#include <functional>
#include <optional>

namespace QInkDoc
{

// How far reading a file has come, and whether it is to stop. Reported on the reading thread,
// cancelled from any thread.
class LoadProgress
{
public:
    // Called with 0-100 each time the whole percent grows, on the reading thread.
    std::function<void(int percent)> onPercent;
    // Opening: asked on the reading thread when a document is past SizeLimit::askAbove() and
    // within the stop; true opens it. Unset: it is not opened (SizeLimit::Gate).
    std::function<bool(const SizeLimit::Size &)> askToOpenLarge;
    // Importing: asked on the reading thread before a .xopp's PDF is taken that lies outside the
    // .xopp's folder, with its whole path; true takes it into the document. Unset: it is not taken.
    std::function<bool(const QString &path)> askToUsePdf;
    // Saving: stop before writing a document past SizeLimit::stopAbove(), which this machine would
    // not open; the user is asked, then it is saved again without this.
    bool stopIfTooLargeToOpen = false;
    // The size of the document read or written, once it is known.
    std::optional<SizeLimit::Size> measured;
    // Reading or writing stopped for the document's size.
    bool stoppedForSize = false;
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
