// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/pagerenderer.h"
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/pdfrenderqueue.h"
#include "core/formats/qinkdoc.h"
#include "core/geometry.h"

#include <QImage>
#include <QPen>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

PageRenderer::PageRenderer(QInkDoc::Document &document)
    : m_document(document)
{
}

PageRenderer::Settings PageRenderer::pictureSettings(const QInkDoc::Page &page, const Settings &settings)
{
    const qreal scale = settings.zoom * settings.devicePixelRatio;
    const qreal pixels = page.width() * scale * page.height() * scale;
    if (pixels <= static_cast<qreal>(MaxPicturePixels)) {
        return settings;
    }
    // A little less, as each side is rounded up to whole pixels.
    constexpr qreal Rounding = 0.999;
    return {settings.zoom * std::sqrt(static_cast<qreal>(MaxPicturePixels) / pixels) * Rounding, settings.devicePixelRatio};
}

QSize PageRenderer::pictureSize(const QInkDoc::Page &page, const Settings &settings)
{
    const Settings own = pictureSettings(page, settings);
    return {page.pixelWidth(own.zoom, own.devicePixelRatio), page.pixelHeight(own.zoom, own.devicePixelRatio)};
}

PageRenderer::Settings PageRenderer::settingsOf(size_t pageNum) const
{
    return pictureSettings(m_document.pages.at(pageNum), m_settings);
}

const std::vector<QPixmap> &PageRenderer::buffers() const
{
    return m_buffers;
}

void PageRenderer::setQueue(PageDrawQueue *queue)
{
    m_queue = queue;
}

void PageRenderer::copyBuffersFrom(const PageRenderer &other)
{
    m_buffers = other.m_buffers;
    m_pictures = other.m_pictures;
    // A region the other canvas still waits for is wrong in the picture: drawn again whole here.
    for (const auto &region : other.m_regions) {
        if (region->pageNum < m_pictures.size()) {
            m_pictures[region->pageNum].stale = true;
        }
    }
}

void PageRenderer::clear()
{
    m_buffers.clear();
    m_pictures.clear();
    m_held.clear();
    m_regions.clear();
    m_laid.clear();
    m_changes.clear();
    ++m_generation;
    if (m_queue) {
        m_queue->request({});
    }
}

void PageRenderer::insertPage(size_t pageNum)
{
    dropRegions();
    if (pageNum <= m_buffers.size()) {
        m_buffers.insert(m_buffers.begin() + static_cast<long>(pageNum), QPixmap());
        m_pictures.insert(m_pictures.begin() + static_cast<long>(pageNum), Picture());
    }
    m_held.clear();
    ++m_generation;
}

void PageRenderer::removePage(size_t pageNum)
{
    dropRegions();
    if (pageNum < m_buffers.size()) {
        m_buffers.erase(m_buffers.begin() + static_cast<long>(pageNum));
        m_pictures.erase(m_pictures.begin() + static_cast<long>(pageNum));
    }
    m_held.clear();
    ++m_generation;
}

void PageRenderer::movePage(size_t from, size_t to)
{
    dropRegions();
    m_held.clear();
    ++m_generation;
    if (from >= m_buffers.size() || to >= m_buffers.size() || from == to) {
        return;
    }
    const auto rotate = [from, to](auto &items) {
        const auto begin = items.begin();
        if (from < to) {
            std::rotate(begin + static_cast<long>(from), begin + static_cast<long>(from) + 1, begin + static_cast<long>(to) + 1);
        } else {
            std::rotate(begin + static_cast<long>(to), begin + static_cast<long>(from), begin + static_cast<long>(from) + 1);
        }
    };
    rotate(m_buffers);
    rotate(m_pictures);
}

void PageRenderer::dropRegions()
{
    for (const auto &region : m_regions) {
        if (region->pageNum < m_pictures.size()) {
            m_pictures[region->pageNum].stale = true;
        }
    }
    m_regions.clear();
    m_laid.clear();
    m_changes.clear();
}

