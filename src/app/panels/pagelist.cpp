// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/panels/pagelist.h"
#include "core/editing/editor.h"
#include "core/model/selection.h"

#include <QAbstractScrollArea>
#include <QPaintEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>

#include <algorithm>
#include <cmath>

PageList::PageList(QInkDoc::Editor &editor, QWidget *parent)
    : PanelList(parent)
{
    QSizePolicy policy = sizePolicy();
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(RefreshDelay);
    connect(&m_refreshTimer, &QTimer::timeout, this, &PageList::refresh);

    m_edgeTimer.setInterval(EdgeScrollMilliseconds);
    connect(&m_edgeTimer, &QTimer::timeout, this, &PageList::scrollAtEdge);
    connect(&m_pdfQueue, &PdfRenderQueue::ready, this, &PageList::pdfPictureReady);
    connect(&m_drawQueue, &PageDrawQueue::drawn, this, &PageList::thumbnailDrawn);

    connect(&gesture(), &ListGesture::dragStarted, this, [this](QPointF globalPos) {
        m_dragged = pageAt(mapFromGlobal(globalPos));
        if (m_dragged) {
            m_draggedRevision = m_editor->document().pages.at(*m_dragged).revision();
        }
    });
    connect(&gesture(), &ListGesture::dragMoved, this, &PageList::dragTo);
    connect(&gesture(), &ListGesture::dropped, this, &PageList::drop);
    connect(&gesture(), &ListGesture::dragCancelled, this, [this] {
        m_dragged.reset();
        m_edgeTimer.stop();
        update();
    });
    connect(&gesture(), &ListGesture::menuRequested, this, &PageList::menuAt);
    connect(&gesture(), &ListGesture::tapped, this, [this](QPointF globalPos) {
        if (const std::optional<size_t> pageNum = pageAt(mapFromGlobal(globalPos))) {
            Q_EMIT pageClicked(*pageNum);
        }
    });
    setEditor(editor);
}

void PageList::setEditor(QInkDoc::Editor &editor)
{
    if (m_editor) {
        gesture().cancel(); // a page of the other document held
        disconnect(&m_editor->undoStack(), nullptr, this, nullptr);
        disconnect(m_editor, nullptr, this, nullptr);
    }
    m_editor = &editor;
    m_pdfQueue.rest(); // until pages of this one are in view
    m_thumbnails.clear();
    m_over.reset();
    m_overStamp = SelectionStamp();
    m_currentPage = 0;

    // Every change to the document is an undo step: drawn again. Pages come, go, move or change
    // size with their own signals, or all at once with a new document (modifiedChanged): laid out
    // again.
    const auto changed = [this] {
        // Another page where the one held was, as when a shortcut brings a page above it back: it
        // would be moved instead.
        const auto &pages = m_editor->document().pages;
        if (m_dragged && (*m_dragged >= pages.size() || pages.at(*m_dragged).revision() != m_draggedRevision)) {
            gesture().cancel();
        }
        ++m_generation;
        layOut();
        scheduleRefresh();
    };
    connect(&m_editor->undoStack(), &QUndoStack::indexChanged, this, &PageList::scheduleRefresh);
    connect(m_editor, &QInkDoc::Editor::modifiedChanged, this, changed);
    connect(m_editor, &QInkDoc::Editor::pageInserted, this, [this, changed](size_t pageNum) {
        if (pageNum <= m_thumbnails.size()) {
            m_thumbnails.insert(m_thumbnails.begin() + static_cast<long>(pageNum), Thumbnail());
        }
        changed();
    });
    connect(m_editor, &QInkDoc::Editor::pageRemoved, this, [this, changed](size_t pageNum) {
        if (pageNum < m_thumbnails.size()) {
            m_thumbnails.erase(m_thumbnails.begin() + static_cast<long>(pageNum));
        }
        changed();
    });
    connect(m_editor, &QInkDoc::Editor::pageMoved, this, [this, changed](size_t from, size_t to) {
        if (from < m_thumbnails.size() && to < m_thumbnails.size()) {
            const auto begin = m_thumbnails.begin();
            if (from < to) {
                std::rotate(begin + static_cast<long>(from), begin + static_cast<long>(from) + 1, begin + static_cast<long>(to) + 1);
            } else {
                std::rotate(begin + static_cast<long>(to), begin + static_cast<long>(from), begin + static_cast<long>(from) + 1);
            }
        }
        changed();
    });
    connect(m_editor, &QInkDoc::Editor::pageChanged, this, changed);

    ++m_generation; // thumbnails of the other document still being drawn are let go
    layOut();
    if (isVisible()) {
        // At once, unlike after a change: nothing is being drawn on the pages.
        QTimer::singleShot(0, this, &PageList::refresh);
    }
}

