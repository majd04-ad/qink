// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SAVEDLIST_H
#define SAVEDLIST_H

#include "app/panels/panellist.h"

#include <QHash>
#include <QPixmap>
#include <QString>

class SnippetStore;

namespace QInkDoc
{
class Selection;
}

// The side panel's Saved tab: the kept drawings as a grid of thumbnails, newest first, each drawn
// to fit its cell on the base colour. The pen or the mouse drags one at once, a finger after a
// press and hold; a side button, the right button or a finger's hold lifted in place asks for its
// menu.
class SavedList : public PanelList
{
    Q_OBJECT
public:
    static constexpr int Cell = 112; // a square, with its margin
    static constexpr int Margin = 8;

    SavedList(SnippetStore &store, QWidget *parent = nullptr);

    // Where the drawing at index (newest first) is in the list.
    QRectF itemRect(qsizetype index) const;
    // The id of the drawing at pos (in the list); empty if none.
    QString itemAt(QPointF pos) const;
    // The id of the drawing being dragged; empty if none.
    QString dragged() const;
    // Whether the drawing's thumbnail is drawn, at some size.
    bool isThumbnailDrawn(const QString &id) const;
    // A picture of the drawing, at most size, for showing it.
    QPixmap thumbnail(const QString &id, QSize size) const;
    // A picture of elements at a zoom, for a screen of the pixel ratio; its top left is their box's.
    static QPixmap picture(const QInkDoc::Selection &elements, qreal zoom, qreal ratio);
    // The box of elements.
    static QRectF box(const QInkDoc::Selection &elements);

    QSize sizeHint() const override;
    void canvasSettled() override;

Q_SIGNALS:
    void itemMenuRequested(const QString &id, QPoint globalPos);
    void itemDragStarted(const QString &id, QPoint globalPos);
    void itemDragMoved(QPoint globalPos);
    void itemDropped(const QString &id, QPoint globalPos);
    // A drag ended without a drop: the list was hidden or a hand took over.
    void itemDragCancelled();

protected:
    void menuAt(QPointF globalPos) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void layOut();
    int columns() const;

    SnippetStore &m_store;
    QString m_dragged;
    // Thumbnails by id and pixel size: a drawing never changes, only goes.
    mutable QHash<QString, QPixmap> m_thumbnails;
    mutable bool m_thumbnailsWaiting = false; // for the canvas to settle
};

#endif // SAVEDLIST_H
