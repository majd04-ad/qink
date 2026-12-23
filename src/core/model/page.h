// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PAGE_H
#define PAGE_H

#include <atomic>
#include <memory>
#include <optional>
#include <set>
#include <vector>

#include "core/model/element.h"
#include "core/model/elementlist.h"
#include "core/model/pagebackground.h"
#include "core/model/pdfsource.h"

namespace QInkDoc
{

class Page
{
public:
    Page();
    Page(const Page &page);
    Page &operator=(Page const &page);
    // Moved, its elements are taken as they are, not copied.
    Page(Page &&page) noexcept = default;
    Page &operator=(Page &&page) noexcept = default;
    virtual ~Page()
    {
    }

    qreal width() const;
    qreal height() const;

    // The size of the page in pixels at the given zoom and display scale (device pixel ratio, such
    // as 1.25 at 125%), rounded up so that a buffer of that size covers the whole page.
    int pixelHeight(const qreal zoom, qreal devicePixelRatio = 1.0) const;
    int pixelWidth(const qreal zoom, qreal devicePixelRatio = 1.0) const;

    void setWidth(qreal width);
    // What a side may measure, in points, in a file (docs/file-format.md): up to 200 inches, as in
    // a PDF.
    static constexpr qreal MinSide = 1.0;
    static constexpr qreal MaxSide = 14400.0;
    // Takes the size a file gives, a side past the bounds as the bound it is past and one that is
    // no size as A4's. False if it could not be taken as it is; a side not given is A4's.
    bool setSizeFrom(QStringView width, QStringView height);

    void setHeight(qreal height);

    void setBackgroundColor(QColor backgroundColor);
    QColor backgroundColor(void) const;

    // The paper: Xournal++'s style and settings, drawn over the background colour.
    void setBackground(const PageBackground &background);
    const PageBackground &background() const;
    // The PDF page shown under the page's elements, if any: page pageIndex of source, counted from
    // 0. A copy of the page shares the source. Setting or clearing it takes a new revision.
    void setPdf(PdfRef source, int pageIndex);
    const PdfRef &pdf() const;
    int pdfPage() const; // -1 without a PDF
    bool hasPdf() const;
    // Fills the page colour and draws the paper, the page scaled by zoom; only within region (page
    // units), or all of the page for a null region.
    void paintBackground(QPainter &painter, qreal zoom, QRectF region = QRectF()) const;

    // What changed since the page was last drawn: the renderer's to-do, not part of the page's
    // content. Cleared through a const page, so that a page a save or recovery copy shares is not
    // copied for it (no other thread reads it).
    const QRectF &dirtyRect() const;
    void clearDirtyRect() const;

    // Which state of the page this is: a number taken anew, from one counter for all pages, by every
    // change to the page's elements, size, colour or paper. A copy has its page's revision, as it
    // looks the same.
    quint64 revision() const;
    // How many elements at the end were appended since that revision of this page, if appends were
    // its only changes since; nothing if anything else changed, or if it is no revision of this
    // page's (as of a state an undo went back from). A picture drawn at it catches up with them.
    std::optional<size_t> appendedSince(quint64 revision) const;

    bool changeFont(size_t elementNum, QFont font);

    bool changePenWidth(size_t strokeNum, qreal penWidth);
    bool changeStrokeColor(size_t strokeNum, QColor color);
    bool changeStrokePattern(size_t strokeNum, QVector<qreal> pattern);

    // To read; they change only through the functions here.
    ElementList elements() const;
    // Where element i lies, as its boundingRect(): kept with the elements, so that drawing and
    // erasing need not work it out from every point each time.
    const QRectF &elementBounds(size_t i) const;

    std::vector<QPair<std::unique_ptr<Element>, size_t>> getElements(QPolygonF selectionPolygon) const;
    void removeElementAt(size_t i);
    void removeFirstElement();
    void removeLastElement();

    // Puts elements back where they were, as getElements gives them: each at the position it ends
    // up at, positions unique and last first.
    void insertElements(const std::vector<QPair<std::unique_ptr<Element>, size_t>> &elementsAndPositions);
    void insertElement(size_t position, std::unique_ptr<Element> element);

    void appendElement(std::unique_ptr<Element> element);
    void appendElements(ElementList elements);

    void prependElement(std::unique_ptr<Element> element);
    void prependElements(ElementList elements);

    /**
     * @brief paint
     * @param painter
     * @param zoom
     * @param region
     */
    virtual void paint(QPainter &painter, qreal zoom, QRectF region = QRect(0, 0, 0, 0)) const;
    // The same, stopping between elements once *stop is true (a page drawn on a worker thread that
    // is no longer wanted). stop may be null.
    void paint(QPainter &painter, qreal zoom, QRectF region, const std::atomic_bool *stop) const;

protected:
    std::vector<std::unique_ptr<Element>> m_elements;
    // After changing elements in place (as a selection turns them): their bounds again.
    void elementsChanged();

private:
    QColor m_backgroundColor;
    PageBackground m_background;
    PdfRef m_pdf;
    int m_pdfPage = -1;

    qreal m_width; // post script units
    qreal m_height; // post script units

    mutable QRectF m_dirtyRect;
    quint64 m_revision = 0;
    quint64 m_otherChange = 0; // the revision of the last change that was not an append
    std::vector<quint64> m_appends; // the revisions of the appends since, in order
    std::vector<QRectF> m_bounds; // elementBounds, one for each element

    // Element i's bounds after it changed in place; the area it covered before and covers now is dirty.
    void elementChanged(size_t i);

    // Takes a new revision, for a change that is not an append.
    void changed();
    // Takes a new revision for an element appended.
    void appended();
};
}

#endif // PAGE_H