void PageList::setCurrentPage(size_t pageNum)
{
    if (pageNum == m_currentPage && isVisible()) {
        return;
    }
    m_currentPage = pageNum;
    showCurrentPage();
    update();
}

void PageList::showCurrentPage()
{
    if (auto *area = qobject_cast<QScrollArea *>(scrollArea()); area && m_currentPage < m_rects.size()) {
        const QRect rect = thumbnailRect(m_currentPage).toAlignedRect().adjusted(0, 0, 0, labelHeight());
        area->ensureVisible(rect.center().x(), rect.center().y(), rect.width() / 2, rect.height() / 2 + Margin);
    }
}

size_t PageList::currentPage() const
{
    return m_currentPage;
}

QRectF PageList::thumbnailRect(size_t pageNum) const
{
    return pageNum < m_rects.size() ? m_rects.at(pageNum) : QRectF();
}

std::optional<size_t> PageList::pageAt(QPointF pos) const
{
    for (size_t i = 0; i < m_boxes.size(); ++i) {
        if (m_boxes.at(i).adjusted(0, 0, 0, labelHeight()).contains(pos)) {
            return i;
        }
    }
    return std::nullopt;
}

bool PageList::isThumbnailCurrent(size_t pageNum) const
{
    if (pageNum >= m_thumbnails.size() || pageNum >= m_editor->document().pages.size()) {
        return false;
    }
    const Thumbnail &thumbnail = m_thumbnails.at(pageNum);
    return !thumbnail.pixmap.isNull() && !thumbnail.pdfPictureCame && thumbnail.selection == selectionStamp(pageNum)
        && thumbnail.revision == m_editor->document().pages.at(pageNum).revision() && thumbnail.pixmap.size() == pixelSize(pageNum);
}

bool PageList::hasThumbnail(size_t pageNum) const
{
    return pageNum < m_thumbnails.size() && !m_thumbnails.at(pageNum).pixmap.isNull();
}

bool PageList::refreshScheduled() const
{
    return m_refreshTimer.isActive();
}

QSize PageList::sizeHint() const
{
    return QSize(180, heightForWidth(180));
}

bool PageList::hasHeightForWidth() const
{
    return true;
}

QSizeF PageList::thumbnailSize(const QInkDoc::Page &page, qreal width)
{
    // As wide as the list, but no more than this many times as high: a page of 20 by 14400 points
    // would make a picture of 65 MB, and a list nobody scrolls to the end of.
    constexpr qreal MostHeights = 3.0;
    const qreal shape = page.height() / page.width();
    return shape > MostHeights ? QSizeF(width * MostHeights / shape, width * MostHeights) : QSizeF(width, width * shape);
}

int PageList::heightForWidth(int width) const
{
    const auto &pages = m_editor->document().pages;
    const qreal thumbnailWidth = std::max(1, width - 2 * Margin);
    const int labelHeight = fontMetrics().height() + 2;
    qreal y = Margin;
    for (size_t i = 0; i < pages.size(); ++i) {
        y += thumbnailSize(pages.at(i), thumbnailWidth).height() + labelHeight + Margin;
    }
    return qCeil(y);
}

void PageList::menuAt(QPointF globalPos)
{
    if (const std::optional<size_t> pageNum = pageAt(mapFromGlobal(globalPos))) {
        Q_EMIT pageMenuRequested(*pageNum, globalPos.toPoint());
    }
}

size_t PageList::dropIndexAt(QPointF pos) const
{
    for (size_t i = 0; i < m_rects.size(); ++i) {
        if (pos.y() < m_rects.at(i).center().y()) {
            return i;
        }
    }
    return m_rects.size();
}

qreal PageList::gapY(size_t gapNum) const
{
    if (m_rects.empty()) {
        return Margin / 2.0;
    }
    if (gapNum == 0) {
        return m_rects.front().top() - Margin / 2.0;
    }
    return m_rects.at(gapNum - 1).bottom() + labelHeight() + Margin / 2.0;
}

