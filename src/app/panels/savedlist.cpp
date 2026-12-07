// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/panels/savedlist.h"
#include "app/panels/snippetstore.h"

#include <QPaintEvent>
#include <QPainter>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <utility>

SavedList::SavedList(SnippetStore &store, QWidget *parent)
    : PanelList(parent)
    , m_store(store)
{
    connect(&m_store, &SnippetStore::changed, this, [this] {
        // Drop the thumbnails of drawings that are gone.
        QSet<QString> ids;
        for (const Snippet &snippet : m_store.snippets()) {
            ids.insert(snippet.id);
        }
        for (auto it = m_thumbnails.begin(); it != m_thumbnails.end();) {
            it = ids.contains(it.key().section(QLatin1Char('/'), 0, 0)) ? std::next(it) : m_thumbnails.erase(it);
        }
        layOut();
    });
    connect(&gesture(), &ListGesture::menuRequested, this, &SavedList::menuAt);
    connect(&gesture(), &ListGesture::dragStarted, this, [this](QPointF globalPos) {
        m_dragged = itemAt(mapFromGlobal(globalPos));
        if (!m_dragged.isEmpty()) {
            update();
            Q_EMIT itemDragStarted(m_dragged, globalPos.toPoint());
        }
    });
    connect(&gesture(), &ListGesture::dragMoved, this, [this](QPointF globalPos) {
        if (!m_dragged.isEmpty()) {
            Q_EMIT itemDragMoved(globalPos.toPoint());
        }
    });
    connect(&gesture(), &ListGesture::dropped, this, [this](QPointF globalPos) {
        if (!m_dragged.isEmpty()) {
            const QString id = std::exchange(m_dragged, QString());
            update();
            Q_EMIT itemDropped(id, globalPos.toPoint());
        }
    });
    connect(&gesture(), &ListGesture::dragCancelled, this, [this] {
        if (!m_dragged.isEmpty()) {
            m_dragged.clear();
            update();
            Q_EMIT itemDragCancelled();
        }
    });
    layOut();
}

int SavedList::columns() const
{
    return std::max(1, (width() - Margin) / Cell);
}

QRectF SavedList::itemRect(qsizetype index) const
{
    if (index < 0 || index >= m_store.snippets().size()) {
        return QRectF();
    }
    const int column = static_cast<int>(index % columns());
    const int row = static_cast<int>(index / columns());
    return QRectF(Margin + column * Cell, Margin + row * Cell, Cell - Margin, Cell - Margin);
}

QString SavedList::itemAt(QPointF pos) const
{
    const QList<Snippet> &snippets = m_store.snippets();
    for (qsizetype i = 0; i < snippets.size(); ++i) {
        if (itemRect(i).contains(pos)) {
            return snippets.at(i).id;
        }
    }
    return QString();
}

bool SavedList::isThumbnailDrawn(const QString &id) const
{
    const QString prefix = id + QLatin1Char('/');
    for (auto it = m_thumbnails.constBegin(); it != m_thumbnails.constEnd(); ++it) {
        if (it.key().startsWith(prefix)) {
            return true;
        }
    }
    return false;
}

QString SavedList::dragged() const
{
    return m_dragged;
}

QPixmap SavedList::thumbnail(const QString &id, QSize size) const
{
    const Snippet *snippet = m_store.find(id);
    if (!snippet || size.isEmpty()) {
        return QPixmap();
    }
    const qreal ratio = devicePixelRatioF();
    const QString key =
        id + QLatin1Char('/') + QString::number(size.width()) + QLatin1Char('x') + QString::number(size.height()) + QLatin1Char('@') + QString::number(ratio);
    if (const auto it = m_thumbnails.constFind(key); it != m_thumbnails.constEnd()) {
        return *it;
    }
    // Drawn once the canvas settles.
    if (canvasBusy()) {
        m_thumbnailsWaiting = true;
        return QPixmap();
    }
    const QRectF box = SavedList::box(snippet->elements);
    // Fitted to the size, but a small drawing is not blown up beyond twice its size.
    const qreal zoom = box.isEmpty() ? 1.0 : std::min({size.width() / box.width(), size.height() / box.height(), 2.0});
    const QPixmap pixmap = picture(snippet->elements, zoom, ratio);
    m_thumbnails.insert(key, pixmap);
    return pixmap;
}

QRectF SavedList::box(const QInkDoc::Selection &elements)
{
    QRectF box;
    for (const auto &element : elements.elements()) {
        box = box.united(element->boundingRect());
    }
    return box;
}

QPixmap SavedList::picture(const QInkDoc::Selection &elements, qreal zoom, qreal ratio)
{
    const QRectF box = SavedList::box(elements);
    const QSizeF drawn = box.size() * zoom;
    QPixmap pixmap(QSize(qCeil(drawn.width() * ratio), qCeil(drawn.height() * ratio)).expandedTo(QSize(1, 1)));
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(-box.topLeft() * zoom);
    for (const auto &element : elements.elements()) {
        element->paint(painter, zoom);
    }
    return pixmap;
}

void SavedList::canvasSettled()
{
    if (m_thumbnailsWaiting) {
        m_thumbnailsWaiting = false;
        update();
    }
}

QSize SavedList::sizeHint() const
{
    return QSize(Cell + Margin, minimumHeight());
}

void SavedList::menuAt(QPointF globalPos)
{
    const QString id = itemAt(mapFromGlobal(globalPos));
    if (!id.isEmpty()) {
        Q_EMIT itemMenuRequested(id, globalPos.toPoint());
    }
}

void SavedList::layOut()
{
    const qsizetype count = m_store.snippets().size();
    const qsizetype rows = (count + columns() - 1) / columns();
    setMinimumHeight(static_cast<int>(Margin + rows * Cell));
    update();
}

void SavedList::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    const QList<Snippet> &snippets = m_store.snippets();
    for (qsizetype i = 0; i < snippets.size(); ++i) {
        const QRectF rect = itemRect(i);
        if (!rect.adjusted(-1, -1, 1, 1).intersects(event->rect())) {
            continue;
        }
        painter.fillRect(rect, palette().base());
        const QRectF inside = rect.adjusted(Margin / 2.0, Margin / 2.0, -Margin / 2.0, -Margin / 2.0);
        const QPixmap pixmap = thumbnail(snippets.at(i).id, inside.size().toSize());
        if (!pixmap.isNull()) {
            const QSizeF size = pixmap.deviceIndependentSize();
            painter.drawPixmap(QRectF(inside.center() - QPointF(size.width(), size.height()) / 2, size), pixmap, QRectF(pixmap.rect()));
        }
        const std::optional<QPointF> held = heldAt();
        const bool dragged = snippets.at(i).id == m_dragged || (held && itemRect(i).contains(*held));
        painter.setPen(dragged ? QPen(palette().highlight(), 2) : QPen(palette().mid(), 1));
        painter.drawRect(rect.adjusted(-0.5, -0.5, 0.5, 0.5));
    }
}

void SavedList::resizeEvent(QResizeEvent *event)
{
    PanelList::resizeEvent(event);
    layOut();
}
