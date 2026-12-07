// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PAGELIST_H
#define PAGELIST_H

#include "app/panels/panellist.h"

#include <QPixmap>
#include <QTimer>

#include <functional>
#include <vector>

namespace QInkDoc
{
class Editor;
}

// The side panel's Pages tab: every page of the document as a thumbnail, one under another, each as
// wide as the list, with its number beneath, and the page in view framed. Thumbnails are drawn only
// for the pages in sight, RefreshDelay after the document last changed, and never while the canvas
// is busy: until then a page shows its last thumbnail, or its colour.
class PageList : public PanelList
{
    Q_OBJECT
public:
    static constexpr int Margin = 8;
    static constexpr int RefreshDelay = 300; // milliseconds
    // A drag this close to the top or bottom of the list's view scrolls it.
    static constexpr int ScrollEdge = 24;

    PageList(QInkDoc::Editor &editor, QWidget *parent = nullptr);

    // The page in view, framed and kept in sight.
    void setCurrentPage(size_t pageNum);
    size_t currentPage() const;
    // Where a page's thumbnail is in the list.
    QRectF thumbnailRect(size_t pageNum) const;
    // The page whose thumbnail or number is at pos (in the list), if any.
    std::optional<size_t> pageAt(QPointF pos) const;
    // The gap nearest pos (in the list) to drop a page in: 0 before the first page, the page count
    // after the last.
    size_t dropIndexAt(QPointF pos) const;
    // Whether the page's thumbnail is drawn as the page is now, at the list's width.
    bool isThumbnailCurrent(size_t pageNum) const;
    // While this says so, thumbnails wait: the canvas is busy.
    void setCanvasBusy(std::function<bool()> busy);

    QSize sizeHint() const override;

Q_SIGNALS:
    void pageClicked(size_t pageNum);
    // A page dragged from to a new place: to is its index after the move.
    void pageMoveRequested(size_t from, size_t to);
    // The menu of a page, at a position on the screen.
    void pageMenuRequested(size_t pageNum, QPoint globalPos);

protected:
    void menuAt(QPointF globalPos) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    struct Thumbnail {
        QPixmap pixmap;
        quint64 revision = 0;
    };
    // Places the thumbnails for the document's pages and the list's width.
    void layOut();
    // Draws the thumbnails in sight that are not current, unless the canvas is busy.
    void refresh();
    void scheduleRefresh();
    // Scrolls the list to the page in view.
    void showCurrentPage();
    void dragTo(QPointF globalPos);
    void drop(QPointF globalPos);
    // Where the line showing a gap is drawn, in the list.
    qreal gapY(size_t gapNum) const;
    QRect visibleRect() const;
    QSize pixelSize(size_t pageNum) const;
    int labelHeight() const;

    QInkDoc::Editor &m_editor;
    std::vector<QRectF> m_rects;
    std::vector<Thumbnail> m_thumbnails;
    size_t m_currentPage = 0;
    QTimer m_refreshTimer;
    std::function<bool()> m_canvasBusy;
    bool m_scrollConnected = false;
    std::optional<size_t> m_dragged; // the page being dragged
    size_t m_dropGap = 0;
};

#endif // PAGELIST_H