void PageList::dragTo(QPointF globalPos)
{
    if (!m_dragged) {
        return;
    }
    m_dragPos = globalPos;
    m_dropGap = dropIndexAt(mapFromGlobal(globalPos));
    m_dropOutside = !inView(globalPos);
    // Near the top or bottom of the view, the list scrolls on while the page is held there.
    m_edgeStep = 0;
    if (QAbstractScrollArea *area = scrollArea()) {
        const QPointF inArea = area->viewport()->mapFromGlobal(globalPos);
        if (inArea.x() >= 0 && inArea.x() < area->viewport()->width()) {
            if (inArea.y() < ScrollEdge) {
                m_edgeStep = -ScrollEdge / 2;
            } else if (inArea.y() > area->viewport()->height() - ScrollEdge) {
                m_edgeStep = ScrollEdge / 2;
            }
        }
    }
    if (m_edgeStep == 0) {
        m_edgeTimer.stop();
    } else if (!m_edgeTimer.isActive()) {
        scrollAtEdge();
        m_edgeTimer.start();
    }
    update();
}

void PageList::scrollAtEdge()
{
    QAbstractScrollArea *area = scrollArea();
    if (!m_dragged || !area || m_edgeStep == 0) {
        m_edgeTimer.stop();
        return;
    }
    QScrollBar *bar = area->verticalScrollBar();
    bar->setValue(bar->value() + m_edgeStep);
    // The list moved under the pen.
    m_dropGap = dropIndexAt(mapFromGlobal(m_dragPos));
    update();
}

bool PageList::inView(QPointF globalPos) const
{
    const QAbstractScrollArea *area = scrollArea();
    const QWidget *view = area ? area->viewport() : this;
    return QRectF(view->rect()).contains(view->mapFromGlobal(globalPos));
}

void PageList::drop(QPointF globalPos)
{
    if (!m_dragged) {
        return;
    }
    const size_t from = *m_dragged;
    const size_t gap = dropIndexAt(mapFromGlobal(globalPos));
    m_dragged.reset();
    m_edgeTimer.stop();
    update();
    // Let go outside the list: the page stays.
    if (!inView(globalPos)) {
        return;
    }
    // The gaps just before and after the page leave it where it is.
    const size_t to = gap > from ? gap - 1 : gap;
    if (to != from) {
        Q_EMIT pageMoveRequested(from, to);
    }
}

int PageList::labelHeight() const
{
    return m_labelHeight;
}

void PageList::layOut()
{
    const auto &pages = m_editor->document().pages;
    m_thumbnails.resize(pages.size()); // a new document: thumbnails are told apart by revision
    m_rects.resize(pages.size());
    m_boxes.resize(pages.size());
    m_labelHeight = fontMetrics().height() + 2;
    const qreal width = std::max(1, this->width() - 2 * Margin);
    qreal y = Margin;
    for (size_t i = 0; i < pages.size(); ++i) {
        const QSizeF size = thumbnailSize(pages.at(i), width);
        m_boxes[i] = QRectF(Margin, y, width, size.height());
        m_rects[i] = QRectF(QPointF(Margin + (width - size.width()) / 2, y), size);
        y += size.height() + labelHeight() + Margin;
    }
    updateGeometry(); // heightForWidth()
    m_currentPage = std::min(m_currentPage, pages.empty() ? size_t(0) : pages.size() - 1);
    update();
}

qreal PageList::thumbnailZoom(size_t pageNum) const
{
    return thumbnailRect(pageNum).width() / m_editor->document().pages.at(pageNum).width();
}

QSize PageList::pixelSize(size_t pageNum) const
{
    // As the queue draws it.
    const QInkDoc::Page &page = m_editor->document().pages.at(pageNum);
    const qreal zoom = thumbnailZoom(pageNum);
    return QSize(page.pixelWidth(zoom, devicePixelRatioF()), page.pixelHeight(zoom, devicePixelRatioF()));
}

QRect PageList::visibleRect() const
{
    return visibleRegion().boundingRect();
}

void PageList::scheduleRefresh()
{
    if (!isVisible()) {
        return;
    }
    // While the canvas is busy, no timer runs: canvasSettled() starts it.
    if (canvasBusy()) {
        m_refreshWaiting = true;
    } else {
        m_refreshTimer.start();
    }
}

void PageList::canvasSettled()
{
    // Told at every change of the canvas's state, the pen going down too: thumbnails being drawn
    // are stopped, as each holds a copy of its page, which the stroke would then copy whole. They
    // are asked for again once the canvas settles.
    if (canvasBusy()) {
        if (m_drawQueue.running() + m_drawQueue.waiting() > 0) {
            m_drawQueue.request({});
            m_refreshWaiting = true;
        }
        return;
    }
    if (m_refreshWaiting) {
        m_refreshWaiting = false;
        scheduleRefresh();
    }
}