void PageRenderer::forgetPage(size_t pageNum)
{
    std::erase_if(m_regions, [pageNum](const auto &region) {
        return region->pageNum == pageNum;
    });
    std::erase_if(m_held, [pageNum](const auto &result) {
        return result->request.pageNum == pageNum;
    });
    m_laid.erase(pageNum);
    m_changes.erase(pageNum);
}

void PageRenderer::logChange(size_t pageNum, QRectF area)
{
    const quint64 revision = m_document.pages.at(pageNum).revision();
    auto [log, made] = m_changes.try_emplace(pageNum);
    if (made) {
        log->second.from = revision; // nothing known of the changes before
    }
    std::vector<Change> &changes = log->second.changes;
    changes.push_back({revision, area.adjusted(-1, -1, 1, 1)}); // and what antialiasing reaches
    if (changes.size() > 256) {
        // The oldest let go: results drawn before them are no longer known untouched.
        log->second.from = changes[127].revision;
        changes.erase(changes.begin(), changes.begin() + 128);
    }
}

bool PageRenderer::untouched(size_t pageNum, quint64 revision, QRectF area) const
{
    const auto log = m_changes.find(pageNum);
    if (log == m_changes.end() || revision < log->second.from) {
        return false;
    }
    return std::none_of(log->second.changes.cbegin(), log->second.changes.cend(), [&](const Change &change) {
        return change.revision > revision && change.area.intersects(area);
    });
}

bool PageRenderer::mergeable(QRectF a, QRectF b)
{
    const auto area = [](QRectF r) {
        return r.width() * r.height();
    };
    return area(a.united(b)) <= 1.5 * (area(a) + area(b));
}

bool PageRenderer::sharp(size_t pageNum, const QImage &pdf) const
{
    const Picture &picture = m_pictures.at(pageNum);
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    if (!current(pageNum, m_settings)) {
        return false;
    }
    // Its PDF page: a picture with one is not drawn again with a picture of the PDF page of another
    // size, or none (a new window's, or one the PDF pictures' budget let go): only with one of its
    // own size, newer.
    const bool exact = pdf.size() == pictureSize(page, m_settings);
    return !page.hasPdf() || picture.pdfKey == pdf.cacheKey() || (picture.pdfKey != 0 && !exact);
}

void PageRenderer::placeholder(size_t pageNum)
{
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    const Settings own = pictureSettings(page, m_settings);
    const qreal dpr = own.devicePixelRatio;
    QPixmap pixmap(pictureSize(page, m_settings));
    pixmap.setDevicePixelRatio(dpr);
    // The paper's colour alone: its lines too would take 11 ms on a slow core for a page at 260% on
    // a 200% display, over the 8 ms a frame leaves. They come with the ink.
    pixmap.fill(page.backgroundColor());
    m_buffers.at(pageNum) = pixmap;
    m_pictures.at(pageNum) = Picture{own.zoom, dpr, page.revision(), false, false, 0};
}

