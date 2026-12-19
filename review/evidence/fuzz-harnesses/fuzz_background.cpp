// A page's paper as a file names it: PageBackground::fromXournal(style, config). First line of the
// input: the style; the rest: the config. Its config string must come back as it was read, and
// painting it on an A4 page must end.
#include "fuzz_common.h"

#include "core/model/pagebackground.h"

#include <QImage>
#include <QPainter>

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
    return Fuzz::init();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    using namespace QInkDoc;
    const QString text = QString::fromUtf8(reinterpret_cast<const char *>(data), qsizetype(size));
    const qsizetype lineEnd = text.indexOf(u'\n');
    const QString style = lineEnd < 0 ? text : text.left(lineEnd);
    const QString config = lineEnd < 0 ? QString() : text.mid(lineEnd + 1);
    const PageBackground paper = PageBackground::fromXournal(style, config);
    const PageBackground again = PageBackground::fromXournal(paper.styleName(), paper.configString());
    if (!(again == paper)) {
        Fuzz::broken("paper-roundtrip", QStringLiteral("config \"%1\" is written as \"%2\" and read as \"%3\"").arg(config, paper.configString(), again.configString()));
    }
    for (const QColor &pageColor : {QColor(Qt::white), QColor(20, 20, 20)}) {
        (void)paper.lineColor(pageColor);
        (void)paper.marginColor(pageColor);
        QImage image(149, 211, QImage::Format_RGB32); // A4 at a quarter
        QPainter painter(&image);
        painter.scale(0.25, 0.25);
        paper.paint(painter, QSizeF(595, 842), pageColor);
    }
    return 0;
}
