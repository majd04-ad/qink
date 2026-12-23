// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NOMEMORY_H
#define NOMEMORY_H

#include "core/model/element.h"

#include <atomic>
#include <memory>
#include <new>
#include <optional>

// An element there is no memory to write or draw, while fails is set: what an allocation that
// fails does deep inside a save, an export or the drawing of a page, wherever they run.
class NoMemory : public QInkDoc::Element
{
public:
    static inline std::atomic_bool fails = false;

    void paint(QPainter &, qreal) const override
    {
        failIfSet();
    }
    void toXml(QXmlStreamWriter &) const override
    {
        failIfSet();
    }
    bool fromXml(QXmlStreamReader &) override
    {
        return true;
    }
    std::unique_ptr<QInkDoc::Element> clone() const override
    {
        return std::make_unique<NoMemory>();
    }
    QRectF boundingRect() const override
    {
        return QRectF(10, 10, 100, 100);
    }
    void transform(QTransform) override
    {
    }
    bool containedInPolygon(const QInk::Lasso &) const override
    {
        return false;
    }
    std::optional<qreal> angle() const override
    {
        return std::nullopt;
    }

private:
    static void failIfSet()
    {
        if (fails) {
            throw std::bad_alloc();
        }
    }
};

#endif // NOMEMORY_H