PageList::SelectionStamp PageList::selectionStamp(size_t pageNum) const
{
    if (!m_editor->isSelectionShown() || m_editor->selection().pageNum() != pageNum) {
        return SelectionStamp();
    }
    return SelectionStamp{static_cast<int>(m_editor->undoStack().index()), m_editor->selection().boundingRect()};
}

void PageList::dropFarThumbnails()
{
    const QRect sight = visibleRect();
    const QRect kept = sight.adjusted(0, -KeptViews * sight.height(), 0, KeptViews * sight.height());
    for (size_t i = 0; i < m_thumbnails.size() && i < m_rects.size(); ++i) {
        if (!m_thumbnails[i].pixmap.isNull() && !m_rects.at(i).intersects(kept)) {
            m_thumbnails[i] = Thumbnail();
        }
    }
}

void PageList::refresh()
{
    if (!isVisible()) {
        return;
    }
    if (canvasBusy()) {
        m_refreshWaiting = true; // until the canvas settles
        return;
    }
    dropFarThumbnails();
    const auto &pages = m_editor->document().pages;
    const QRect sight = visibleRect();
    m_askedSelection.resize(pages.size());
    std::vector<PageDrawRequest> wanted;
    for (size_t i = 0; i < pages.size() && i < m_rects.size(); ++i) {
        if (!m_rects.at(i).intersects(sight) || isThumbnailCurrent(i)) {
            continue;
        }
        const QInkDoc::Page &page = pages.at(i);
        PageDrawRequest request;
        request.pageNum = i;
        request.generation = m_generation;
        request.page = pages.share(i);
        request.settings = PageRenderer::Settings{thumbnailZoom(i), devicePixelRatioF()};
        // Its PDF page if drawn, stretched if drawn at another size; drawn again when it comes.
        if (page.hasPdf()) {
            request.pdf = m_pdfQueue.picture(page.pdf(), page.pdfPage(), pixelSize(i));
        }
        request.over = selectionOver(i);
        m_askedSelection[i] = selectionStamp(i);
        wanted.push_back(std::move(request));
    }
    if (!wanted.empty()) {
        requestPdfPages();
    }
    // Those asked for before and out of sight now, or current, are stopped.
    m_drawQueue.request(std::move(wanted));
}

void PageList::thumbnailDrawn(PageDrawResult &result)
{
    const size_t i = result.request.pageNum;
    const auto &pages = m_editor->document().pages;
    if (result.request.generation != m_generation || i >= pages.size() || i >= m_thumbnails.size() || i >= m_rects.size() || i >= m_askedSelection.size()
        || result.request.page->revision() != pages.at(i).revision() || m_askedSelection.at(i) != selectionStamp(i) || result.image.size() != pixelSize(i)) {
        return; // the page changed since: asked for again
    }
    const QInkDoc::Page &page = pages.at(i);
    // Drawn without its PDF page's picture of its size (with none, or one of another size
    // stretched), which came while it was drawn: drawn again with it.
    const bool pdfCame = page.hasPdf() && m_pdfQueue.hasPicture(page.pdf(), page.pdfPage(), pixelSize(i))
        && m_pdfQueue.picture(page.pdf(), page.pdfPage(), pixelSize(i)).cacheKey() != result.request.pdf.cacheKey();
    m_thumbnails[i] = Thumbnail{QPixmap::fromImage(std::move(result.image)), page.revision(), selectionStamp(i), pdfCame};
    update(m_rects.at(i).toAlignedRect().adjusted(-3, -3, 3, 3));
    if (pdfCame) {
        scheduleRefresh();
    }
}

std::shared_ptr<const QInkDoc::Page> PageList::selectionOver(size_t pageNum)
{
    const SelectionStamp stamp = selectionStamp(pageNum);
    if (stamp == SelectionStamp()) {
        if (!m_editor->isSelectionShown()) {
            m_over.reset(); // not kept once the selection is gone
            m_overStamp = SelectionStamp();
        }
        return nullptr;
    }
    if (!m_over || stamp != m_overStamp) {
        // Its elements alone: the selection's own painting adds its frame.
        m_over = std::make_shared<const QInkDoc::Page>(static_cast<const QInkDoc::Page &>(m_editor->selection()));
        m_overStamp = stamp;
    }
    return m_over;
}