void PageRenderer::requestPages(const Settings &settings, size_t firstVisible, size_t lastVisible, size_t firstKept, size_t lastKept)
{
    if (m_asked && !(settings == m_settings)) {
        dropRegions(); // of pictures of the old settings, all drawn again
    }
    m_settings = settings;
    m_asked = true;
    m_firstVisible = firstVisible;
    m_lastVisible = lastVisible;
    m_firstKept = firstKept;
    m_lastKept = lastKept;
    const QInkDoc::PageList &pages = m_document.pages;
    const size_t count = pages.size();
    m_buffers.resize(count);
    m_pictures.resize(count);
    // The pages wanted, in the order they are drawn: those in view from the middle out, then those
    // beyond it, nearest first, as long as their pictures fit the budget.
    std::vector<size_t> order;
    size_t visibleCount = 0;
    if (count > 0) {
        lastVisible = std::min(lastVisible, count - 1);
        firstVisible = std::min(firstVisible, lastVisible);
        lastKept = std::min(std::max(lastKept, lastVisible), count - 1);
        firstKept = std::min(firstKept, firstVisible);
        const size_t middle = (firstVisible + lastVisible) / 2;
        order.push_back(middle);
        for (size_t d = 1; middle >= firstVisible + d || middle + d <= lastVisible; ++d) {
            if (middle >= firstVisible + d) {
                order.push_back(middle - d);
            }
            if (middle + d <= lastVisible) {
                order.push_back(middle + d);
            }
        }
        visibleCount = order.size();
        qint64 bytes = 0;
        bool full = false;
        for (size_t d = 1; !full && (lastVisible + d <= lastKept || firstVisible >= firstKept + d); ++d) {
            for (const bool below : {true, false}) {
                if (below ? lastVisible + d > lastKept : firstVisible < firstKept + d) {
                    continue;
                }
                const size_t pageNum = below ? lastVisible + d : firstVisible - d;
                const QSize size = pictureSize(pages.at(pageNum), settings);
                bytes += qint64(size.width()) * size.height() * 4;
                if (bytes > m_keptBudget) {
                    full = true;
                    break;
                }
                order.push_back(pageNum);
            }
        }
    }
    std::vector<bool> wantedPage(count, false);
    for (const size_t pageNum : order) {
        wantedPage[pageNum] = true;
    }
    for (size_t pageNum = 0; pageNum < count; ++pageNum) {
        if (!wantedPage[pageNum]) {
            m_buffers[pageNum] = QPixmap();
            m_pictures[pageNum] = Picture();
            forgetPage(pageNum);
        }
    }
    // The regions asked for first: what an edit changed, shown as soon as can be.
    std::vector<PageDrawRequest> wanted;
    for (const auto &region : m_regions) {
        const bool held = std::any_of(m_held.cbegin(), m_held.cend(), [&region](const auto &result) {
            const PageDrawRequest &asked = result->request;
            return asked.pageNum == region->pageNum && asked.region == region->region && asked.page->revision() == region->page->revision();
        });
        if (!held) { // else drawn already, and laid in once the gesture is over
            wanted.push_back(*region);
        }
    }
    for (size_t k = 0; k < order.size(); ++k) {
        const size_t pageNum = order[k];
        if (k < visibleCount && m_buffers[pageNum].isNull()) {
            placeholder(pageNum);
        }
        const Settings own = settingsOf(pageNum);
        const QImage pdf = pdfPicture(pages.at(pageNum), settings);
        if (sharp(pageNum, pdf)) {
            continue;
        }
        if (std::any_of(m_held.cbegin(), m_held.cend(), [&](const auto &held) {
                const PageDrawRequest &asked = held->request;
                return asked.pageNum == pageNum && asked.region.isEmpty() && asked.generation == m_generation && asked.settings == own
                    && asked.page->revision() == pages.at(pageNum).revision() && asked.pdf.cacheKey() == pdf.cacheKey();
            })) {
            continue; // drawn already, and laid in once the gesture is over
        }
        if (!m_queue) {
            render(pageNum, settings);
            continue;
        }
        // One begun is let finish, and caught up with when laid in: a page changed at every pen
        // move (an eraser) would otherwise never be drawn to the end.
        if (auto begun = m_queue->begunWhole(pageNum, m_generation, own, pdf.cacheKey())) {
            wanted.push_back(std::move(*begun));
            continue;
        }
        PageDrawRequest request;
        request.pageNum = pageNum;
        request.generation = m_generation;
        request.page = pages.share(pageNum);
        request.settings = own;
        request.pdf = pdf;
        wanted.push_back(std::move(request));
    }
    if (m_queue) {
        m_queue->request(std::move(wanted));
    }
}

void PageRenderer::resend()
{
    if (m_resendDeferred) {
        m_resendWanted = true;
        return;
    }
    if (m_asked) {
        requestPages(m_settings, m_firstVisible, m_lastVisible, m_firstKept, m_lastKept);
    }
}

