// F-004: a crafted .xopp names a PDF anywhere on the disk (absolute path, or ../ out of its own
// folder). QInk reads it without a word and keeps all its bytes in the document, so they are in
// the .qink the user saves and in the .bg.pdf written beside an exported .xopp.
//
// Qt6::Test case for tests/tst_xopp.cpp (links QInkCore and qink_pdffixtures). Fails at 263abef.
#include "core/formats/container.h"
#include "core/formats/gzip.h"
#include "core/formats/xopp.h"
#include "core/model/document.h"
#include "pdffixtures.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using QInkDoc::Document;
using QInkDoc::XoppLosses;

namespace
{
bool writeBytes(const QString &name, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(name).absolutePath());
    QFile file(name);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QByteArray readBytes(const QString &name)
{
    QFile file(name);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
}

class TestF004 : public QObject
{
    Q_OBJECT
private slots:
    void pdfOutsideTheXoppsFolderIsNotTakenSilently_data();
    void pdfOutsideTheXoppsFolderIsNotTakenSilently();
};

void TestF004::pdfOutsideTheXoppsFolderIsNotTakenSilently_data()
{
    QTest::addColumn<bool>("absolute");
    QTest::newRow("absolute path") << true;
    QTest::newRow("../ out of the folder") << false;
}

void TestF004::pdfOutsideTheXoppsFolderIsNotTakenSilently()
{
    QFETCH(bool, absolute);
    // A home folder: the user's own PDF in Documents, the file they were sent in Downloads.
    QTemporaryDir home;
    const QString secret = home.filePath(QStringLiteral("Documents/payroll.pdf"));
    PdfFixtures::Spec spec;
    spec.text = QStringLiteral("TOP SECRET payroll");
    const QByteArray pdf = PdfFixtures::pages({spec});
    QVERIFY(writeBytes(secret, pdf));

    // The page shows the PDF under one fat white stroke: the user sees an empty page.
    const QByteArray named = absolute ? secret.toUtf8() : QByteArray("../Documents/payroll.pdf");
    const QByteArray xml = R"(<?xml version="1.0" standalone="no"?><xournal creator="Xournal++ 1.3.8" fileversion="4">)"
                           R"(<page width="200" height="300"><background type="pdf" domain="absolute" filename=")"
        + named
        + R"(" pageno="1"/><layer><stroke tool="pen" color="#ffffffff" width="900" capStyle="round">100 150 100.1 150.1</stroke></layer></page></xournal>)";
    const QString xopp = home.filePath(QStringLiteral("Downloads/homework.xopp"));
    QVERIFY(writeBytes(xopp, QInkDoc::gzipCompress(xml)));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, xopp, losses)); // no prompt was given: nobody could be asked
    qInfo() << "notices for the user after importing:" << losses.size();
    qInfo() << "page 1 shows a PDF:" << doc.pages[0].hasPdf();

    // The user fills in the homework, saves it and sends it back.
    const QString saved = home.filePath(QStringLiteral("Downloads/homework.qink"));
    QVERIFY(doc.saveQInk(saved));
    const auto archive = QInkDoc::Container::Reader::open(readBytes(saved));
    QVERIFY(archive);
    qInfo() << "entries of the saved .qink:" << archive->names();
    bool leaked = false;
    for (const QString &name : archive->names()) {
        leaked = leaked || (name.startsWith(QStringLiteral("pdfs/")) && archive->read(name) == pdf);
    }

    // And the same through Export > Xournal++.
    XoppLosses exportLosses;
    const QString exported = home.filePath(QStringLiteral("Downloads/homework-done.xopp"));
    QVERIFY(QInkDoc::saveXopp(doc, exported, exportLosses));
    const bool leakedBeside = readBytes(exported + QStringLiteral(".bg.pdf")) == pdf;
    qInfo() << "PDF beside the exported .xopp is Documents/payroll.pdf:" << leakedBeside;

    QVERIFY2(!leaked, "Documents/payroll.pdf is inside the saved .qink, byte for byte, and the user was told nothing");
    QVERIFY(!leakedBeside);
}

QTEST_GUILESS_MAIN(TestF004)
#include "tst_f004_xopp_reads_local_pdf.moc"
