// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef ELEMENT_H
#define ELEMENT_H

#include "core/geometry.h"

#include <QPainter>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <memory>
#include <optional>

namespace QInkDoc
{

class Element
{
public:
    Element();
    virtual ~Element()
    {
    }

    virtual void paint(QPainter &painter, qreal zoom, bool last = false) const = 0;
    virtual void toXml(QXmlStreamWriter &writer) const = 0;
    // Reads the element the reader is at, up to its end. False if something in it could not be used
    // and was put right or left out.
    virtual bool fromXml(QXmlStreamReader &reader) = 0;
    virtual std::unique_ptr<Element> clone() const = 0;
    virtual QRectF boundingRect() const = 0;
    virtual void transform(QTransform _transform) = 0;
    virtual bool containedInPolygon(const QInk::Lasso &lasso) const = 0;
    // The angle the element is turned by, in degrees as QTransform::rotate() takes them, if it has
    // a direction of its own: text and pictures have one, a stroke has none.
    virtual std::optional<qreal> angle() const = 0;
};

}

#endif // ELEMENT_H
