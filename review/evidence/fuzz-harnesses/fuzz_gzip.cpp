// gzipDecompress with a limit, readXmlCounted (the gate counting while it unpacks), and
// compress/decompress of the bytes themselves, which must give them back.
#include "fuzz_common.h"

#include "core/formats/gzip.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    using namespace QInkDoc;
    const QByteArray bytes(reinterpret_cast<const char *>(data), qsizetype(size));
    constexpr qsizetype Limit = 8 << 20;
    const std::optional<QByteArray> unpacked = gzipDecompress(bytes, Limit);
    if (unpacked && unpacked->size() > Limit) {
        Fuzz::broken("gzip-limit", QStringLiteral("unpacked %1 bytes past the limit").arg(unpacked->size()));
    }
    LoadProgress progress;
    Fuzz::sayYes(progress);
    SizeLimit::Gate gate(&progress);
    (void)readXmlCounted(bytes, gate);
    if (!bytes.isEmpty()) {
        const QByteArray packed = gzipCompress(bytes);
        const std::optional<QByteArray> back = gzipDecompress(packed);
        if (!back || *back != bytes) {
            Fuzz::broken("gzip-roundtrip", QStringLiteral("compressing and unpacking changed the bytes"));
        }
    }
    return 0;
}
