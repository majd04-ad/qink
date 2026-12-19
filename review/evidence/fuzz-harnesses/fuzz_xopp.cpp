// Importing a Xournal++ file (QInkDoc::loadXopp; gzip or plain XML), on one thread and again in
// pieces of one page each: both must accept or refuse it alike and give the same pages and losses.
#include "fuzz_common.h"

#include "core/formats/xopp.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    using namespace QInkDoc;
    const QString file = Fuzz::writeTemp("in.xopp", QByteArray(reinterpret_cast<const char *>(data), qsizetype(size)));

    ReadThreads::setEnabled(false);
    Document one;
    XoppLosses lossesOne;
    LoadProgress progressOne;
    Fuzz::sayYes(progressOne);
    const bool readOne = loadXopp(one, file, lossesOne, Fuzz::promptOnce(), &progressOne);

    ReadThreads::setEnabled(true);
    ReadThreads::setPieceBytes(1);
    Document many;
    XoppLosses lossesMany;
    LoadProgress progressMany;
    Fuzz::sayYes(progressMany);
    const bool readMany = loadXopp(many, file, lossesMany, Fuzz::promptOnce(), &progressMany);

    if (readOne != readMany) {
        Fuzz::broken("threads-accept", QStringLiteral("one thread %1, pieces %2").arg(readOne).arg(readMany));
    }
    if (readOne && Fuzz::exact(one) != Fuzz::exact(many)) {
        Fuzz::broken("threads-differ", QStringLiteral("pages differ:\n%1\n---\n%2").arg(Fuzz::exact(one).left(2000), Fuzz::exact(many).left(2000)));
    }
    if (readOne && lossesOne != lossesMany) {
        Fuzz::broken("threads-losses", QStringLiteral("losses differ: %1 / %2").arg(lossesOne.size()).arg(lossesMany.size()));
    }
    return 0;
}
