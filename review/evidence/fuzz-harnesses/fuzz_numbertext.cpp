// NumberText: "the same characters as QString::number(value, 'g', precision)", in at most
// MaxLength characters. The input: one byte of precision, eight of a double (or text of a number).
#include "fuzz_common.h"

#include "core/formats/numbertext.h"

#include <cstring>

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

static void check(double value, int precision)
{
    using namespace QInkDoc;
    const QByteArray expected = QString::number(value, 'g', precision).toLatin1();
    char text[NumberText::MaxLength + 8];
    std::memset(text, '#', sizeof text);
    const char *end = NumberText::write(text, value, precision);
    if (end - text > NumberText::MaxLength) {
        Fuzz::broken("number-length", QStringLiteral("%1 characters written").arg(end - text));
    }
    if (QByteArray(text, end - text) != expected) {
        Fuzz::broken("number-text", QStringLiteral("%1 at precision %2: wrote %3, QString::number writes %4").arg(QString::number(value, 'g', 17)).arg(precision).arg(QString::fromLatin1(text, end - text), QString::fromLatin1(expected)));
    }
    if (NumberText::of(value, precision) != expected) {
        Fuzz::broken("number-of", QStringLiteral("of() differs"));
    }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 2) {
        return 0;
    }
    const int precision = 1 + data[0] % 17;
    double value = 0;
    if (size >= 9) {
        std::memcpy(&value, data + 1, 8);
    } else {
        value = QByteArray(reinterpret_cast<const char *>(data + 1), qsizetype(size - 1)).toDouble();
    }
    check(value, precision);
    check(value, 6); // strokes' points and pressures
    check(value, 10); // Xournal++ export
    return 0;
}
