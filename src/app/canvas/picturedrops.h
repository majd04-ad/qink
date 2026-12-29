// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PICTUREDROPS_H
#define PICTUREDROPS_H

#include <QObject>
#include <QPointF>
#include <QSize>
#include <QString>

class PenGestures;
class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class Widget;

// Pictures dragged from other applications over the canvas and dropped on a page: a picture file, or
// the picture itself.
class PictureDrops : public QObject
{
    Q_OBJECT

public:
    PictureDrops(Widget &canvas, PenGestures &gestures);

    // The canvas's events of a drag. One is accepted if what is dragged can be dropped there.
    void enter(QDragEnterEvent *event);
    void move(QDragMoveEvent *event);
    // Adds the picture at a canvas position, as the selection.
    void drop(QDropEvent *event, QPointF canvasPos);

signals:
    // The picture dropped was not added, as it cannot be read (name: its file's, if any); or it was,
    // made smaller to what a document holds.
    void pictureUnreadable(const QString &name);
    void pictureMadeSmaller(QSize from, QSize to);

private:
    Widget &m_canvas;
    PenGestures &m_gestures;
};

#endif // PICTUREDROPS_H
