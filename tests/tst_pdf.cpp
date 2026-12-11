// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Reading PDFs: the libraries in the build, the PDFs the tests make, and QInk's reader.

#include "core/formats/loadprogress.h"
#include "core/formats/pdfreader.h"
#include "core/model/pdfsource.h"
#include "pdffixtures.h"

#include <poppler-qt6.h>

#include <QCryptographicHash>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <atomic>

using namespace QInkDoc;

namespace
{

PdfFixtures::Spec page(QSizeF size = QSizeF(200, 300))
{
    PdfFixtures::Spec spec;
    spec.size = size;
    return spec;
}

PdfRef source(const QByteArray &data, const QByteArray &password = {})
{
    return makePdfSource(data, QString(), password);
}

bool isRed(QRgb pixel)
{
    return qRed(pixel) > 200 && qGreen(pixel) < 60 && qBlue(pixel) < 60;
}

bool isGreen(QRgb pixel)
{
    return qGreen(pixel) > 200 && qRed(pixel) < 60 && qBlue(pixel) < 60;
}

bool isWhite(QRgb pixel)
{
    return qRed(pixel) > 240 && qGreen(pixel) > 240 && qBlue(pixel) > 240;
}

// A prompt answering with the passwords given, in turn, then cancelling; it counts its calls and
// notes whether each was a retry.
struct Answers {
    QList<QByteArray> passwords;
    QList<bool> retries;
    Pdf::PasswordPrompt prompt()
    {
        return [this](const QString &, bool retry) -> std::optional<QByteArray> {
            retries.append(retry);
            if (passwords.isEmpty()) {
                return std::nullopt;
            }
            return passwords.takeFirst();
        };
    }
};

}

class TestPdf : public QObject
{
    Q_OBJECT

private slots:
    void fixtureOpens();
    void pdfOpenReportsProgressAndStops();
    void inspectReadsSizes();
    void rotatedPageIsShownUpright();
    void cropBoxDecidesTheSize();
    void renderDrawsThePage();
    void annotationsAreShown();
    void lockedNeedsPassword();
    void wrongPasswordFails();
    void rightPasswordOpens();
    void openAsksAgainAfterAWrongPassword();
    void openCancelledGivesNothing();
    void openFileKeepsItsName();
    void damagedIsRefused();
    void entryNameIsTheHash();
    void readingDoesNotCopyThePdf();
    void accentedPasswordOfAnOlderPdf();
    void renderStopsWhenAborted();
};

// Reading a PDF's page sizes reports how far it has come, page by page, and stops when asked.
void TestPdf::pdfOpenReportsProgressAndStops()
{
    const QByteArray data = PdfFixtures::pages(std::vector<PdfFixtures::Spec>(200));
    QInkDoc::LoadProgress progress;
    QList<int> percents;
    progress.onPercent = [&percents](int percent) {
        percents.append(percent);
    };
    const Pdf::OpenedFile opened = Pdf::open(data, QStringLiteral("many.pdf"), {}, &progress);
    QVERIFY(opened.source);
    QVERIFY2(percents.size() >= 10, qPrintable(QString::number(percents.size())));
    for (qsizetype i = 1; i < percents.size(); ++i) {
        QVERIFY(percents.at(i) > percents.at(i - 1));
    }
    QCOMPARE(percents.last(), 100);

    QInkDoc::LoadProgress stopping;
    stopping.onPercent = [&stopping](int percent) {
        if (percent >= 30) {
            stopping.cancel();
        }
    };
    QVERIFY(!Pdf::open(data, QStringLiteral("many.pdf"), {}, &stopping).source);
}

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

void TestPdf::inspectReadsSizes()
{
    const Pdf::Opened opened = Pdf::inspect(PdfFixtures::pages({page(QSizeF(200, 300)), page(QSizeF(400, 100))}));
    QCOMPARE(opened.status, Pdf::OpenStatus::Ok);
    QCOMPARE(opened.pageSizes, (std::vector<QSizeF>{QSizeF(200, 300), QSizeF(400, 100)}));
}

void TestPdf::rotatedPageIsShownUpright()
{
    PdfFixtures::Spec spec = page();
    spec.rotate = 90;
    spec.redSquare = QRectF(20, 200, 40, 40);
    const QByteArray data = PdfFixtures::pages({spec});
    QCOMPARE(Pdf::inspect(data).pageSizes, std::vector<QSizeF>{QSizeF(300, 200)});

    // Turned a quarter clockwise: the square, at (40, 220) from the bottom left, shows at (220, 40)
    // from the top left.
    Pdf::Reader reader(source(data));
    const QImage image = reader.render(0, QSize(300, 200));
    QCOMPARE(image.size(), QSize(300, 200));
    QVERIFY(isRed(image.pixel(220, 40)));
    QVERIFY(isWhite(image.pixel(40, 80)));
}

