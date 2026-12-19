// What Paste and Paste Page read from the system clipboard, which any program can fill:
// Clipboard::elements and Clipboard::page. Elements that paste must copy again to XML that pastes.
#include "fuzz_common.h"

#include "core/formats/clipboardformat.h"

#include <QMimeData>

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    using namespace QInkDoc;
    const QByteArray bytes(reinterpret_cast<const char *>(data), qsizetype(size));

    QMimeData elementsData;
    elementsData.setData(QString::fromLatin1(Clipboard::ElementsMime), bytes);
    if (std::optional<Selection> pasted = Clipboard::elements(elementsData)) {
        (void)pasted->boundingRect();
        (void)pasted->boxRect();
        // Paste draws the selection's buffer (Widget::pasteSelection): here only where it is small.
        if (pasted->width() * pasted->height() < 250000.0) {
            pasted->updateBuffer(1.0);
        }
        // A picture with no pixels (its data did not decode) is pasted, and left out when written
        // (ADR 0031): known, and not counted below.
        qsizetype empty = 0;
        for (const auto &element : pasted->elements()) {
            const auto *image = dynamic_cast<const Image *>(element.get());
            empty += image && image->m_image.isNull() ? 1 : 0;
        }
        if (empty == qsizetype(pasted->elements().size())) {
            return 0;
        }
        const QByteArray again = Clipboard::elementsXml(*pasted);
        if (again.isEmpty()) {
            Fuzz::broken("clipboard-copy", QStringLiteral("pasted elements cannot be copied again"));
        } else {
            const std::optional<Selection> back = Clipboard::elements(QByteArrayView(again));
            if (!back || qsizetype(back->elements().size()) != qsizetype(pasted->elements().size()) - empty) {
                Fuzz::broken("clipboard-roundtrip", QStringLiteral("%1 elements pasted, %2 after copying them again").arg(pasted->elements().size()).arg(back ? qsizetype(back->elements().size()) : -1));
            }
        }
    }

    QMimeData pageData;
    pageData.setData(QString::fromLatin1(Clipboard::PageMime), bytes);
    if (const std::optional<Page> page = Clipboard::page(pageData, Fuzz::promptOnce())) {
        Document document;
        document.pages.clear();
        document.pages.push_back(*page);
        if (document.toQInkXml().isEmpty()) {
            Fuzz::broken("clipboard-page-copy", QStringLiteral("a pasted page cannot be written"));
        }
    }
    return 0;
}
