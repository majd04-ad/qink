// The round trip: whatever opens must save, and what was saved must open to the same document.
// Built three times, for what is opened first (-DKIND=...):
//   KIND_QINK  a .qink container made of the fuzzed entries (wrapAsQink)
//   KIND_XOJ   a Xournal file (gzip or plain XML)
//   KIND_XOPP  a Xournal++ file (gzip or plain XML)
// A broken property is reported as a crash; QINK_FUZZ_KNOWN=kind,kind silences kinds written up.
#include "fuzz_common.h"

#include "core/formats/xopp.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

static const char *kindOf(const QString &difference)
{
    if (difference.contains(QLatin1String("element count"))) {
        return "differs-count";
    }
    if (difference.contains(QLatin1String("line pattern"))) {
        return "differs-pattern";
    }
    if (difference.contains(QLatin1String("text font"))) {
        return "differs-font";
    }
    if (difference.contains(QLatin1String("text changed"))) {
        return "differs-text";
    }
    if (difference.contains(QLatin1String("stroke points"))) {
        return "differs-points";
    }
    if (difference.contains(QLatin1String("paper"))) {
        return "differs-paper";
    }
    if (difference.contains(QLatin1String("matrix"))) {
        return "differs-matrix";
    }
    if (difference.contains(QLatin1String("stroke point ")) || difference.contains(QLatin1String("stroke pressure")) || difference.contains(QLatin1String("stroke width"))) {
        return "differs-number";
    }
    return "differs";
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    using namespace QInkDoc;
    Document first;
    LoadProgress progress;
    Fuzz::sayYes(progress);
#if defined(KIND_QINK)
    const QByteArray archive = Fuzz::wrapAsQink(data, size);
    if (archive.isEmpty() || !first.loadQInk(Fuzz::writeTemp("in.qink", archive), Fuzz::promptOnce(), &progress)) {
        return 0;
    }
#elif defined(KIND_XOJ)
    if (!first.loadXOJ(Fuzz::writeTemp("in.xoj", QByteArray(reinterpret_cast<const char *>(data), qsizetype(size))), &progress)) {
        return 0;
    }
#elif defined(KIND_XOPP)
    XoppLosses importLosses;
    if (!loadXopp(first, Fuzz::writeTemp("in.xopp", QByteArray(reinterpret_cast<const char *>(data), qsizetype(size))), importLosses, Fuzz::promptOnce(), &progress)) {
        return 0;
    }
#else
#error "define KIND_QINK, KIND_XOJ or KIND_XOPP"
#endif

    // Known already, and not to be found again on every run:
    // - a stroke whose pressures do not match its points, as .xoj import lets in (F-005);
    // - a picture with no pixels, which ADR 0031 leaves out when saving;
    // - a picture whose matrix is not finite or flattens it (F-018): no .xopp export of those.
    bool exportable = true;
    for (const Page &page : first.pages) {
        for (const auto &element : page.elements()) {
            if (const auto *stroke = dynamic_cast<const Stroke *>(element.get())) {
                if (stroke->pressures.size() != stroke->points.size()) {
                    return 0;
                }
            } else if (const auto *image = dynamic_cast<const Image *>(element.get())) {
                if (image->m_image.isNull()) {
                    return 0;
                }
                const QTransform &t = image->m_transform;
                const qreal det = t.determinant();
                const QRectF box = t.mapRect(QRectF(image->m_image.rect()));
                if (!std::isfinite(det) || std::abs(det) < 1e-9 || !std::isfinite(box.width()) || !std::isfinite(box.height())
                    || box.width() * box.height() / std::abs(det) > 16.0e6) {
                    exportable = false;
                }
            }
        }
    }

    // Save (the bytes Document::saveQInk writes).
    const std::optional<QByteArray> saved = first.qinkFileData();
    if (!saved) {
        Fuzz::broken("save-fails", QStringLiteral("a document that opened cannot be saved"));
        return 0;
    }
    Document second;
    LoadProgress progressSecond;
    Fuzz::sayYes(progressSecond);
    if (!second.loadQInk(Fuzz::writeTemp("saved.qink", *saved), Fuzz::promptOnce(), &progressSecond)) {
        Fuzz::broken("reopen-fails", QStringLiteral("a document that opened and saved cannot be opened again"));
        return 0;
    }
    if (const QString difference = Fuzz::difference(first, second); !difference.isEmpty()) {
        Fuzz::broken(kindOf(difference), QStringLiteral("saved and opened again: ") + difference);
    }
    // And again: what a saved file opens to must save to a file that opens to exactly the same.
    const std::optional<QByteArray> savedAgain = second.qinkFileData();
    Document third;
    LoadProgress progressThird;
    Fuzz::sayYes(progressThird);
    if (!savedAgain || !third.loadQInk(Fuzz::writeTemp("saved2.qink", *savedAgain), Fuzz::promptOnce(), &progressThird)) {
        Fuzz::broken("resave-fails", QStringLiteral("a saved document cannot be saved and opened a second time"));
        return 0;
    }
    if (Fuzz::exact(second) != Fuzz::exact(third)) {
        Fuzz::broken("not-stable", QStringLiteral("a saved document changes when saved again:\n%1\n---\n%2").arg(Fuzz::exact(second).left(1500), Fuzz::exact(third).left(1500)));
    }

    // Export Xournal++ and import it again: lossy by design, but it must come back, page for page.
    XoppLosses losses;
    Document toExport = first;
    const QString xopp = Fuzz::tempDir->filePath(QStringLiteral("export.xopp"));
    if (!exportable) {
        return 0;
    }
    if (saveXopp(toExport, xopp, losses)) {
        Document imported;
        XoppLosses importLosses2;
        LoadProgress progressXopp;
        Fuzz::sayYes(progressXopp);
        if (!loadXopp(imported, xopp, importLosses2, Fuzz::promptOnce(), &progressXopp)) {
            Fuzz::broken("xopp-reimport-fails", QStringLiteral("an exported .xopp cannot be imported again"));
        } else if (imported.pages.size() != first.pages.size()) {
            Fuzz::broken("xopp-pages", QStringLiteral("%1 pages exported, %2 imported").arg(first.pages.size()).arg(imported.pages.size()));
        }
        QFile::remove(xopp);
        QFile::remove(xopp + QStringLiteral(".bg.pdf"));
    } else {
        Fuzz::broken("xopp-export-fails", QStringLiteral("a document that opened cannot be exported as .xopp"));
    }
    return 0;
}
