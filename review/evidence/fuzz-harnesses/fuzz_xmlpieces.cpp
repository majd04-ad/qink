// XmlPieces::cut alone: whatever the bytes, head + pieces + tail are the input, each piece starts
// at a page tag, the pages are counted once each, and every piece but the last is as long as asked.
#include "fuzz_common.h"

#include "core/formats/xmlpieces.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    using namespace QInkDoc;
    if (size < 1) {
        return 0;
    }
    const qsizetype pieceBytes = 1 + data[0] * 4;
    const QByteArray xml(reinterpret_cast<const char *>(data + 1), qsizetype(size - 1));
    const XmlPieces::Cut cut = XmlPieces::cut(xml, "page", pieceBytes);
    if (cut.pieces.empty()) {
        return 0;
    }
    QByteArray joined = cut.head.toByteArray();
    qsizetype pages = 0;
    for (size_t i = 0; i < cut.pieces.size(); ++i) {
        const XmlPieces::Piece &piece = cut.pieces[i];
        if (!piece.bytes.startsWith("<page")) {
            Fuzz::broken("piece-start", QStringLiteral("piece %1 does not start at a page").arg(i));
        }
        if (piece.firstPage != pages || piece.pageCount < 1) {
            Fuzz::broken("piece-count", QStringLiteral("piece %1 counts its pages wrongly").arg(i));
        }
        if (i + 1 < cut.pieces.size() && piece.bytes.size() < pieceBytes) {
            Fuzz::broken("piece-size", QStringLiteral("piece %1 is smaller than asked").arg(i));
        }
        pages += piece.pageCount;
        joined += piece.bytes;
        (void)XmlPieces::document(piece, {});
    }
    joined += cut.tail;
    if (joined != xml) {
        Fuzz::broken("piece-join", QStringLiteral("head, pieces and tail are not the input"));
    }
    return 0;
}