void PageRenderer::requestRegion(size_t pageNum, QRectF region, const Settings &settings)
{
    if (!m_queue) {
        renderRegion(pageNum, region, settings);
        return;
    }
    if (!(settings == m_settings)) {
        return; // the pictures are of other settings: drawn again whole
    }
    if (addRegion(pageNum, region)) {
        logChange(pageNum, region);
        resend();
    }
}

bool PageRenderer::addRegion(size_t pageNum, QRectF region)
{
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    Picture &picture = m_pictures.at(pageNum);
    const QPixmap &buffer = m_buffers.at(pageNum);
    const Settings own = settingsOf(pageNum);
    if (!picture.ink || picture.stale || picture.zoom != own.zoom || picture.devicePixelRatio != own.devicePixelRatio
        || buffer.size() != pictureSize(page, m_settings)) {
        return false; // drawn again whole: the page is not current
    }
    region = alignedRegion(region.intersected(QRectF(QPointF(0, 0), QSizeF(buffer.size()) / buffer.devicePixelRatio())), own.devicePixelRatio);
    if (region.isEmpty()) {
        return false;
    }
    // Every change to a page's elements marks its region dirty: with the region drawn, the picture
    // is of the page as it is. It counts as such meanwhile, so the whole page is not asked for.
    picture.revision = page.revision();
    // Into the newest region of the page not yet begun, which costs no work done; one begun is let
    // finish, so a long edit (an eraser moving) shows a step behind at most, never nothing.
    const auto newest = std::find_if(m_regions.rbegin(), m_regions.rend(), [pageNum](const auto &asked) {
        return asked->pageNum == pageNum;
    });
    if (newest != m_regions.rend() && mergeable((*newest)->region, region) && !m_queue->started(**newest)) {
        region = region.united((*newest)->region);
        m_regions.erase(std::next(newest).base());
    }
    auto request = std::make_shared<PageDrawRequest>();
    request->pageNum = pageNum;
    request->generation = m_generation;
    request->page = m_document.pages.share(pageNum);
    request->settings = own;
    request->region = region;
    request->pdf = pdfPicture(page, m_settings);
    m_regions.push_back(std::move(request));
    return true;
}

bool PageRenderer::take(PageDrawResult result)
{
    const PageDrawRequest &asked = result.request;
    const size_t pageNum = asked.pageNum;
    if (asked.generation != m_generation || pageNum >= m_buffers.size() || !asked.page || !(asked.settings == pictureSettings(*asked.page, m_settings))
        || result.image.isNull()) {
        return false;
    }
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    const bool whole = asked.region.isEmpty();
    const QPixmap &buffer = m_buffers[pageNum];
    if (!whole && (buffer.size() != pictureSize(page, m_settings) || buffer.devicePixelRatio() != m_settings.devicePixelRatio)) {
        return false; // a buffer of another size: drawn again whole
    }
    if (whole && asked.page->revision() == page.revision() && sharp(pageNum, asked.pdf)) {
        return false; // there already
    }
    if (m_hold && m_hold(pageNum)) {
        m_held.push_back(std::make_shared<PageDrawResult>(std::move(result)));
        return false;
    }
    // Its region asked for is answered, whatever comes of it.
    if (!whole) {
        const auto answered = std::find_if(m_regions.cbegin(), m_regions.cend(), [&asked](const auto &region) {
            return region->pageNum == asked.pageNum && region->region == asked.region && region->page->revision() == asked.page->revision();
        });
        if (answered != m_regions.cend()) {
            m_regions.erase(answered);
        }
    }
    const QRectF area = whole ? QRectF(QPointF(0, 0), QSizeF(result.image.size()) / result.image.devicePixelRatio()) : asked.region;
    std::optional<size_t> appended = page.appendedSince(asked.page->revision());
    if (appended && *appended > MaxCaughtUp) {
        appended.reset(); // too many to paint here: drawn again
    }
    if (!appended && !whole && untouched(pageNum, asked.page->revision(), area)) {
        appended = 0; // changed only elsewhere since: as the page is over its area
    }
    if (appended) {
        lay(pageNum, result, appended);
        return true;
    }
    // Out of date by more than strokes written: laid in if closer to the page than what the area
    // shows, and asked for again.
    const bool laid = newerThanLaid(pageNum, area, asked.sequence);
    if (laid) {
        lay(pageNum, result, std::nullopt);
    }
    if (!whole) {
        addRegion(pageNum, area);
    }
    resend(); // a whole page laid in out of date is asked for again
    return laid;
}

