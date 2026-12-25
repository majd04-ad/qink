// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests work in canvas positions, as the tools do. Where those are on the canvas's widget, for
// events sent to it, and what it shows there.

#ifndef CANVASVIEW_H
#define CANVASVIEW_H

#include "app/canvas/widget.h"

#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QTest>

// A canvas position, on the widget.
inline QPointF onWidget(const Widget &canvas, QPointF canvasPos)
{
    return canvas.mapFromParent(canvas.toView(canvasPos));
}

// The part of the canvas the view shows.
inline QRect canvasInView(const Widget &canvas)
{
    const QRect lies = canvas.canvasRect();
    return (lies & canvas.parentWidget()->rect()).translated(-lies.topLeft());
}

// The picture of a part of the canvas, which must be in view.
inline QImage pictureOf(Widget &canvas, QRect canvasRect)
{
    if (!canvasInView(canvas).contains(canvasRect)) {
        qCritical() << canvasRect << "is not in view:" << canvasInView(canvas);
        QTest::qFail("a picture of what is not in view", __FILE__, __LINE__);
        return QImage();
    }
    return canvas.grab(QRect(onWidget(canvas, canvasRect.topLeft()).toPoint(), canvasRect.size())).toImage();
}

// A picture as large as the canvas, of which only a part was in view: the rest is magenta, a colour no
// test draws in, and looking at a pixel there fails the test, whatever it expects of it.
class CanvasPicture : public QImage
{
public:
    using QImage::QImage;

    QColor pixelColor(QPoint pos) const
    {
        const QColor color = QImage::pixelColor(pos);
        if (color == QColor(Qt::magenta)) {
            qCritical() << pos << "was not in view";
            QTest::qFail("a pixel of what is not in view", __FILE__, __LINE__);
        }
        return color;
    }
    QColor pixelColor(int x, int y) const
    {
        return pixelColor(QPoint(x, y));
    }
};

// The canvas, in the screen's pixels, with what is in view in its place.
inline CanvasPicture pictureOfAll(Widget &canvas)
{
    const QImage seen = pictureOf(canvas, canvasInView(canvas));
    const qreal scale = seen.devicePixelRatio();
    CanvasPicture all((QSizeF(canvas.canvasRect().size()) * scale).toSize(), QImage::Format_RGB32);
    all.fill(Qt::magenta);
    all.setDevicePixelRatio(scale);
    QPainter painter(&all);
    painter.drawImage(QPointF(canvasInView(canvas).topLeft()), seen);
    return all;
}

#endif // CANVASVIEW_H
