// What a window does with a document right after opening it: lays its pages out, and draws the
// first ones as the canvas (PageRenderer::draw: paper, PDF page, elements) and the Pages tab
// (the whole page, small) do; then Copy Page's picture and the notes of Export PDF.
// The input is a .qink container made of the fuzzed entries (wrapAsQink).
// Whole-page buffers are drawn only up to 4 million pixels: the application has no such bound,
// which is a finding of its own, not this harness's to rediscover on every input.
#include "fuzz_common.h"

#include "core/formats/clipboardformat.h"
#include "core/formats/pdfexport_p.h"
#include "core/view/pagelayout.h"

#include <QImage>
#include <QMimeData>
#include <QPainter>

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

namespace
{

constexpr qint64 MostPixels = 4'000'000;

// As PageRenderer::draw (src/app/canvas/pagerenderer.cpp:628).
void draw(const QInkDoc::Page &page, qreal zoom, QRectF region)
{
    const QSize pageSize(page.pixelWidth(zoom), page.pixelHeight(zoom));
    const bool whole = region.isEmpty();
    const QSize size = whole ? pageSize : region.toAlignedRect().size();
    if (size.isEmpty() || qint64(size.width()) * size.height() > MostPixels) {
        return;
    }
    QImage image(size, page.backgroundColor().alpha() == 255 ? QImage::Format_RGB32 : QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) {
        return;
    }
    image.fill(page.backgroundColor());
    QPainter painter(&image);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QRectF pageRegion;
    if (!whole) {
        painter.translate(-region.topLeft());
        pageRegion = QRectF(region.topLeft() / zoom, region.bottomRight() / zoom);
    }
    page.paintBackground(painter, zoom, pageRegion);
    if (page.hasPdf() && whole) {
        const QImage pdf = QInkDoc::Pdf::Reader(page.pdf()).render(page.pdfPage(), pageSize);
        if (!pdf.isNull()) {
            painter.drawImage(QRectF(QPointF(0, 0), QSizeF(pageSize)), pdf);
        }
    }
    page.paint(painter, zoom, pageRegion, nullptr);
}

}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    using namespace QInkDoc;
    const QByteArray archive = Fuzz::wrapAsQink(data, size);
    Document document;
    LoadProgress progress;
    Fuzz::sayYes(progress);
    if (archive.isEmpty() || !document.loadQInk(Fuzz::writeTemp("in.qink", archive), Fuzz::promptOnce(), &progress)) {
        return 0;
    }
    // Known already (F-006, F-018, F-039), and in the way of everything else: page sizes and
    // numbers no real document has. Such documents are not drawn here.
    const auto usable = [](qreal value) {
        return std::isfinite(value) && std::abs(value) < 1.0e6;
    };
    const auto usableMatrix = [&](const QTransform &t) {
        return usable(t.m11()) && usable(t.m12()) && usable(t.m13()) && usable(t.m21()) && usable(t.m22()) && usable(t.m23()) && usable(t.m31())
            && usable(t.m32()) && usable(t.m33());
    };
    for (const Page &page : document.pages) {
        if (page.width() > 20000.0 || page.height() > 20000.0) {
            return 0;
        }
        for (const auto &element : page.elements()) {
            if (const auto *stroke = dynamic_cast<const Stroke *>(element.get())) {
                if (!usable(stroke->penWidth)) {
                    return 0;
                }
                for (const QPointF &point : stroke->points) {
                    if (!usable(point.x()) || !usable(point.y())) {
                        return 0;
                    }
                }
                for (const qreal pressure : stroke->pressures) {
                    if (!usable(pressure)) {
                        return 0;
                    }
                }
            } else if (const auto *text = dynamic_cast<const Text *>(element.get())) {
                if (!usableMatrix(text->m_transform)) {
                    return 0;
                }
            } else if (const auto *image = dynamic_cast<const Image *>(element.get())) {
                if (!usableMatrix(image->m_transform)) {
                    return 0;
                }
            }
        }
    }

    // The canvas's size and where each page lies (Widget, at 100%).
    const PageLayout layout(document, 1.0);
    (void)layout.canvasSize();
    (void)layout.pageTop(document.pages.size() - 1);
    (void)layout.pageAt(500.0);

    const size_t count = std::min<size_t>(document.pages.size(), 3);
    for (size_t i = 0; i < count; ++i) {
        const Page &page = document.pages[i];
        draw(page, 1.0, QRectF()); // the canvas at 100%
        draw(page, 2.5, QRectF(40, 40, 300, 200)); // an edit's region, zoomed in
        draw(page, 150.0 / page.width(), QRectF()); // the Pages tab
    }
    // Copy Page (Clipboard::pageData draws a picture of the page, at most 4096 pixels a side).
    const Page &front = document.pages.front();
    if (front.width() * front.height() < 1.0e6) {
        delete Clipboard::pageData(front);
    }
    // Export PDF: the notes of each page, drawn at the page's size in points.
    if (document.pages.size() <= 3) {
        (void)PdfExport::notesOf(document);
    }
    return 0;
}