void PageRenderer::lay(size_t pageNum, PageDrawResult &result, std::optional<size_t> appended)
{
    const PageDrawRequest &asked = result.request;
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    const bool whole = asked.region.isEmpty();
    QRectF area;
    if (whole) {
        area = QRectF(QPointF(0, 0), QSizeF(result.image.size()) / result.image.devicePixelRatio());
        m_buffers[pageNum] = QPixmap::fromImage(std::move(result.image)); // its pixels, not a copy
        // Of the page as it is if the strokes appended since are painted on below; else of the
        // page as it was, and asked for again.
        m_pictures[pageNum] = Picture{asked.settings.zoom,
                                      asked.settings.devicePixelRatio,
                                      appended ? page.revision() : asked.page->revision(),
                                      true,
                                      false,
                                      asked.pdf.cacheKey()};
    } else {
        area = asked.region;
        QPainter painter(&m_buffers[pageNum]);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawImage(area.topLeft(), result.image);
    }
    noteLaid(pageNum, area, asked.sequence);
    if (appended && *appended > 0) {
        // In the page's drawing order, over what was drawn before them, within the area.
        const size_t count = page.elements().size();
        paintElements(pageNum, count - std::min(*appended, count), asked.settings.zoom, area);
    }
}

QRectF PageRenderer::paintElements(size_t pageNum, size_t first, qreal zoom, QRectF area)
{
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    QPainter painter(&m_buffers[pageNum]);
    painter.setRenderHints(RenderHints);
    if (!area.isEmpty()) {
        painter.setClipRect(area);
    }
    const QRectF pageArea(area.topLeft() / zoom, area.bottomRight() / zoom);
    QRectF painted;
    for (size_t i = first; i < page.elements().size(); ++i) {
        const QRectF bounds = page.elementBounds(i);
        if (area.isEmpty() || QInk::boxesMeet(bounds, pageArea)) {
            page.elements()[i]->paint(painter, zoom);
            painted |= QRectF(bounds.topLeft() * zoom, bounds.bottomRight() * zoom);
        }
    }
    return painted;
}

bool PageRenderer::newerThanLaid(size_t pageNum, QRectF area, quint64 sequence) const
{
    const auto found = m_laid.find(pageNum);
    if (found == m_laid.end()) {
        return true;
    }
    return std::none_of(found->second.cbegin(), found->second.cend(), [&](const Laid &laid) {
        return laid.sequence > sequence && laid.area.intersects(area);
    });
}

void PageRenderer::noteLaid(size_t pageNum, QRectF area, quint64 sequence)
{
    std::vector<Laid> &laid = m_laid[pageNum];
    if (!laid.empty() && laid.back().sequence == sequence) {
        laid.back().area |= area; // painted on again with nothing asked for between: one area
        return;
    }
    std::erase_if(laid, [&](const Laid &before) {
        return before.sequence < sequence && area.contains(before.area);
    });
    laid.push_back({area, sequence});
    if (laid.size() > MaxLaid) {
        laid.erase(std::min_element(laid.begin(), laid.end(), [](const Laid &a, const Laid &b) {
            return a.sequence < b.sequence;
        }));
    }
}

void PageRenderer::noteDrawn(size_t pageNum, QRectF area)
{
    if (m_queue && !area.isEmpty()) {
        noteLaid(pageNum, area, m_queue->nextSequence());
    }
}

void PageRenderer::setHold(std::function<bool(size_t)> hold)
{
    m_hold = std::move(hold);
}

