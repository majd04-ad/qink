// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// A canvas in a scroll area of its own, without a main window, showing a document of the tests'
// data.

#ifndef TESTCANVAS_H
#define TESTCANVAS_H

#include "app/canvas/widget.h"
#include "canvasview.h"
#include "core/editing/commands.h"
#include "core/formats/qinkdoc.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QMouseEvent>
#include <QUndoStack>
#include <QXmlStreamWriter>

#include <memory>

inline QString dataFile(const QString &name)
{
    return QStringLiteral(QINK_TEST_DATA_DIR "/") + name;
}

inline std::unique_ptr<QInkDoc::Element> strokeAt(qreal x, qreal y)
{
    QInkDoc::Stroke stroke;
    stroke.points = QPolygonF({QPointF(x, y), QPointF(x + 10, y + 5)});
    stroke.pressures = {1.0, 1.0};
    stroke.color = QInkDoc::blue;
    stroke.penWidth = 1.41;
    stroke.pattern = QInkDoc::solidLinePattern;
    return stroke.clone();
}

// The full contents of a page (size, background and every element as .moj XML),
// so that two states can be compared exactly.
inline QByteArray snapshot(const QInkDoc::Page &page)
{
    QByteArray xml;
    QXmlStreamWriter writer(&xml);
    writer.writeStartElement(QStringLiteral("page"));
    writer.writeAttribute(QStringLiteral("size"), QStringLiteral("%1x%2").arg(page.width()).arg(page.height()));
    writer.writeAttribute(QStringLiteral("background"), page.backgroundColor().name(QColor::HexArgb));
    for (const auto &element : page.elements()) {
        element->toXml(writer);
    }
    writer.writeEndElement();
    return xml;
}

inline QByteArray snapshot(const QInkDoc::Document &document)
{
    QByteArray all;
    for (const auto &page : document.pages) {
        all.append(snapshot(page));
    }
    return all;
}

// A Widget wired up like MainWindow does it, showing a sample document (or an
// empty one for an empty file name), opened the way File > Open does it.
struct Canvas {
    QAbstractScrollArea area;
    Widget *widget;

    explicit Canvas(const QString &file = QStringLiteral("MrWriter.moj"))
    {
        area.resize(800, 600);
        widget = new Widget(&area);
        area.show();

        QInkDoc::Document document;
        if (!file.isEmpty() && !document.loadQInk(dataFile(file))) {
            qFatal("cannot load %s", qPrintable(file));
        }
        widget->setDocument(document);
    }

    QInkDoc::Document &document()
    {
        return widget->editor().document();
    }

    QInkDoc::Page &page(size_t pageNum = 0)
    {
        return widget->editor().document().pages.edit(pageNum);
    }

    QUndoStack &stack()
    {
        return widget->editor().undoStack();
    }

    // Lassoes the given rectangle of page 0 (clockwise, so touched elements are selected).
    void select(QRectF rect)
    {
        QInkDoc::Selection selection;
        selection.setSelectionPolygon(QPolygonF({rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()}));
        stack().push(new CreateSelectionCommand(&widget->editor(), 0, selection));
    }

    // Two A4 pages at zoom 1: page 0 covers y 0-842 on the canvas, the gap
    // between the pages 842-852, page 1 starts at 852.
    void twoPages()
    {
        stack().push(new AddPageCommand(&widget->editor(), 1));
        widget->zoomTo(1.0);
        widget->setCurrentTool(Widget::Tool::PEN);
    }

    // Sends the mouse event the pen tool reacts to, at a canvas position.
    void pen(QEvent::Type type, QPointF pos)
    {
        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, onWidget(*widget, pos), widget->toGlobal(pos), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    }

    // Draws a pen stroke through the given canvas positions.
    void draw(const QList<QPointF> &path)
    {
        pen(QEvent::MouseButtonPress, path.first());
        for (qsizetype i = 1; i < path.size(); ++i) {
            pen(QEvent::MouseMove, path.at(i));
        }
        pen(QEvent::MouseButtonRelease, path.last());
    }

    const QInkDoc::Stroke *stroke(size_t pageNum, size_t elementNum)
    {
        return dynamic_cast<const QInkDoc::Stroke *>(page(pageNum).elements().at(elementNum).get());
    }
};

#endif // TESTCANVAS_H
