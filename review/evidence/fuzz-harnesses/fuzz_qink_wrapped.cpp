// File > Open of a .qink container whose entries are the fuzzed bytes (see wrapAsQink): reaches
// the reading of document.xml with its pictures (images/...) and PDFs (pdfs/...) as entries.
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    const QByteArray archive = Fuzz::wrapAsQink(data, size);
    if (archive.isEmpty()) {
        return 0;
    }
    const QString file = Fuzz::writeTemp("in.qink", archive);
    // Pieces of one page each, so that the threads' sharing of pictures and PDFs is exercised.
    QInkDoc::ReadThreads::setPieceBytes(size % 2 ? 1 : 0);
    QInkDoc::Document document;
    QInkDoc::LoadProgress progress;
    Fuzz::sayYes(progress);
    document.loadQInk(file, Fuzz::promptOnce(), &progress);
    return 0;
}