std::vector<size_t> PageRenderer::releaseHeld()
{
    std::vector<size_t> laid;
    auto held = std::move(m_held);
    m_held.clear();
    // Requests sent again on the way would ask for pages whose results are still to be laid in.
    m_resendDeferred = true;
    for (const auto &result : held) {
        const size_t pageNum = result->request.pageNum;
        if (take(std::move(*result)) && std::find(laid.cbegin(), laid.cend(), pageNum) == laid.cend()) {
            laid.push_back(pageNum);
        }
    }
    m_resendDeferred = false;
    if (std::exchange(m_resendWanted, false)) {
        resend();
    }
    return laid;
}

qreal PageRenderer::pictureZoom(size_t pageNum) const
{
    return pageNum < m_pictures.size() && m_pictures[pageNum].ink ? m_pictures[pageNum].zoom : 0.0;
}

quint64 PageRenderer::pictureRevision(size_t pageNum) const
{
    return pageNum < m_pictures.size() && m_pictures[pageNum].ink && !m_pictures[pageNum].stale ? m_pictures[pageNum].revision : 0;
}

bool PageRenderer::current(size_t pageNum, const Settings &settings) const
{
    if (pageNum >= m_pictures.size()) {
        return false;
    }
    const Picture &picture = m_pictures[pageNum];
    return picture.ink && !picture.stale && picture.zoom == pictureSettings(m_document.pages.at(pageNum), settings).zoom
        && picture.devicePixelRatio == settings.devicePixelRatio && picture.revision == m_document.pages.at(pageNum).revision();
}

qreal PageRenderer::bufferZoom(size_t pageNum) const
{
    if (pageNum >= m_buffers.size() || m_buffers[pageNum].isNull()) {
        return 0.0;
    }
    // Not of the page's size (changed since): stretched unevenly, nothing lands where written.
    const Picture &picture = m_pictures[pageNum];
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    const QPixmap &buffer = m_buffers[pageNum];
    if (buffer.width() != page.pixelWidth(picture.zoom, picture.devicePixelRatio)
        || buffer.height() != page.pixelHeight(picture.zoom, picture.devicePixelRatio)) {
        return 0.0;
    }
    return picture.zoom;
}

void PageRenderer::pageChangedWhole(size_t pageNum)
{
    if (pageNum < m_pictures.size()) {
        m_pictures[pageNum].stale = true;
    }
    m_changes.erase(pageNum); // changed everywhere
}

void PageRenderer::forgetPictures()
{
    for (Picture &picture : m_pictures) {
        picture.stale = true;
    }
    m_changes.clear();
}

void PageRenderer::setKeptBudget(qint64 bytes)
{
    m_keptBudget = bytes;
}

int PageRenderer::mainThreadDraws() const
{
    return m_mainThreadDraws;
}

void PageRenderer::render(size_t pageNum, const Settings &settings)
{
    const size_t count = m_document.pages.size();
    m_buffers.resize(count);
    m_pictures.resize(count);
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    const QImage pdf = pdfPicture(page, settings);
    ++m_mainThreadDraws;
    const Settings own = pictureSettings(page, settings);
    m_buffers.at(pageNum) = QPixmap::fromImage(draw(page, own, QRectF(), pdf));
    m_pictures.at(pageNum) = Picture{own.zoom, own.devicePixelRatio, page.revision(), true, false, pdf.cacheKey()};
    forgetPage(pageNum);
}

void PageRenderer::setPdfPictures(const PdfRenderQueue *pictures)
{
    m_pdfPictures = pictures;
}

QImage PageRenderer::pdfPicture(const QInkDoc::Page &page, const Settings &settings) const
{
    if (!m_pdfPictures || !page.hasPdf()) {
        return QImage();
    }
    return m_pdfPictures->picture(page.pdf(), page.pdfPage(), pictureSize(page, settings));
}