void TestPdf::cropBoxDecidesTheSize()
{
    PdfFixtures::Spec spec = page();
    spec.cropBox = QRectF(50, 50, 100, 100);
    spec.redSquare = QRectF(60, 60, 20, 20);
    const QByteArray data = PdfFixtures::pages({spec});
    QCOMPARE(Pdf::inspect(data).pageSizes, std::vector<QSizeF>{QSizeF(100, 100)});

    Pdf::Reader reader(source(data));
    const QImage image = reader.render(0, QSize(100, 100));
    QVERIFY(isRed(image.pixel(20, 80)));
    QVERIFY(isWhite(image.pixel(80, 20)));
}

void TestPdf::renderDrawsThePage()
{
    PdfFixtures::Spec spec = page();
    spec.redSquare = QRectF(20, 200, 40, 40); // its centre (40, 80) from the top left
    Pdf::Reader reader(source(PdfFixtures::pages({spec})));
    for (const qreal scale : {1.0, 2.5}) {
        const QSize size = (QSizeF(200, 300) * scale).toSize();
        const QImage image = reader.render(0, size);
        QCOMPARE(image.size(), size);
        QVERIFY(isRed(image.pixel((QPointF(40, 80) * scale).toPoint())));
        QVERIFY(isWhite(image.pixel((QPointF(150, 250) * scale).toPoint())));
    }
    QVERIFY(reader.render(1, QSize(200, 300)).isNull()); // no such page
}

void TestPdf::annotationsAreShown()
{
    PdfFixtures::Spec spec = page();
    spec.annotation = QRectF(100, 100, 40, 40); // its centre (120, 180) from the top left
    Pdf::Reader reader(source(PdfFixtures::pages({spec})));
    QVERIFY(isGreen(reader.render(0, QSize(200, 300)).pixel(120, 180)));
}

void TestPdf::lockedNeedsPassword()
{
    const Pdf::Opened opened = Pdf::inspect(PdfFixtures::pages({page()}, "secret"));
    QCOMPARE(opened.status, Pdf::OpenStatus::NeedsPassword);
    QVERIFY(opened.pageSizes.empty());
}

void TestPdf::wrongPasswordFails()
{
    QCOMPARE(Pdf::inspect(PdfFixtures::pages({page()}, "secret"), "wrong").status, Pdf::OpenStatus::WrongPassword);
}

void TestPdf::rightPasswordOpens()
{
    PdfFixtures::Spec spec = page();
    spec.redSquare = QRectF(20, 200, 40, 40);
    const QByteArray data = PdfFixtures::pages({spec}, "secret");
    const Pdf::Opened opened = Pdf::inspect(data, "secret");
    QCOMPARE(opened.status, Pdf::OpenStatus::Ok);
    QCOMPARE(opened.pageSizes.size(), size_t(1));
    Pdf::Reader reader(source(data, "secret"));
    QVERIFY(isRed(reader.render(0, QSize(200, 300)).pixel(40, 80)));
}

void TestPdf::openAsksAgainAfterAWrongPassword()
{
    Answers answers{{"wrong", "secret"}, {}};
    const Pdf::OpenedFile opened = Pdf::open(PdfFixtures::pages({page()}, "secret"), QStringLiteral("sheet.pdf"), answers.prompt());
    QVERIFY(opened.source);
    QCOMPARE(answers.retries, (QList<bool>{false, true}));
    QCOMPARE(opened.source->password, QByteArray("secret"));
    QCOMPARE(opened.pageSizes.size(), size_t(1));
}

void TestPdf::openCancelledGivesNothing()
{
    Answers answers;
    const Pdf::OpenedFile opened = Pdf::open(PdfFixtures::pages({page()}, "secret"), QStringLiteral("sheet.pdf"), answers.prompt());
    QVERIFY(!opened.source);
    QVERIFY(opened.cancelled);
    QCOMPARE(answers.retries.size(), 1);

    // A PDF without a password never asks.
    const Pdf::OpenedFile plain = Pdf::open(PdfFixtures::pages({page()}), QStringLiteral("plain.pdf"), answers.prompt());
    QVERIFY(plain.source);
    QCOMPARE(answers.retries.size(), 1);
}

void TestPdf::openFileKeepsItsName()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("sheet.pdf"));
    const QByteArray data = PdfFixtures::pages({page(), page()});
    QVERIFY(PdfFixtures::write(fileName, data));
    const Pdf::OpenedFile opened = Pdf::openFile(fileName, {});
    QVERIFY(opened.source);
    QCOMPARE(opened.source->data, data);
    QCOMPARE(opened.source->originalName, fileName);
    QCOMPARE(opened.pageSizes.size(), size_t(2));

    const Pdf::OpenedFile missing = Pdf::openFile(dir.filePath(QStringLiteral("missing.pdf")), {});
    QVERIFY(!missing.source);
    QVERIFY(!missing.cancelled);
}

