// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PAGERENDERER_H
#define PAGERENDERER_H

#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QRectF>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

class PageDrawQueue;
class PdfRenderQueue;
struct PageDrawResult;

// The canvas's page buffers: each page of the document as a picture, on its paper, at the canvas's
// zoom and display scale. The canvas copies them to the screen and draws strokes being made straight
// onto them. Pictures are drawn on worker threads (PageDrawQueue, ADR 0042): until a page's comes,
// it shows the picture it has, stretched if of another zoom, or, coming into view without one, its
// paper. Pages near the view keep theirs; farther pages have an empty buffer.
class PageRenderer
{
public:
    // How the buffers are rendered; the canvas owns these settings.
    struct Settings {
        qreal zoom = 1.0;
        qreal devicePixelRatio = 1.0;
        friend bool operator==(const Settings &, const Settings &) = default;
    };

    static constexpr QPainter::RenderHints RenderHints = QPainter::Antialiasing | QPainter::SmoothPixmapTransform;
    // The most the pictures of pages kept beyond the view may take, in bytes.
    static constexpr qint64 DefaultKeptBudget = 256LL * 1024 * 1024;

    // Renders the pages of this document, which marks the regions to render again in each page's
    // dirty rect.
    explicit PageRenderer(QInkDoc::Document &document);

    // Where the pictures of PDF pages come from, drawn between the page's colour and its elements;
    // a PDF page shows its colour alone until its picture is drawn.
    void setPdfPictures(const PdfRenderQueue *pictures);
    // Where pages are drawn; without a queue, requestPages() draws them at once.
    void setQueue(PageDrawQueue *queue);

    const std::vector<QPixmap> &buffers() const;
    // Takes the buffers of another renderer, for a canvas that shows the same document.
    void copyBuffersFrom(const PageRenderer &other);

    // Forgets every buffer, as for another document: pictures still being drawn never come.
    void clear();
    // A page was inserted or removed: its buffer too, without rendering. Pictures being drawn for
    // the pages as they were never come.
    void insertPage(size_t pageNum);
    void removePage(size_t pageNum);
    // The page at from is now at to: its buffer moves with it.
    void movePage(size_t from, size_t to);

    // Asks for the pages from firstVisible to lastVisible (from the middle out), then those from
    // firstKept to lastKept beyond them (nearest first, within the kept budget), to be drawn at
    // these settings where their pictures are not; other pages' pictures are let go. A page in
    // view without a picture shows its paper at once.
    void requestPages(const Settings &settings, size_t firstVisible, size_t lastVisible, size_t firstKept, size_t lastKept);
    // A picture drawn: laid in if it is of the page as it is now, at the settings asked for last,
    // and not there already. Whether the page's buffer changed. While held (a gesture under way),
    // it is kept back instead, and the page not asked for again meanwhile.
    bool take(PageDrawResult result);
    void setHold(std::function<bool()> hold);
    // The pictures held back, laid in now: the pages whose buffers changed.
    std::vector<size_t> releaseHeld();
    // The zoom of a page's picture, 0 without one (or with its paper alone), and the revision of
    // the page it shows.
    qreal pictureZoom(size_t pageNum) const;
    quint64 pictureRevision(size_t pageNum) const;
    // Whether the page's picture is of the page as it is, at these settings (its PDF picture aside).
    bool current(size_t pageNum, const Settings &settings) const;
    // A page changed as a whole (its size, colour or paper): its picture is out of date until
    // drawn again whole. All pages, with forgetPictures().
    void pageChangedWhole(size_t pageNum);
    void forgetPictures();
    void setKeptBudget(qint64 bytes); // tests

    // Renders a page again, at once.
    void render(size_t pageNum, const Settings &settings);
    // Renders a region of a page's buffer (in logical pixels) again, if the page has a buffer of
    // these settings.
    void renderRegion(size_t pageNum, QRectF region, const Settings &settings);
    // Renders the dirty rect of every page again and clears it.
    void renderDirty(const Settings &settings);

    // A page drawn as its buffer is: its paper, its lines, the picture of its PDF page (pdf, if not
    // null, stretched to the page) and its elements. region (in logical pixels of the buffer) is
    // drawn alone, on whole device pixels: the image is of the region's device pixels, its top
    // left there; an empty region is the whole page. Any thread may draw; once *stop is true
    // (stop may be null), the elements left are not drawn.
    static QImage draw(const QInkDoc::Page &page, const Settings &settings, QRectF region, const QImage &pdf, const std::atomic_bool *stop = nullptr);
    // The region, out to whole device pixels: what draw() draws of it.
    static QRectF alignedRegion(QRectF region, qreal devicePixelRatio);

    // Paints a stroke being drawn straight onto a page's buffer.
    void paintStroke(size_t pageNum, const QInkDoc::Stroke &stroke, qreal zoom, bool last);
    // A transparent overlay the size of a page's buffer, at its display scale, for gestures being
    // shown on it. Quicker to make than a pixmap filled transparent, by far when the page is large.
    QPixmap emptyOverlay(size_t pageNum) const;

private:
    // What a page's buffer shows.
    struct Picture {
        qreal zoom = 0.0;
        qreal devicePixelRatio = 0.0;
        quint64 revision = 0;
        bool ink = false; // false: its paper alone, or nothing
        bool stale = false; // the page changed as a whole since
        qint64 pdfKey = 0; // the picture of the PDF page under it
    };

    // Whether page i's buffer is its picture as the page is now, at m_settings, over this PDF
    // picture.
    bool sharp(size_t pageNum, const QImage &pdf) const;
    // Its paper, at once, for a page in view without a picture.
    void placeholder(size_t pageNum);
    void lay(size_t pageNum, PageDrawResult &result);

    // The picture of the page's PDF page, if it has one and it is drawn (at another size if not at
    // this one), else a null image.
    QImage pdfPicture(const QInkDoc::Page &page, const Settings &settings) const;

    QInkDoc::Document &m_document;
    const PdfRenderQueue *m_pdfPictures = nullptr;
    PageDrawQueue *m_queue = nullptr;
    std::vector<QPixmap> m_buffers;
    std::vector<Picture> m_pictures; // beside m_buffers
    Settings m_settings; // asked for last
    quint64 m_generation = 0; // raised as pages are inserted, removed or moved
    qint64 m_keptBudget = DefaultKeptBudget;
    std::function<bool()> m_hold;
    std::map<size_t, std::shared_ptr<PageDrawResult>> m_held; // by page, the latest
};

#endif // PAGERENDERER_H
