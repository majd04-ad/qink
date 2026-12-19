// A picture as QInk decodes it: Image::loadFromData (an entry of a .qink, a pasted file) and
// Image::loadDropped (a file dropped on the canvas, placed upright by its EXIF orientation), then
// what saving asks of it (fileData, entryName).
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    using namespace QInkDoc;
    const QByteArray bytes(reinterpret_cast<const char *>(data), qsizetype(size));
    Image dropped(QPointF(10, 20));
    if (dropped.loadDropped(bytes)) {
        (void)dropped.boundingRect();
        const QByteArray file = dropped.fileData();
        const QString name = dropped.entryName();
        if (file.isEmpty() || name.isEmpty()) {
            Fuzz::broken("image-file", QStringLiteral("a decoded picture has no file data or name"));
        }
        // Saved and read again it must be a picture of the same size.
        Image again(QPointF(0, 0));
        if (!again.loadFromData(file) || again.m_image.size() != dropped.m_image.size()) {
            Fuzz::broken("image-reread", QStringLiteral("a picture's saved data does not read back alike"));
        }
    }
    return 0;
}
