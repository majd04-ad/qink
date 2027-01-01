// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PAGELIST_H
#define PAGELIST_H

#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/pdfrenderqueue.h"
#include "app/panels/panellist.h"

#include <QPixmap>
#include <QTimer>

#include <vector>

namespace QInkDoc
{
class Editor;
}

// The side panel's Pages tab: every page of the document as a thumbnail, one under another, each as
// wide as the list, with its number beneath, and the page in view framed. Thumbnails are drawn only
// for the pages in sight, on worker threads, RefreshDelay after the document last changed, and not
// asked for while the canvas is busy: until they come a page shows its last thumbnail, or its
// colour. Thumbnails far out of sight are let go. A selection shown is drawn on its page's
// thumbnail.
class PageList : public PanelList
{
    Q_OBJECT
public:
    static constexpr int Margin = 8;
    static constexpr int RefreshDelay = 300; // milliseconds
    // A drag this close to the top or bottom of the list's view scrolls it.
    static constexpr int ScrollEdge = 24;
    // How often it scrolls on while the page is held there, by ScrollEdge / 2.
    static constexpr int EdgeScrollMilliseconds = 50;
    // Thumbnails this many views above or below the list's view are let go.
    static constexpr int KeptViews = 3;

    PageList(QInkDoc::Editor &editor, QWidget *parent = nullptr);
    // Shows another document from now on; the one before may go after this.
    void setEditor(QInkDoc::Editor &editor);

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
    // Whether the page has a thumbnail, current or not.
    bool hasThumbnail(size_t pageNum) const;
    // Whether thumbnails are to be drawn shortly.
    bool refreshScheduled() const;
    // The page's thumbnail, null if it has none.
    QPixmap thumbnail(size_t pageNum) const;
    // Draws the PDF pages of the thumbnails in sight, on a thread of its own: the canvas's queue
    // asks for the pages in its view only.
    PdfRenderQueue &pdfQueue();
    // Draws the thumbnails.
    PageDrawQueue &drawQueue();

    QSize sizeHint() const override;
    // As tall as its pages at this width: the scroll area showing it decides by this whether it
    // needs a scroll bar, and settles, rather than resizing it on and on as the thumbnails it
    // narrows fit without it.
    bool hasHeightForWidth() const override;
    int heightForWidth(int width) const override;
    void canvasSettled() override;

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
    void changeEvent(QEvent *event) override;
    bool event(QEvent *event) override;

private:
    // What a thumbnail shows besides its page: the selection shown on it, as at an undo step and
    // where it is then; nothing (-1) when none.
    struct SelectionStamp {
        int undoIndex = -1;
        QRectF box;
        bool operator==(const SelectionStamp &) const = default;
    };
    struct Thumbnail {
        QPixmap pixmap;
        quint64 revision = 0;
        SelectionStamp selection;
        bool pdfPictureCame = false; // its PDF page's picture is drawn: shown until drawn again with it
    };
    SelectionStamp selectionStamp(size_t pageNum) const;
    // Lets go of thumbnails more than a few views away from sight.
    void dropFarThumbnails();
    // Scrolls a page dragged to the top or bottom of the view on, while it is held there.
    void scrollAtEdge();
    // Places the thumbnails for the document's pages and the list's width.
    void layOut();
    // Asks for the thumbnails in sight that are not current, unless the canvas is busy.
    void refresh();
    // A thumbnail drawn: kept if the page, its selection shown and the list's width are as they
    // were when it was asked for.
    void thumbnailDrawn(PageDrawResult &result);
    // The selection shown on a page, as a page of its elements to draw over it; the same copy
    // while the selection is unchanged. Null if none is shown there.
    std::shared_ptr<const QInkDoc::Page> selectionOver(size_t pageNum);
    // A page's thumbnail in a list of this width.
    static QSizeF thumbnailSize(const QInkDoc::Page &page, qreal width);
    // The zoom a page's thumbnail is drawn at.
    qreal thumbnailZoom(size_t pageNum) const;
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
    // Whether a position on the screen is in the list's view.
    bool inView(QPointF globalPos) const;

    QInkDoc::Editor *m_editor = nullptr;
    PdfRenderQueue m_pdfQueue;
    // A PDF picture is drawn: the thumbnails of the pages showing it are drawn again.
    void pdfPictureReady(const QString &entryName, int pageIndex, QSize size);
    // Asks for the pictures of the PDF pages whose thumbnails are in sight.
    void requestPdfPages();
    std::vector<QRectF> m_rects; // the thumbnails
    std::vector<QRectF> m_boxes; // each page's place, over the list's width, its number below it
    std::vector<Thumbnail> m_thumbnails;
    size_t m_currentPage = 0;
    QTimer m_refreshTimer;
    bool m_refreshWaiting = false; // for the canvas to settle
    bool m_scrollConnected = false;
    int m_labelHeight = 0;
    std::optional<size_t> m_dragged; // the page being dragged
    quint64 m_draggedRevision = 0; // what it is told from others by, should the pages change
    size_t m_dropGap = 0;
    bool m_dropOutside = false; // the dragged page is out of the list's view: let go, it stays
    QPointF m_dragPos; // on the screen
    QTimer m_edgeTimer; // while a dragged page is held at the top or bottom of the view
    int m_edgeStep = 0;
    // The order of the pages: a thumbnail asked for in another is let go.
    quint64 m_generation = 0;
    std::vector<SelectionStamp> m_askedSelection; // by page, what its thumbnail was asked with
    std::shared_ptr<const QInkDoc::Page> m_over; // see selectionOver()
    SelectionStamp m_overStamp;
    // Last: stopped and waited for before the rest goes.
    PageDrawQueue m_drawQueue;
};

#endif // PAGELIST_H