QRectF PageRenderer::alignedRegion(QRectF region, qreal devicePixelRatio)
{
    // Whole device pixels: a region ending partway through a pixel would fill it with the paper
    // and draw only part of a line over it again, a lighter notch in the line.
    const QRectF pixels = QRectF(QRectF(region.topLeft() * devicePixelRatio, region.bottomRight() * devicePixelRatio).toAlignedRect());
    return QRectF(pixels.topLeft() / devicePixelRatio, pixels.bottomRight() / devicePixelRatio);
}

QImage PageRenderer::draw(const QInkDoc::Page &page,
                          const Settings &settings,
                          QRectF region,
                          const QImage &pdf,
                          const std::atomic_bool *stop,
                          const QInkDoc::Page *over)
{
    const qreal dpr = settings.devicePixelRatio;
    const QSize pageSize(page.pixelWidth(settings.zoom, dpr), page.pixelHeight(settings.zoom, dpr));
    const bool whole = region.isEmpty();
    if (!whole) {
        region = alignedRegion(region, dpr);
    }
    const QSize size = whole ? pageSize : QRectF(region.topLeft() * dpr, region.bottomRight() * dpr).toAlignedRect().size();
    // Opaque paper, opaque picture: one that may have alpha is read pixel by pixel when it becomes
    // a QPixmap, to find whether it has (5 ms for a page at 260% on a 200% display, slow core).
    const bool opaque = page.backgroundColor().alpha() == 255;
    QImage image(size, opaque ? QImage::Format_RGB32 : QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) {
        return image;
    }
    image.setDevicePixelRatio(dpr);
    image.fill(page.backgroundColor()); // past the page's edge too, in its last pixels

    QPainter painter(&image);
    painter.setRenderHints(RenderHints);
    QRectF pageRegion;
    if (!whole) {
        painter.translate(-region.topLeft());
        pageRegion = QRectF(region.topLeft() / settings.zoom, region.bottomRight() / settings.zoom);
    }
    page.paintBackground(painter, settings.zoom, pageRegion);
    if (!pdf.isNull()) {
        // Pixel for pixel when drawn at this size; otherwise stretched until it is.
        painter.drawImage(QRectF(QPointF(0, 0), QSizeF(pageSize) / dpr), pdf);
    }
    page.paint(painter, settings.zoom, pageRegion, stop);
    if (over) {
        over->paint(painter, settings.zoom, pageRegion, stop);
    }
    painter.end();
    return image;
}

void PageRenderer::renderRegion(size_t pageNum, QRectF region, const Settings &settings)
{
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    QPixmap &buffer = m_buffers.at(pageNum);
    if (buffer.isNull() || buffer.size() != pictureSize(page, settings) || buffer.devicePixelRatio() != settings.devicePixelRatio) {
        return; // out of view, or of another zoom: drawn whole when wanted
    }
    region = alignedRegion(region, settings.devicePixelRatio);
    ++m_mainThreadDraws;
    const Settings own = pictureSettings(page, settings);
    const QImage drawn = draw(page, own, region, pdfPicture(page, settings));
    QPainter painter(&buffer);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(region.topLeft(), drawn);
    painter.end();
    // Every change to a page's elements marks its region dirty and is drawn so: with it drawn, a
    // picture of the page as it was is one of the page as it is.
    Picture &picture = m_pictures.at(pageNum);
    if (picture.ink && !picture.stale && picture.zoom == own.zoom && picture.devicePixelRatio == own.devicePixelRatio) {
        picture.revision = page.revision();
    }
}

void PageRenderer::renderDirty(const Settings &settings)
{
    bool asked = false;
    for (size_t pageNum = 0; pageNum < m_document.pages.size(); ++pageNum) {
        const QRectF &dirtyRect = m_document.pages.at(pageNum).dirtyRect();
        if (!dirtyRect.isNull()) {
            const qreal zoom = pictureSettings(m_document.pages.at(pageNum), settings).zoom;
            const QRectF region(dirtyRect.topLeft() * zoom, dirtyRect.bottomRight() * zoom);
            if (!m_queue) {
                renderRegion(pageNum, region, settings);
            } else if (settings == m_settings && pageNum < m_pictures.size()) {
                logChange(pageNum, region);
                addRegion(pageNum, region);
                asked = true;
            }
            m_document.pages[pageNum].clearDirtyRect();
        }
    }
    if (asked) {
        resend();
    }
}

