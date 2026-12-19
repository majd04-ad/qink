// F-065: the memory a document is estimated to need (ADR 0036: 7 bytes for each byte of page XML)
// is several times too low for a document of empty elements, so the question and the stop of
// SizeLimit do not come for a file that takes many times what they allow.
// Links QInkCore. Add to tests/CMakeLists.txt with:
//   qink_add_test(tst_f065_memory_estimate QInkCore)
// Run it in a build without sanitizers: they add to every allocation.
#include "core/formats/gzip.h"
#include "core/formats/loadprogress.h"
#include "core/formats/sizelimit.h"
#include "core/model/document.h"

#include <QTemporaryDir>
#include <QtTest>

#include <malloc.h>

using namespace QInkDoc;

namespace
{

// The bytes the process has allocated and not freed; -1 where the C library does not tell.
qint64 allocatedBytes()
{
#if defined(__GLIBC__) && (__GLIBC__ > 2 || __GLIBC_MINOR__ >= 33)
    const struct mallinfo2 info = mallinfo2();
    return qint64(info.uordblks) + qint64(info.hblkhd);
#else
    return -1;
#endif
}

// Qt warns about each text's missing font; a million times is too much for the test log.
QtMessageHandler defaultHandler = nullptr;
void withoutWarnings(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (type != QtWarningMsg) {
        defaultHandler(type, context, message);
    }
}

}

class TstF065 : public QObject
{
    Q_OBJECT

private slots:
    void emptyElements_data();
    void emptyElements();
};

void TstF065::emptyElements_data()
{
    QTest::addColumn<QByteArray>("unit");
    QTest::addColumn<bool>("insideAPage");
    QTest::newRow("pictures with no data: <image/>") << QByteArray("<image/>") << true;
    QTest::newRow("texts with nothing: <text/>") << QByteArray("<text/>") << true;
    QTest::newRow("pages: <page/>") << QByteArray("<page/>") << false;
    QTest::newRow("for comparison: strokes of one point")
        << QByteArray("<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"1\" pressures=\"1\">1 2</stroke>") << true;
}

void TstF065::emptyElements()
{
    QFETCH(QByteArray, unit);
    QFETCH(bool, insideAPage);
    if (allocatedBytes() < 0) {
        QSKIP("allocated memory is read with glibc's mallinfo2");
    }
    // An 8 GiB machine: asks past 1 GiB unpacked, stops past 4 GiB needed.
    SizeLimit::setMachineMemoryForTests(qint64(8) << 30);
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const QString path = folder.filePath(QStringLiteral("empty.qink"));
    qint64 xmlBytes = 0;
    qint64 fileBytes = 0;
    {
        QByteArray body;
        while (body.size() < 10'000'000) {
            body += unit;
        }
        const QByteArray xml = "<?xml version=\"1.0\"?><QInk docversion=\"7\">"
            + (insideAPage ? "<page width=\"100\" height=\"100\">" + body + "</page>" : body) + "</QInk>";
        const QByteArray packed = gzipCompress(xml);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(packed) == packed.size());
        xmlBytes = xml.size();
        fileBytes = packed.size();
    }
    int asked = 0;
    LoadProgress progress;
    progress.askToOpenLarge = [&asked](const SizeLimit::Size &) {
        ++asked;
        return true;
    };
    Document document;
    const qint64 before = allocatedBytes();
    defaultHandler = qInstallMessageHandler(withoutWarnings);
    const bool opened = document.loadQInk(path, {}, &progress);
    qInstallMessageHandler(defaultHandler);
    QVERIFY(opened);
    const qint64 taken = allocatedBytes() - before;
    SizeLimit::setMachineMemoryForTests(0);
    QVERIFY(progress.measured.has_value());
    const qint64 estimated = progress.measured->needed();
    qInfo("file %lld bytes, XML %lld bytes; estimated %lld MB, taken %lld MB: %.1f bytes for each byte of XML (the estimate: %lld); asked %d times",
          static_cast<long long>(fileBytes), static_cast<long long>(xmlBytes), static_cast<long long>(estimated / 1000000),
          static_cast<long long>(taken / 1000000), double(taken) / double(xmlBytes), static_cast<long long>(SizeLimit::XmlFactor), asked);
    // The estimate is what the question and the stop go by: the document must not take more.
    QVERIFY2(taken <= estimated, qPrintable(QStringLiteral("estimated %1 MB, taken %2 MB").arg(estimated / 1000000).arg(taken / 1000000)));
}

QTEST_MAIN(TstF065)
#include "tst_f065_memory_estimate.moc"