void TestPdf::damagedIsRefused()
{
    const QByteArray data = PdfFixtures::pages({page()});
    for (const QByteArray &damaged : {QByteArray("not a PDF at all"), data.left(data.size() / 3)}) {
        QCOMPARE(Pdf::inspect(damaged).status, Pdf::OpenStatus::Damaged);
        Pdf::Reader reader(source(damaged));
        QVERIFY(reader.render(0, QSize(200, 300)).isNull());
        const Pdf::OpenedFile opened = Pdf::open(damaged, QStringLiteral("damaged.pdf"), {});
        QVERIFY(!opened.source);
        QVERIFY(!opened.cancelled);
    }
}

void TestPdf::entryNameIsTheHash()
{
    const QByteArray data = PdfFixtures::pages({page()});
    const QString expected =
        QStringLiteral("pdfs/") + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()) + QStringLiteral(".pdf");
    QCOMPARE(pdfEntryName(data), expected);
    QCOMPARE(source(data)->entryName, expected);
}

namespace
{

// The most memory the process has held, in bytes, since the last resetPeakMemory(); Linux only.
std::optional<qint64> peakMemory()
{
    QFile status(QStringLiteral("/proc/self/status"));
    if (!status.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    for (const QByteArray &line : status.readAll().split('\n')) {
        if (line.startsWith("VmHWM:")) {
            return line.mid(6).trimmed().split(' ').value(0).toLongLong() * 1024;
        }
    }
    return std::nullopt;
}

bool resetPeakMemory()
{
    QFile clear(QStringLiteral("/proc/self/clear_refs"));
    return clear.open(QIODevice::WriteOnly) && clear.write("5") == 1;
}

}

// A large PDF is read and drawn from the bytes the document holds: poppler keeps no copy of its own.
void TestPdf::readingDoesNotCopyThePdf()
{
    constexpr qint64 Size = 64 * 1024 * 1024;
    PdfFixtures::Spec spec = page();
    spec.redSquare = QRectF(20, 200, 40, 40);
    spec.padding = Size;
    const PdfRef pdf = source(PdfFixtures::pages({spec}));
    QVERIFY(pdf->data.size() > Size);
    if (!resetPeakMemory() || !peakMemory()) {
        QSKIP("The peak memory is measured on Linux only");
    }

    const qint64 before = *peakMemory();
    QCOMPARE(Pdf::inspect(pdf->data).status, Pdf::OpenStatus::Ok);
    {
        Pdf::Reader reader(pdf);
        QVERIFY(isRed(reader.render(0, QSize(200, 300)).pixel(40, 80)));
        QVERIFY(isRed(reader.render(0, QSize(100, 150)).pixel(20, 40)));
    }
    const qint64 grown = *peakMemory() - before;
    QVERIFY2(grown < Size / 4, qPrintable(QStringLiteral("peak grew by %1 MB").arg(grown / 1024 / 1024)));
}

// PDFs encrypted before PDF 2.0 take their password in Latin-1, not in the UTF-8 the prompt gives:
// "café" opens them too, at the first answer, and is kept as it worked.
void TestPdf::accentedPasswordOfAnOlderPdf()
{
    const QString password = QStringLiteral("caf\u00e9");
    const QByteArray data = PdfFixtures::pages({page()}, password.toLatin1(), PdfFixtures::Encryption::Aes128);
    QCOMPARE(Pdf::inspect(data, password.toLatin1()).status, Pdf::OpenStatus::Ok);
    Answers answers{{password.toUtf8()}, {}};
    const Pdf::OpenedFile opened = Pdf::open(data, QStringLiteral("old.pdf"), answers.prompt());
    QVERIFY(opened.source);
    QCOMPARE(answers.retries, QList<bool>{false});
    QCOMPARE(opened.source->password, password.toLatin1());
    Pdf::Reader reader(opened.source);
    QVERIFY(!reader.render(0, QSize(200, 300)).isNull());

    // AES-256 takes UTF-8, as given.
    Answers modern{{password.toUtf8()}, {}};
    const Pdf::OpenedFile current = Pdf::open(PdfFixtures::pages({page()}, password.toUtf8()), QStringLiteral("new.pdf"), modern.prompt());
    QVERIFY(current.source);
    QCOMPARE(current.source->password, password.toUtf8());
}

// Told to stop, poppler stops drawing: no picture of the page comes back.
void TestPdf::renderStopsWhenAborted()
{
    PdfFixtures::Spec spec = page();
    spec.redSquare = QRectF(20, 200, 40, 40);
    Pdf::Reader reader(source(PdfFixtures::pages({spec})));
    const std::atomic<bool> go = false;
    QVERIFY(isRed(reader.render(0, QSize(200, 300), &go).pixel(40, 80)));
    const std::atomic<bool> stop = true;
    QVERIFY(reader.render(0, QSize(200, 300), &stop).isNull());
}

QTEST_MAIN(TestPdf)
#include "tst_pdf.moc"
