// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/panels/pagelist.h"
#include "core/editing/editor.h"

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
    , m_editor(editor)
{
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(RefreshDelay);
    connect(&m_refreshTimer, &QTimer::timeout, this, &PageList::refresh);

    // Every change to the document is an undo step, or a new document (modifiedChanged).
    const auto changed = [this] {
        layOut();
        scheduleRefresh();
    };
    connect(&m_editor.undoStack(), &QUndoStack::indexChanged, this, changed);
    connect(&m_editor, &QInkDoc::Editor::modifiedChanged, this, changed);
    connect(&m_editor, &QInkDoc::Editor::pageInserted, this, [this, changed](size_t pageNum) {
        if (pageNum <= m_thumbnails.size()) {
            m_thumbnails.insert(m_thumbnails.begin() + static_cast<long>(pageNum), Thumbnail());
        }
        changed();
    });
    connect(&m_editor, &QInkDoc::Editor::pageRemoved, this, [this, changed](size_t pageNum) {
        if (pageNum < m_thumbnails.size()) {
            m_thumbnails.erase(m_thumbnails.begin() + static_cast<long>(pageNum));
        }
        changed();
    });
    connect(&m_editor, &QInkDoc::Editor::pageMoved, this, [this, changed](size_t from, size_t to) {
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
    connect(&m_editor, &QInkDoc::Editor::pageChanged, this, changed);

    connect(&gesture(), &ListGesture::tapped, this, [this](QPointF globalPos) {
        if (const std::optional<size_t> pageNum = pageAt(mapFromGlobal(globalPos))) {
            Q_EMIT pageClicked(*pageNum);
        }
    });
    layOut();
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
    for (size_t i = 0; i < m_rects.size(); ++i) {
        if (m_rects.at(i).adjusted(0, 0, 0, labelHeight()).contains(pos)) {
            return i;
        }
    }
    return std::nullopt;
}

bool PageList::isThumbnailCurrent(size_t pageNum) const
{
    if (pageNum >= m_thumbnails.size() || pageNum >= m_editor.document().pages.size()) {
        return false;
    }
    const Thumbnail &thumbnail = m_thumbnails.at(pageNum);
    return !thumbnail.pixmap.isNull() && thumbnail.revision == m_editor.document().pages.at(pageNum).revision()
        && thumbnail.pixmap.size() == pixelSize(pageNum);
}

void PageList::setCanvasBusy(std::function<bool()> busy)
{
    m_canvasBusy = std::move(busy);
}

QSize PageList::sizeHint() const
{
    return QSize(180, minimumHeight());
}

void PageList::menuAt(QPointF globalPos)
{
    Q_UNUSED(globalPos)
}

int PageList::labelHeight() const
{
    return fontMetrics().height() + 2;
}

void PageList::layOut()
{
    const auto &pages = m_editor.document().pages;
    m_thumbnails.resize(pages.size()); // a new document: thumbnails are told apart by revision
    m_rects.resize(pages.size());
    const qreal width = std::max(1, this->width() - 2 * Margin);
    qreal y = Margin;
    for (size_t i = 0; i < pages.size(); ++i) {
        const qreal height = width * pages.at(i).height() / pages.at(i).width();
        m_rects[i] = QRectF(Margin, y, width, height);
        y += height + labelHeight() + Margin;
    }
    setMinimumHeight(qCeil(y));
    m_currentPage = std::min(m_currentPage, pages.empty() ? size_t(0) : pages.size() - 1);
    update();
}

QSize PageList::pixelSize(size_t pageNum) const
{
    const QSizeF size = thumbnailRect(pageNum).size() * devicePixelRatioF();
    return QSize(qCeil(size.width()), qCeil(size.height()));
}

QRect PageList::visibleRect() const
{
    return visibleRegion().boundingRect();
}

void PageList::scheduleRefresh()
{
    if (isVisible()) {
        m_refreshTimer.start();
    }
}

void PageList::refresh()
{
    if (!isVisible()) {
        return;
    }
    if (m_canvasBusy && m_canvasBusy()) {
        m_refreshTimer.start(); // once the canvas is done
        return;
    }
    auto &pages = m_editor.document().pages;
    const QRect sight = visibleRect();
    bool drawn = false;
    for (size_t i = 0; i < pages.size() && i < m_rects.size(); ++i) {
        if (!m_rects.at(i).intersects(sight) || isThumbnailCurrent(i)) {
            continue;
        }
        QInkDoc::Page &page = pages.at(i);
        const QSize size = pixelSize(i);
        QPixmap pixmap(size);
        pixmap.setDevicePixelRatio(devicePixelRatioF());
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        const qreal zoom = m_rects.at(i).width() / page.width();
        page.paintBackground(painter, zoom);
        page.paint(painter, zoom);
        painter.end();
        m_thumbnails[i] = Thumbnail{pixmap, page.revision()};
        drawn = true;
    }
    if (drawn) {
        update();
    }
}

void PageList::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    const auto &pages = m_editor.document().pages;
    const QRect region = event->rect();
    for (size_t i = 0; i < pages.size() && i < m_rects.size(); ++i) {
        const QRectF rect = m_rects.at(i);
        const QRectF label(rect.left(), rect.bottom(), rect.width(), labelHeight());
        if (!rect.united(label).adjusted(-3, -3, 3, 3).intersects(region)) {
            continue;
        }
        const Thumbnail &thumbnail = m_thumbnails.at(i);
        if (thumbnail.pixmap.isNull()) {
            painter.fillRect(rect, pages.at(i).backgroundColor());
        } else {
            painter.drawPixmap(rect, thumbnail.pixmap, QRectF(QPointF(), thumbnail.pixmap.size()));
        }
        if (i == m_currentPage) {
            painter.setPen(QPen(palette().highlight(), 2));
            painter.drawRect(rect.adjusted(-1, -1, 1, 1));
        } else {
            painter.setPen(QPen(palette().mid(), 1));
            painter.drawRect(rect.adjusted(-0.5, -0.5, 0.5, 0.5));
        }
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(label, Qt::AlignCenter, QString::number(i + 1));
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
