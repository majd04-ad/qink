// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/model/page.h"
#include "core/formats/numbertext.h"
#include "core/geometry.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include <QPainter>

#include <algorithm>
#include <atomic>

#include <cmath>
#include <memory>
#include <optional>

namespace QInkDoc
{

namespace
{
std::atomic<quint64> revisions{0};

// A4 in whole points, as Qt has it (QPageSize::A4).
constexpr qreal A4Width = 595.0;
constexpr qreal A4Height = 842.0;
}

Page::Page()
{
    // A4, with a white background
    setWidth(A4Width);
    setHeight(A4Height);
    setBackgroundColor(QColor(255, 255, 255));
}

Page::Page(const Page &page)
{
    size_t numElements = page.m_elements.size();
    for (size_t i = 0; i < numElements; i++) {
        m_elements.push_back(page.m_elements[i]->clone());
    }
    m_bounds = page.m_bounds;
    m_width = page.width();
    m_height = page.height();
    setBackgroundColor(page.backgroundColor());
    m_background = page.m_background;
    m_pdf = page.m_pdf;
    m_pdfPage = page.m_pdfPage;
    m_revision = page.m_revision;
    m_otherChange = page.m_otherChange;
    m_appends = page.m_appends;
}

Page &Page::operator=(Page const &page)
{
    if (this == &page) {
        return *this;
    }
    m_elements.clear();
    size_t numElements = page.m_elements.size();
    for (size_t i = 0; i < numElements; i++) {
        m_elements.push_back(page.m_elements[i]->clone());
    }
    m_bounds = page.m_bounds;
    m_width = page.width();
    m_height = page.height();
    setBackgroundColor(page.backgroundColor());
    m_background = page.m_background;
    m_pdf = page.m_pdf;
    m_pdfPage = page.m_pdfPage;
    m_revision = page.m_revision;
    m_otherChange = page.m_otherChange;
    m_appends = page.m_appends;
    return *this;
}

void Page::setPdf(PdfRef source, int pageIndex)
{
    m_pdf = std::move(source);
    m_pdfPage = m_pdf ? pageIndex : -1;
    changed();
}

const PdfRef &Page::pdf() const
{
    return m_pdf;
}

int Page::pdfPage() const
{
    return m_pdfPage;
}

bool Page::hasPdf() const
{
    return m_pdf != nullptr;
}

qreal Page::height() const
{
    return m_height;
}

qreal Page::width() const
{
    return m_width;
}

static int pixels(qreal length)
{
    constexpr qreal Most = 1e9; // within an int, whatever the size and the zoom
    return static_cast<int>(std::ceil(std::min(Most, length)));
}

int Page::pixelHeight(const qreal zoom, qreal devicePixelRatio) const
{
    return pixels(m_height * zoom * devicePixelRatio);
}

int Page::pixelWidth(const qreal zoom, qreal devicePixelRatio) const
{
    return pixels(m_width * zoom * devicePixelRatio);
}

bool Page::setSizeFrom(QStringView width, QStringView height)
{
    bool sound = true;
    const auto side = [&sound](QStringView text, qreal usual) {
        if (text.isEmpty()) {
            return usual;
        }
        const std::optional<double> read = NumberText::read(text);
        const qreal length = read && *read > 0.0 ? std::clamp(*read, MinSide, MaxSide) : usual;
        sound &= read == length;
        return length;
    };
    setWidth(side(width, A4Width));
    setHeight(side(height, A4Height));
    return sound;
}

void Page::setHeight(qreal height)
{
    if (height > 0 && std::isfinite(height)) {
        m_height = height;
        changed();
    }
}

void Page::setWidth(qreal width)
{
    if (width > 0 && std::isfinite(width)) {
        m_width = width;
        changed();
    }
}

void Page::paint(QPainter &painter, qreal zoom, QRectF region) const
{
    paint(painter, zoom, region, nullptr);
}

void Page::paint(QPainter &painter, qreal zoom, QRectF region, const std::atomic_bool *stop) const
{
    for (size_t i = 0; i < m_elements.size(); ++i) {
        if (stop && stop->load(std::memory_order_relaxed)) {
            return;
        }
        if (region.isNull() || QInk::boxesMeet(m_bounds[i], region)) {
            m_elements[i]->paint(painter, zoom);
        }
    }
}

void Page::setBackgroundColor(QColor backgroundColor)
{
    m_backgroundColor = backgroundColor;
    changed();
}

QColor Page::backgroundColor() const
{
    return m_backgroundColor;
}

void Page::setBackground(const PageBackground &background)
{
    m_background = background;
    changed();
}

const PageBackground &Page::background() const
{
    return m_background;
}

void Page::paintBackground(QPainter &painter, qreal zoom, QRectF region) const
{
    painter.save();
    painter.scale(zoom, zoom);
    m_background.paint(painter, QSizeF(m_width, m_height), m_backgroundColor, region);
    painter.restore();
}

quint64 Page::revision() const
{
    return m_revision;
}

void Page::changed()
{
    m_revision = ++revisions;
    m_otherChange = m_revision;
    m_appends.clear();
}

void Page::appended()
{
    m_revision = ++revisions;
    m_appends.push_back(m_revision);
}

std::optional<size_t> Page::appendedSince(quint64 revision) const
{
    if (revision == m_otherChange) {
        return m_appends.size();
    }
    const auto at = std::lower_bound(m_appends.cbegin(), m_appends.cend(), revision);
    if (at == m_appends.cend() || *at != revision) {
        return std::nullopt;
    }
    return static_cast<size_t>(m_appends.cend() - at - 1);
}

const QRectF &Page::dirtyRect() const
{
    return m_dirtyRect;
}

void Page::clearDirtyRect() const
{
    m_dirtyRect = QRectF(0.0, 0.0, 0.0, 0.0);
}

bool Page::changePenWidth(size_t elementNum, qreal penWidth)
{
    if (elementNum >= m_elements.size() || m_elements.empty()) {
        return false;
    } else {
        auto stroke = dynamic_cast<Stroke *>(m_elements[elementNum].get());
        if (nullptr != stroke) {
            stroke->penWidth = penWidth;
            elementChanged(elementNum);
            return true;
        }
    }
    return false;
}

bool Page::changeFont(size_t elementNum, QFont font)
{
    if (elementNum >= m_elements.size() || m_elements.empty()) {
        return false;
    } else {
        auto text = dynamic_cast<Text *>(m_elements[elementNum].get());
        if (nullptr != text) {
            text->m_font = font;
            elementChanged(elementNum);
            return true;
        }
    }
    return false;
}

bool Page::changeStrokeColor(size_t elementNum, QColor color)
{
    if (elementNum >= m_elements.size() || m_elements.empty()) {
        return false;
    } else {
        auto stroke = dynamic_cast<Stroke *>(m_elements[elementNum].get());
        if (nullptr != stroke) {
            // A highlight stays as see-through as it was.
            const int alpha = stroke->color.alpha();
            stroke->color = color;
            stroke->color.setAlpha(alpha);
            elementChanged(elementNum);
            return true;
        }
        auto text = dynamic_cast<Text *>(m_elements[elementNum].get());
        if (nullptr != text) {
            text->m_color = color;
            elementChanged(elementNum);
            return true;
        }
    }
    return false;
}

bool Page::changeStrokePattern(size_t elementNum, QVector<qreal> pattern)
{
    if (elementNum >= m_elements.size() || m_elements.empty()) {
        return false;
    } else {
        auto stroke = dynamic_cast<Stroke *>(m_elements[elementNum].get());
        if (nullptr != stroke) {
            stroke->pattern = pattern;
            elementChanged(elementNum);
            return true;
        }
    }
    return false;
}

ElementList Page::elements() const
{
    return m_elements;
}

const QRectF &Page::elementBounds(size_t i) const
{
    return m_bounds[i];
}

void Page::elementChanged(size_t i)
{
    const QRectF bounds = m_elements[i]->boundingRect();
    m_dirtyRect = m_dirtyRect.united(m_bounds[i]).united(bounds);
    m_bounds[i] = bounds;
    changed();
}

void Page::elementsChanged()
{
    m_bounds.clear();
    m_bounds.reserve(m_elements.size());
    for (const auto &element : m_elements) {
        m_bounds.push_back(element->boundingRect());
    }
    changed();
}

std::vector<QPair<std::unique_ptr<Element>, size_t>> Page::getElements(QPolygonF selectionPolygon) const
{
    std::vector<QPair<std::unique_ptr<Element>, size_t>> elementsAndPositions;
    // An element whose box misses the lasso's neither touches it nor lies inside it: only the
    // others are tested point by point. Boxes only touching, or with no width or height, meet.
    const QInk::Lasso lasso(selectionPolygon);
    const QRectF lassoBox = selectionPolygon.boundingRect();

    for (size_t i = m_elements.size(); i != 0; --i) {
        auto element = m_elements.at(i - 1).get();
        if (QInk::boxesMeet(m_bounds[i - 1], lassoBox) && element->containedInPolygon(lasso)) {
            // add selected element and positions to return vector
            QPair<std::unique_ptr<Element>, size_t> eAndP;
            eAndP.first = element->clone();
            eAndP.second = i - 1;
            elementsAndPositions.push_back(std::move(eAndP));
        }
    }

    return elementsAndPositions;
}

void Page::removeElementAt(size_t i)
{
    m_dirtyRect = m_dirtyRect.united(m_bounds[i]);
    changed();
    m_elements.erase(m_elements.begin() + static_cast<long>(i));
    m_bounds.erase(m_bounds.begin() + static_cast<long>(i));
}

void Page::removeFirstElement()
{
    removeElementAt(0);
}

void Page::removeLastElement()
{
    removeElementAt(m_elements.size() - 1);
}

void Page::insertElements(const std::vector<QPair<std::unique_ptr<Element>, size_t>> &elementsAndPositions)
{
    // One pass: the positions are where each element ends up, given last first (as getElements
    // gives them), so the inserted elements are walked from the back, beside the old ones.
    if (elementsAndPositions.empty()) {
        return;
    }
    const size_t size = m_elements.size() + elementsAndPositions.size();
    Q_ASSERT(elementsAndPositions.front().second < size);
    Q_ASSERT(std::adjacent_find(elementsAndPositions.begin(),
                                elementsAndPositions.end(),
                                [](const auto &a, const auto &b) {
                                    return a.second <= b.second;
                                })
             == elementsAndPositions.end());
    std::vector<std::unique_ptr<Element>> elements;
    std::vector<QRectF> bounds;
    elements.reserve(size);
    bounds.reserve(size);
    auto inserted = elementsAndPositions.rbegin();
    size_t old = 0;
    for (size_t position = 0; position < size; ++position) {
        if (inserted != elementsAndPositions.rend() && inserted->second == position) {
            std::unique_ptr<Element> element = inserted->first->clone();
            bounds.push_back(element->boundingRect());
            m_dirtyRect = m_dirtyRect.united(bounds.back());
            elements.push_back(std::move(element));
            ++inserted;
        } else {
            elements.push_back(std::move(m_elements[old]));
            bounds.push_back(m_bounds[old]);
            ++old;
        }
    }
    m_elements = std::move(elements);
    m_bounds = std::move(bounds);
    changed();
}

void Page::insertElement(size_t position, std::unique_ptr<Element> element)
{
    const QRectF bounds = element->boundingRect();
    m_dirtyRect = m_dirtyRect.united(bounds);
    changed();
    m_elements.insert(m_elements.begin() + static_cast<long>(position), std::move(element));
    m_bounds.insert(m_bounds.begin() + static_cast<long>(position), bounds);
}

void Page::appendElement(std::unique_ptr<Element> element)
{
    const QRectF bounds = element->boundingRect();
    m_dirtyRect = m_dirtyRect.united(bounds);
    appended();
    m_elements.push_back(std::move(element));
    m_bounds.push_back(bounds);
}

void Page::prependElement(std::unique_ptr<Element> element)
{
    const QRectF bounds = element->boundingRect();
    m_dirtyRect = m_dirtyRect.united(bounds);
    changed();
    m_elements.insert(m_elements.begin(), std::move(element));
    m_bounds.insert(m_bounds.begin(), bounds);
}

void Page::appendElements(ElementList elements)
{
    for (const auto &element : elements) {
        appendElement(element->clone());
    }
}

void Page::prependElements(ElementList elements)
{
    // Prepend from the last element to the first, so that the elements keep their order.
    for (size_t i = elements.size(); i-- > 0;) {
        prependElement(elements[i]->clone());
    }
}
}
