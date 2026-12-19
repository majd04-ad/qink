// The document XML alone (Document::fromQInkXml), read on one thread and again in pieces of one
// page each on the reading threads (XmlPieces, ReadThreads). ADR 0039: "What is read must not
// change": both must accept or refuse the XML alike and give the same pages.
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    using namespace QInkDoc;
    const QByteArray xml(reinterpret_cast<const char *>(data), qsizetype(size));

    ReadThreads::setEnabled(false);
    Document one;
    LoadProgress progressOne;
    Fuzz::sayYes(progressOne);
    const bool readOne = one.fromQInkXml(xml, QStringLiteral("fuzz"), {}, Fuzz::promptOnce(), {}, &progressOne);

    ReadThreads::setEnabled(true);
    ReadThreads::setPieceBytes(1);
    Document many;
    LoadProgress progressMany;
    Fuzz::sayYes(progressMany);
    const bool readMany = many.fromQInkXml(xml, QStringLiteral("fuzz"), {}, Fuzz::promptOnce(), {}, &progressMany);

    if (readOne != readMany) {
        Fuzz::broken("threads-accept", QStringLiteral("one thread %1, pieces %2").arg(readOne).arg(readMany));
    }
    if (readOne && Fuzz::exact(one) != Fuzz::exact(many)) {
        Fuzz::broken("threads-differ", QStringLiteral("pages differ:\n%1\n---\n%2").arg(Fuzz::exact(one).left(2000), Fuzz::exact(many).left(2000)));
    }
    if (readOne && one.isFromNewerVersion() != many.isFromNewerVersion()) {
        Fuzz::broken("threads-version", QStringLiteral("from a newer version: %1 / %2").arg(one.isFromNewerVersion()).arg(many.isFromNewerVersion()));
    }
    return 0;
}
