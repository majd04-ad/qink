// File > Open of a .qink (or .moj): the bytes as a file, through Document::loadQInk, which tells
// ZIP, gzip and plain XML apart by the first bytes (Container::Reader and its limits included).
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    const QString file = Fuzz::writeTemp("in.qink", QByteArray(reinterpret_cast<const char *>(data), qsizetype(size)));
    QInkDoc::Document document;
    QInkDoc::LoadProgress progress;
    Fuzz::sayYes(progress);
    if (document.loadQInk(file, Fuzz::promptOnce(), &progress)) {
        // What every window does next with a document: its pages' bounds are there already.
        for (const QInkDoc::Page &page : document.pages) {
            (void)page.pixelWidth(1.0);
        }
    }
    return 0;
}
