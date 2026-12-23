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
#include <QSize>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

class PageDrawQueue;
class PdfRenderQueue;
struct PageDrawRequest;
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

    // The most pixels a page's picture has: 256 MB. A page of more at the canvas's zoom, as an A4
    // page at zoom 10 on a 200% display (801 MB), is drawn at a lower zoom and shown stretched.
    static constexpr qint64 MaxPicturePixels = 64LL * 1024 * 1024;
    // How a page's picture is drawn for a canvas of these settings: at them, or at the zoom that
    // gives MaxPicturePixels if it would have more.
    static Settings pictureSettings(const QInkDoc::Page &page, const Settings &settings);
    static QSize pictureSize(const QInkDoc::Page &page, const Settings &settings);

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
    // Asks for a region of a page's picture (in its logical pixels) to be drawn again, after an
    // edit there: the picture counts as the page as it is meanwhile. Without a queue, drawn at once.
    void requestRegion(size_t pageNum, QRectF region, const Settings &settings);
    // A picture drawn (a page's or a region's), at the settings asked for last, laid in. If only
    // elements were appended to the page since it was drawn, they are painted over it; if anything
    // else changed, it is laid in only if newer than all laid in over its area, and the area is
    // asked for again. Whether the page's buffer changed. While held (a gesture under way), it is
    // kept back instead, and the page not asked for again meanwhile.
    bool take(PageDrawResult result);
    // Whether a page's results are held: a tool is drawing on its picture.
    void setHold(std::function<bool(size_t pageNum)> hold);
    // The pictures held back, laid in now: the pages whose buffers changed.
    std::vector<size_t> releaseHeld();
    // The zoom of a page's picture (lower than the canvas's for a large one, see
    // pictureSettings()), 0 without one (or with its paper alone), and the revision of
    // the page it shows.
    qreal pictureZoom(size_t pageNum) const;
    quint64 pictureRevision(size_t pageNum) const;
    // Whether the page's picture is of the page as it is, at these settings (its PDF picture aside).
    bool current(size_t pageNum, const Settings &settings) const;
    // The zoom of what a page's buffer shows (its picture, or its paper), 0 without one: what tools
    // paint onto it at, a picture of another zoom being stretched until its new one comes.
    qreal bufferZoom(size_t pageNum) const;
    // A page changed as a whole (its size, colour or paper): its picture is out of date until
    // drawn again whole. All pages, with forgetPictures().
    void pageChangedWhole(size_t pageNum);
    void forgetPictures();
    void setKeptBudget(qint64 bytes); // tests
    // Pictures and regions drawn on the main thread so far (render(), renderRegion()), not counting
    // the paper put up for pages in view without a picture.
    int mainThreadDraws() const;

    // Renders a page again, at once.
    void render(size_t pageNum, const Settings &settings);
    // Renders a region of a page's buffer (in the buffer's logical pixels) again, if the page has a
    // buffer of these settings.
    void renderRegion(size_t pageNum, QRectF region, const Settings &settings);
    // Asks for the dirty rect of every page with a picture of these settings (requestRegion), and
    // clears it. A page without one is drawn again whole anyway.
    void renderDirty(const Settings &settings);

    // A page drawn as its buffer is: its paper, its lines, the picture of its PDF page (pdf, if not
    // null, stretched to the page) and its elements. region (in logical pixels of the buffer) is
    // drawn alone, on whole device pixels: the image is of the region's device pixels, its top
    // left there; an empty region is the whole page. Any thread may draw; once *stop is true
    // (stop may be null), the elements left are not drawn. The elements of over, if any, are
    // drawn last.
    static QImage draw(const QInkDoc::Page &page,
                       const Settings &settings,
                       QRectF region,
                       const QImage &pdf,
                       const std::atomic_bool *stop = nullptr,
                       const QInkDoc::Page *over = nullptr);
    // The region, out to whole device pixels: what draw() draws of it.
    static QRectF alignedRegion(QRectF region, qreal devicePixelRatio);
    // Whether two regions are better asked for as one: near enough that the one spanning both is
    // not much larger than the two.
    static bool mergeable(QRectF a, QRectF b);

    // Paints a stroke being drawn straight onto a page's buffer, at the buffer's zoom. Results
    // asked for before are not laid over it.
    void paintStroke(size_t pageNum, const QInkDoc::Stroke &stroke);
    // Its newest segment alone, at each pen move, as Stroke::paintNewestSegment().
    void paintNewestSegment(size_t pageNum, const QInkDoc::Stroke &stroke, qreal dashOffset);
    // Paints the elements appended to a page since a revision of it straight onto its buffer, as
    // paintStroke(): what a selection let go adds, shown before its region is drawn again.
    void paintAppended(size_t pageNum, quint64 sinceRevision);
    // The most elements appended since a result was asked for that are painted over it when it is
    // laid in, on the GUI thread; past it the result's area is drawn again.
    static constexpr size_t MaxCaughtUp = 64;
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

    // How the page's picture is drawn at the settings asked for last.
    Settings settingsOf(size_t pageNum) const;
    // Whether page i's buffer is its picture as the page is now, at m_settings, over this PDF
    // picture.
    bool sharp(size_t pageNum, const QImage &pdf) const;
    // Its paper, at once, for a page in view without a picture.
    void placeholder(size_t pageNum);
    // A result's picture into the buffer, the elements appended since painted over it if known.
    void lay(size_t pageNum, PageDrawResult &result, std::optional<size_t> appended);
    // The region asked for, without sending the requests yet.
    bool addRegion(size_t pageNum, QRectF region); // false if not asked: the page is drawn whole
    // Sends the requests: the regions asked for, then the pages as requestPages() asked last.
    void resend();
    // Regions asked for and not laid in are let go; their pages are drawn again whole.
    void dropRegions();
    // Whether no result laid in over the area is newer than sequence.
    bool newerThanLaid(size_t pageNum, QRectF area, quint64 sequence) const;
    void noteLaid(size_t pageNum, QRectF area, quint64 sequence);
    // Painted straight onto a page's buffer: newer than every result asked for so far.
    void noteDrawn(size_t pageNum, QRectF area);
    // Paints on a page's buffer, if it has one, what is within bounds of the page and a pen's width.
    template<typename Paint>
    void paintOnBuffer(size_t pageNum, const QRectF &bounds, qreal penWidth, const Paint &paint);
    // Paints elements of a page from first on, meeting the area of its buffer (all if empty).
    QRectF paintElements(size_t pageNum, size_t first, qreal zoom, QRectF area);
    void forgetPage(size_t pageNum); // its regions, results held and laid
    // An area of a page's picture changed (an edit's region), at the page's revision now.
    void logChange(size_t pageNum, QRectF area);
    // Whether nothing in the area of a page's picture changed since that revision, as logged.
    bool untouched(size_t pageNum, quint64 revision, QRectF area) const;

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
    int m_mainThreadDraws = 0;
    std::function<bool(size_t)> m_hold;
    std::vector<std::shared_ptr<PageDrawResult>> m_held; // in the order they came
    // Regions asked for whose results are not laid in yet, oldest first: sent with every request.
    std::vector<std::shared_ptr<PageDrawRequest>> m_regions;
    struct Laid {
        QRectF area;
        quint64 sequence;
    };
    std::map<size_t, std::vector<Laid>> m_laid; // by page: the newest result laid in over each area
    // Each area's result at most; the oldest past it is forgotten, at worst laid over.
    static constexpr size_t MaxLaid = 64;
    // While held results are laid in: requests sent once all are.
    bool m_resendDeferred = false;
    bool m_resendWanted = false;
    // By page, the areas changed since a revision: a result out of date only by changes elsewhere
    // is as the page is over its own area.
    struct Change {
        quint64 revision;
        QRectF area;
    };
    struct ChangeLog {
        quint64 from = 0; // every change after this revision is logged
        std::vector<Change> changes;
    };
    std::map<size_t, ChangeLog> m_changes;
    // What requestPages() asked for last, for resend().
    bool m_asked = false;
    size_t m_firstVisible = 0;
    size_t m_lastVisible = 0;
    size_t m_firstKept = 0;
    size_t m_lastKept = 0;
};

#endif // PAGERENDERER_H