void PageList::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    const auto &pages = m_editor->document().pages;
    const QRect region = event->rect();
    for (size_t i = 0; i < pages.size() && i < m_rects.size(); ++i) {
        const QRectF rect = m_rects.at(i);
        const QRectF label(m_boxes.at(i).left(), rect.bottom(), m_boxes.at(i).width(), labelHeight());
        if (!rect.united(label).adjusted(-3, -3, 3, 3).intersects(region)) {
            continue;
        }
        const Thumbnail &thumbnail = m_thumbnails.at(i);
        if (thumbnail.pixmap.isNull()) {
            painter.fillRect(rect, pages.at(i).backgroundColor());
        } else {
            painter.drawPixmap(rect, thumbnail.pixmap, QRectF(QPointF(), thumbnail.pixmap.size()));
        }
        const std::optional<QPointF> held = heldAt();
        if (i == m_currentPage || (held && pageAt(*held) == i)) {
            painter.setPen(QPen(palette().highlight(), 2));
            painter.drawRect(rect.adjusted(-1, -1, 1, 1));
        } else {
            painter.setPen(QPen(palette().mid(), 1));
            painter.drawRect(rect.adjusted(-0.5, -0.5, 0.5, 0.5));
        }
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(label, Qt::AlignCenter, QString::number(i + 1));
    }
    if (m_dragged && !m_dropOutside) {
        const qreal y = gapY(m_dropGap);
        painter.setPen(QPen(palette().highlight(), 2));
        painter.drawLine(QPointF(Margin, y), QPointF(width() - Margin, y));
    }
}

void PageList::resizeEvent(QResizeEvent *event)
{
    PanelList::resizeEvent(event);
    layOut();
    // Another width places the pages elsewhere: the page in view is brought back in sight.
    if (event->size().width() != event->oldSize().width()) {
        showCurrentPage();
    }
    scheduleRefresh();
}

void PageList::changeEvent(QEvent *event)
{
    PanelList::changeEvent(event);
    if (event->type() == QEvent::FontChange) {
        layOut();
    }
}

bool PageList::event(QEvent *event)
{
    if (event->type() == QEvent::DevicePixelRatioChange) {
        scheduleRefresh(); // thumbnails of the other pixel size are drawn again
    }
    return PanelList::event(event);
}

void PageList::hideEvent(QHideEvent *event)
{
    m_dragged.reset();
    m_edgeTimer.stop();
    m_drawQueue.request({}); // none drawn while hidden
    PanelList::hideEvent(event);
}

void PageList::showEvent(QShowEvent *event)
{
    PanelList::showEvent(event);
    if (!m_scrollConnected) {
        if (QAbstractScrollArea *area = scrollArea()) {
            connect(area->verticalScrollBar(), &QScrollBar::valueChanged, this, &PageList::scheduleRefresh);
            m_scrollConnected = true;
        }
    }
    layOut();
    scheduleRefresh();
}

QPixmap PageList::thumbnail(size_t pageNum) const
{
    return pageNum < m_thumbnails.size() ? m_thumbnails.at(pageNum).pixmap : QPixmap();
}

PdfRenderQueue &PageList::pdfQueue()
{
    return m_pdfQueue;
}

PageDrawQueue &PageList::drawQueue()
{
    return m_drawQueue;
}

void PageList::requestPdfPages()
{
    const auto &pages = m_editor->document().pages;
    const QRect sight = visibleRect();
    std::vector<PdfRenderQueue::Request> wanted;
    for (size_t i = 0; i < pages.size() && i < m_rects.size(); ++i) {
        if (pages[i].hasPdf() && m_rects.at(i).intersects(sight)) {
            wanted.push_back({pages[i].pdf(), pages[i].pdfPage(), pixelSize(i)});
        }
    }
    m_pdfQueue.keepOnly(QInkDoc::pdfEntryNames(pages));
    m_pdfQueue.request(wanted);
}

void PageList::pdfPictureReady(const QString &entryName, int pageIndex, QSize size)
{
    const auto &pages = m_editor->document().pages;
    bool stale = false;
    for (size_t i = 0; i < pages.size() && i < m_thumbnails.size(); ++i) {
        const QInkDoc::Page &page = pages[i];
        if (page.hasPdf() && page.pdf()->entryName == entryName && page.pdfPage() == pageIndex && m_thumbnails[i].pixmap.size() == size) {
            m_thumbnails[i].pdfPictureCame = true; // drawn again, with its picture
            stale = true;
        }
    }
    if (stale) {
        scheduleRefresh();
    }
}