template<typename Paint>
void PageRenderer::paintOnBuffer(size_t pageNum, const QRectF &bounds, qreal penWidth, const Paint &paint)
{
    const qreal zoom = bufferZoom(pageNum);
    if (zoom <= 0.0) {
        return; // out of view: rendered whole, with the stroke, when it comes into view
    }
    QPainter painter(&m_buffers[pageNum]);
    painter.setRenderHints(RenderHints);
    paint(painter, zoom);
    painter.end();
    const qreal pad = penWidth * zoom + 2.0;
    noteDrawn(pageNum, QRectF(bounds.topLeft() * zoom, bounds.bottomRight() * zoom).adjusted(-pad, -pad, pad, pad));
}

void PageRenderer::paintStroke(size_t pageNum, const QInkDoc::Stroke &stroke)
{
    paintOnBuffer(pageNum, stroke.boundingRect(), stroke.penWidth, [&stroke](QPainter &painter, qreal zoom) {
        stroke.paint(painter, zoom);
    });
}

void PageRenderer::paintNewestSegment(size_t pageNum, const QInkDoc::Stroke &stroke, qreal dashOffset)
{
    const qsizetype count = stroke.points.size();
    if (count < 2) {
        return;
    }
    const QRectF bounds = QRectF(stroke.points.at(count - 2), stroke.points.at(count - 1)).normalized();
    paintOnBuffer(pageNum, bounds, stroke.penWidth, [&stroke, dashOffset](QPainter &painter, qreal zoom) {
        stroke.paintNewestSegment(painter, zoom, dashOffset);
    });
}

void PageRenderer::paintAppended(size_t pageNum, quint64 sinceRevision)
{
    const qreal zoom = bufferZoom(pageNum);
    if (zoom <= 0.0) {
        return; // drawn whole, with them, when wanted
    }
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    const std::optional<size_t> appended = page.appendedSince(sinceRevision);
    if (!appended || *appended == 0) {
        return;
    }
    const size_t count = page.elements().size();
    const QRectF painted = paintElements(pageNum, count - std::min(*appended, count), zoom, QRectF());
    noteDrawn(pageNum, painted.adjusted(-2, -2, 2, 2));
}

QPixmap PageRenderer::emptyOverlay(size_t pageNum) const
{
    // Like the page's buffer, so that shapes are painted in page coordinates at any display scale.
    const QPixmap &buffer = m_buffers.at(pageNum);
    // Its pixels are memory the system gives zeroed, which is transparent: filling a pixmap of a
    // page at 400% on a 200% display takes 23 ms, a pause before the gesture shows. A large block
    // (32 MB or more with glibc) comes zeroed at once and takes memory only as it is drawn on; a
    // smaller one is cleared as it is given, up to about 2 ms. The pixmap uses the memory without
    // copying it.
    const QSize size = buffer.size();
    const qsizetype bytesPerLine = static_cast<qsizetype>(size.width()) * 4;
    void *pixels = size.isEmpty() ? nullptr : std::calloc(static_cast<size_t>(bytesPerLine * size.height()), 1);
    QPixmap overlay;
    if (pixels) {
        QImage image(
            static_cast<uchar *>(pixels),
            size.width(),
            size.height(),
            bytesPerLine,
            QImage::Format_ARGB32_Premultiplied,
            [](void *data) {
                std::free(data);
            },
            pixels);
        if (image.isNull()) {
            std::free(pixels); // an image not made does not free them
        } else {
            overlay = QPixmap::fromImage(std::move(image));
        }
    }
    if (overlay.isNull()) {
        overlay = QPixmap(size);
        overlay.fill(Qt::transparent);
    }
    overlay.setDevicePixelRatio(buffer.devicePixelRatio());
    return overlay;
}
