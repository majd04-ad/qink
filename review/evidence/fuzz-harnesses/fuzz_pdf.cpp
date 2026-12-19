// A PDF as QInk opens it (Pdf::open: page count and sizes, with poppler) and draws its first and
// last pages small (Pdf::Reader::render). Crashes inside poppler show here too.
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    using namespace QInkDoc;
    const QByteArray bytes(reinterpret_cast<const char *>(data), qsizetype(size));
    LoadProgress progress;
    const Pdf::OpenedFile opened = Pdf::open(bytes, QStringLiteral("fuzz.pdf"), Fuzz::promptOnce(), &progress);
    if (!opened.source) {
        return 0;
    }
    Pdf::Reader reader(opened.source);
    const int count = int(opened.pageSizes.size());
    for (const int index : {0, count - 1}) {
        const QSizeF points = opened.pageSizes[size_t(index)];
        const qreal scale = 96.0 / std::max(points.width(), points.height());
        const QSize pixels(std::max(1, int(points.width() * scale)), std::max(1, int(points.height() * scale)));
        (void)reader.render(index, pixels);
        if (count == 1) {
            break;
        }
    }
    return 0;
}
