// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Reading PDFs: the libraries in the build, the PDFs the tests make, and QInk's reader.

#include "pdffixtures.h"

#include <poppler-qt6.h>

#include <QTest>

class TestPdf : public QObject
{
    Q_OBJECT

private slots:
    void fixtureOpens();
};

void TestPdf::fixtureOpens()
{
    PdfFixtures::Spec spec;
    spec.size = QSizeF(200, 300);
    const QByteArray data = PdfFixtures::pages({spec});
    const std::unique_ptr<Poppler::Document> document = Poppler::Document::loadFromData(data);
    QVERIFY(document);
    QCOMPARE(document->numPages(), 1);
    const std::unique_ptr<Poppler::Page> page = document->page(0);
    QVERIFY(page);
    QCOMPARE(page->pageSizeF(), QSizeF(200, 300));
}

QTEST_MAIN(TestPdf)
#include "tst_pdf.moc"
