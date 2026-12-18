// F-007: importing a .xopp counts its PDF in the one size estimate (ADR 0036) only if
// pdfBackgroundSize() finds the <background type="pdf"> by searching the bytes. The XML reader
// that then places the PDF reads more spellings than the byte search: type="&#112;df", or any
// attribute holding '>' before type=. Such a file's PDF is read whole without being counted.
//
// Qt6::Test case for tests/tst_xopp.cpp (links QInkCore and qink_pdffixtures). Fails at 263abef.
#include "core/formats/gzip.h"
#include "core/formats/sizelimit.h"
#include "core/formats/xopp.h"
#include "core/model/document.h"
#include "pdffixtures.h"

#include <QFile>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QtTest>

using QInkDoc::Document;
using QInkDoc::XoppLosses;

class TestF007 : public QObject
{
    Q_OBJECT
private slots:
    void thePdfCountsHoweverItsBackgroundIsSpelled_data();
    void thePdfCountsHoweverItsBackgroundIsSpelled();
};

void TestF007::thePdfCountsHoweverItsBackgroundIsSpelled_data()
{
    QTest::addColumn<QByteArray>("background");
    QTest::newRow("as Xournal++ writes it") << QByteArray(R"(<background type="pdf" domain="absolute" filename="big.pdf" pageno="1"/>)");
    QTest::newRow("type as a character reference") << QByteArray(R"(<background type="&#112;df" domain="absolute" filename="big.pdf" pageno="1"/>)");
    QTest::newRow("'>' in an attribute before type") << QByteArray(R"(<background name="a>b" type="pdf" domain="absolute" filename="big.pdf" pageno="1"/>)");
}

void TestF007::thePdfCountsHoweverItsBackgroundIsSpelled()
{
    QFETCH(QByteArray, background);
    QTemporaryDir dir;
    // A PDF of about 200 KiB, and "1 GiB" set to 100 KiB: with nobody to ask (no LoadProgress),
    // a document past that size is not opened.
    PdfFixtures::Spec spec;
    spec.padding = 200 * 1024;
    const QByteArray pdf = PdfFixtures::pages({spec});
    QVERIFY(pdf.size() > 150 * 1024);
    QVERIFY(PdfFixtures::write(dir.filePath(QStringLiteral("big.pdf")), pdf));
    QInkDoc::SizeLimit::setAskAboveForTests(100 * 1024);
    const auto restore = qScopeGuard([] {
        QInkDoc::SizeLimit::setAskAboveForTests(0);
    });

    const QByteArray xml = R"(<?xml version="1.0" standalone="no"?><xournal creator="Xournal++ 1.3.8" fileversion="4"><page width="200" height="300">)" + background
        + "<layer/></page></xournal>";
    const QString xopp = dir.filePath(QStringLiteral("note.xopp"));
    {
        QFile file(xopp);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QInkDoc::gzipCompress(xml));
    }
    Document doc;
    XoppLosses losses;
    const bool opened = QInkDoc::loadXopp(doc, xopp, losses);
    const bool hasPdf = opened && doc.pages[0].hasPdf();
    qInfo() << "opened:" << opened << "page 1 shows the PDF:" << hasPdf << "PDF bytes in memory:" << (hasPdf ? doc.pages[0].pdf()->data.size() : 0);
    QVERIFY2(!hasPdf, "the PDF was read past the size limit: it was never counted");
}

QTEST_GUILESS_MAIN(TestF007)
#include "tst_f007_xopp_pdf_escapes_estimate.moc"
