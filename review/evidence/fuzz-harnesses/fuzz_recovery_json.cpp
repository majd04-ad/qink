// A recovery copy's description (.json), read at every start: Recovery::Info::fromJson. One that
// reads must write and read back alike.
#include "fuzz_common.h"

#include "core/formats/recovery.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    using namespace QInkDoc;
    const QByteArray bytes(reinterpret_cast<const char *>(data), qsizetype(size));
    if (const std::optional<Recovery::Info> info = Recovery::Info::fromJson(bytes)) {
        const std::optional<Recovery::Info> back = Recovery::Info::fromJson(info->toJson());
        if (!back) {
            Fuzz::broken("json-reread", QStringLiteral("a description read does not read back"));
        } else if (back->docName != info->docName || back->original != info->original || back->written != info->written || back->fingerprint != info->fingerprint) {
            Fuzz::broken("json-roundtrip", QStringLiteral("a description changes when written and read"));
        }
    }
    return 0;
}
