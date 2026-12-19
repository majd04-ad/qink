// Importing a Xournal file (Document::loadXOJ; gzip or plain XML).
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    const QString file = Fuzz::writeTemp("in.xoj", QByteArray(reinterpret_cast<const char *>(data), qsizetype(size)));
    QInkDoc::Document document;
    QInkDoc::LoadProgress progress;
    Fuzz::sayYes(progress);
    document.loadXOJ(file, &progress);
    return 0;
}
