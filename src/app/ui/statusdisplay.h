// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef STATUSDISPLAY_H
#define STATUSDISPLAY_H

#include "app/canvas/tools/canvastool.h"
#include "app/ui/statuslabel.h"

#include <QColor>
#include <QLabel>
#include <QObject>

class QStatusBar;

namespace QInkDoc
{
class Page;
}

// What a window's status bar shows, left to right: the canvas's hint; the tool, its colour and what
// changes how it draws; the page in view, its paper and the zoom; and whether the document is saved,
// before which a sign shows while its recovery copy fails. The window says when something changed,
// and to what.
class StatusDisplay : public QObject
{
    Q_OBJECT

public:
    enum class Saved {
        Saving,
        Unsaved,
        New, // untitled, with nothing to keep
        Saved,
    };

    // Adds its parts to bar, which must outlive it: they are its own, and not for the bar to delete.
    void addTo(QStatusBar &bar);

    void showHint(const QString &hint);
    void showTool(const QString &name, Tool tool, const PenStyle &pen, bool pressure);
    // zoom: 1 is the paper's real size.
    void showPage(size_t pageNum, size_t pageCount, const QInkDoc::Page &page, qreal zoom);
    void showSaved(Saved saved, bool copiesFail);
    // Why the recovery copy fails, told over the sign.
    void setCopyFailure(const QString &message);

private:
    QLabel m_statusStatus;
    StatusLabel m_toolStatus;
    QLabel m_colorStatus;
    QColor m_colorShown; // in m_colorStatus: made again only when it changes
    StatusLabel m_toolDetailStatus;
    StatusLabel m_pageStatus{StatusLabel::Width::Widest};
    QLabel m_copyStatus;
    StatusLabel m_savedStatus;
};

#endif // STATUSDISPLAY_H
