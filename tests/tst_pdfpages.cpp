// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for PDF pages in a window: opening and inserting them, drawing them, their thumbnails and
// their passwords.

#include "answermodals.h"
#include "app/canvas/pagerenderer.h"
#include "app/canvas/pdfrenderqueue.h"
#include "app/canvas/widget.h"
#include "app/ui/mainwindow.h"
#include "app/ui/pagesettingsdialog.h"
#include "app/ui/passwordprompt.h"
#include "apptests.h"
#include "core/editing/commands.h"
#include "core/formats/clipboardformat.h"
#include "core/formats/recovery.h"
#include "panelwindow.h"
#include "pdffiles.h"
#include "pdffixtures.h"
#include "savingwindow.h"
#include "testcanvas.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressDialog>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <new>
#include <optional>

class TestPdfPages : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void pdfPageTooLargeIsDrawnAtItsPicturesSize();
    void restoreCancelledAtStartIsNotUnreadable();
    void restoreCancelledOnOpeningOpensNothing();
    void openPdfMakesAnUnsavedDocument();
    void openPdfAsksForThePassword();
    void cancelWhileOpeningLeavesTheWindowAsItWas();
    void passwordAskedOnMainThreadWhileOpening();
    void openDamagedPdfChangesNothing();
    void insertPdfAddsAllPagesAfterTheCurrentOne();
    void insertPdfIsOneUndo();
    void insertSecondPdfKeepsBoth();
    void pageAddedAfterAPdfPageTakesItsSize();
    void pageSettingsKeepAPdfPagesPaper();
    void pageSettingsDialogLocksAPdfPage();
    void pageSettingsForAllSkipPdfPages();
    void pdfPageShowsOnTheCanvas();
    void strokesStayOverThePdf();
    void noPdfPictureWhileThePenIsDown();
    void zoomAsksForTheNewSize();
    void hugePdfDrawsOnlyThePagesInView();
    void failedPageShowsPaperOnce();
    void pdfPageWithoutMemoryShowsPaper();
    void cacheStaysInBudget();
    void closingWhileDrawingIsSafe();
    void newDocumentDropsLateResults();
    void newDocumentLetsThePdfGo();
    void closingDoesNotWaitForTheDrawing();
    void lateOldSizeKeepsThePageSharp();
    void pdfThumbnailShowsThePdf();
    void pdfPictureKeepsTheThumbnailShown();
    void duplicatePdfPageSharesThePdf();
    void copyPastePdfPageAcrossDocuments();
    void pastedPdfPageReusesTheSameSource();
    void protectedPdfPasteAsksForThePassword();
    void clipboardNeverHoldsThePassword();
    void restoredCopyShowsItsPdf();
};

void TestPdfPages::initTestCase()
{
    prepareAppTests();
}

void TestPdfPages::pdfPageTooLargeIsDrawnAtItsPicturesSize()
{
    // Of the size of the page's picture, for which it is drawn; not of the page's at the zoom.
    if (qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) {
        QSKIP("a page of 256 MB: once is enough");
    }
    emptyRecoveryFolder();
    QTemporaryDir dir;
    PdfFixtures::Spec banner;
    banner.size = QSizeF(14400, 1200);
    const QString pdf = dir.filePath(QStringLiteral("banner.pdf"));
    QVERIFY(PdfFixtures::write(pdf, PdfFixtures::pages({banner})));
    std::mutex mutex;
    QList<QSize> sizes;
    Window w;
    w.widget->pdfQueue().setRenderFunction([&](const QInkDoc::PdfRef &, int, QSize size, const std::atomic<bool> &) {
        const std::lock_guard lock(mutex);
        sizes.append(size);
        return QImage(); // a page that cannot be drawn: its paper
    });
    QVERIFY(w.window.loadFile(pdf));
    w.widget->zoomTo(3.0);
    const QSize wanted = PageRenderer::pictureSize(w.widget->editor().document().pages.at(0), {3.0, w.widget->devicePixelRatio()});
    QTRY_VERIFY(([&] {
        const std::lock_guard lock(mutex);
        return sizes.contains(wanted);
    }()));
    const std::lock_guard lock(mutex);
    for (const QSize size : sizes) {
        QVERIFY(qint64(size.width()) * size.height() <= PageRenderer::MaxPicturePixels);
    }
}

namespace
{

QSizeF sizeOf(const QInkDoc::Page &page)
{
    return QSizeF(page.width(), page.height());
}

// A prompt that counts its calls and answers with password, or cancels when it is empty.
QInkDoc::Pdf::PasswordPrompt answering(int &asked, const QByteArray &password)
{
    return [&asked, password](const QString &, bool) -> std::optional<QByteArray> {
        ++asked;
        if (password.isEmpty()) {
            return std::nullopt;
        }
        return password;
    };
}

}

void TestPdfPages::openPdfMakesAnUnsavedDocument()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("sheet.pdf"), {QSizeF(200, 300), QSizeF(400, 100)});
    Window w;
    QVERIFY(w.window.loadFile(pdf));
    const QInkDoc::Document &doc = w.widget->editor().document();
    QCOMPARE(doc.pages.size(), size_t(2));
    QCOMPARE(sizeOf(doc.pages[0]), QSizeF(200, 300));
    QCOMPARE(sizeOf(doc.pages[1]), QSizeF(400, 100));
    QCOMPARE(doc.pages[0].pdfPage(), 0);
    QCOMPARE(doc.pages[1].pdfPage(), 1);
    QCOMPARE(doc.pages[0].pdf()->originalName, pdf);
    // A new document: Save asks where, never beside the PDF.
    QVERIFY(doc.docName().isEmpty());
    QVERIFY(doc.path().isEmpty());
    QVERIFY(doc.documentChanged());
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
}

void TestPdfPages::openPdfAsksForThePassword()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    Window w;
    int asked = 0;
    w.window.setPasswordPrompt(answering(asked, QByteArray()));
    QVERIFY(!w.window.loadFile(pdf));
    QVERIFY(w.window.wasCancelled());
    QCOMPARE(asked, 1);
    QCOMPARE(w.widget->editor().document().pages.size(), size_t(1));
    QVERIFY(!w.widget->editor().document().pages[0].hasPdf());

    w.window.setPasswordPrompt(answering(asked, "secret"));
    QVERIFY(w.window.loadFile(pdf));
    QVERIFY(!w.window.wasCancelled());
    QCOMPARE(asked, 2);
    QVERIFY(w.widget->editor().document().pages[0].hasPdf());
}

// Cancel in the progress dialog while a file opens: the window's document stays as it was, and
// nothing is said about a file that could not be opened.
void TestPdfPages::cancelWhileOpeningLeavesTheWindowAsItWas()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    Window w;
    w.draw(100);
    const QByteArray before = snapshot(w.widget->editor().document().pages.edit(0));
    bool dialogFound = false;
    w.window.setPasswordPrompt([&w, &dialogFound](const QString &, bool) -> std::optional<QByteArray> {
        if (auto *dialog = w.window.findChild<QProgressDialog *>()) {
            if (auto *cancel = dialog->findChild<QPushButton *>()) {
                dialogFound = true;
                cancel->click(); // as the user presses it
            }
        }
        return QByteArray("secret");
    });
    QVERIFY(!w.window.loadFile(pdf));
    QVERIFY(dialogFound);
    QVERIFY(w.window.wasCancelled());
    QCOMPARE(w.widget->editor().document().pages.size(), size_t(1));
    QCOMPARE(snapshot(w.widget->editor().document().pages.edit(0)), before);
}

void TestPdfPages::passwordAskedOnMainThreadWhileOpening()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    Window w;
    QThread *askedOn = nullptr;
    bool opening = false;
    w.window.setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
        askedOn = QThread::currentThread();
        opening = w.window.findChild<QProgressDialog *>() != nullptr;
        return QByteArray("secret");
    });
    QVERIFY(w.window.loadFile(pdf));
    QCOMPARE(askedOn, qApp->thread());
    QVERIFY(opening);
    QVERIFY(w.widget->editor().document().pages[0].hasPdf());
}

void TestPdfPages::openDamagedPdfChangesNothing()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = dir.filePath(QStringLiteral("damaged.pdf"));
    QVERIFY(PdfFixtures::write(pdf, QByteArray("not a PDF")));
    Window w;
    w.draw(100);
    QVERIFY(!w.window.loadFile(pdf));
    QVERIFY(!w.window.wasCancelled());
    QVERIFY(!w.window.insertPdf(pdf));
    QVERIFY(!w.window.wasCancelled());
    QCOMPARE(w.widget->editor().document().pages.size(), size_t(1));
    QCOMPARE(w.widget->editor().document().pages[0].elements().size(), size_t(1));
}

void TestPdfPages::insertPdfAddsAllPagesAfterTheCurrentOne()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("sheet.pdf"), {QSizeF(200, 300), QSizeF(300, 200)});
    Window w;
    w.widget->pageAddEnd();
    w.widget->pageAddEnd();
    w.widget->scrollDocumentToPageNum(1);
    QCOMPARE(w.widget->currentPage(), size_t(1));

    QVERIFY(w.window.insertPdf(pdf));
    const QInkDoc::Document &doc = w.widget->editor().document();
    QCOMPARE(doc.pages.size(), size_t(5));
    QVERIFY(!doc.pages[0].hasPdf());
    QVERIFY(!doc.pages[1].hasPdf());
    QCOMPARE(doc.pages[2].pdfPage(), 0);
    QCOMPARE(doc.pages[3].pdfPage(), 1);
    QCOMPARE(sizeOf(doc.pages[3]), QSizeF(300, 200));
    QVERIFY(!doc.pages[4].hasPdf());
    QCOMPARE(w.widget->currentPage(), size_t(2)); // the first page inserted
}

void TestPdfPages::insertPdfIsOneUndo()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("sheet.pdf"), {QSizeF(200, 300), QSizeF(200, 300), QSizeF(200, 300)});
    Window w;
    QVERIFY(w.window.insertPdf(pdf));
    QInkDoc::Editor &editor = w.widget->editor();
    QCOMPARE(editor.document().pages.size(), size_t(4));
    QCOMPARE(editor.undoStack().undoText(), QStringLiteral("Insert PDF"));
    editor.undoStack().undo();
    QCOMPARE(editor.document().pages.size(), size_t(1));
    QVERIFY(!editor.document().pages[0].hasPdf());
    editor.undoStack().redo();
    QCOMPARE(editor.document().pages.size(), size_t(4));
    QCOMPARE(editor.document().pages[3].pdfPage(), 2);
}

void TestPdfPages::insertSecondPdfKeepsBoth()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString a = pdfFile(dir, QStringLiteral("a.pdf"), {QSizeF(200, 300)});
    const QString b = pdfFile(dir, QStringLiteral("b.pdf"), {QSizeF(300, 300), QSizeF(100, 100)});
    Window w;
    QVERIFY(w.window.loadFile(a));
    QVERIFY(w.window.insertPdf(b));
    const QString saved = dir.filePath(QStringLiteral("both.qink"));
    w.window.saveAs(saved, MainWindow::SaveWait::Yes);

    QInkDoc::Document reloaded;
    QVERIFY(reloaded.loadQInk(saved));
    QCOMPARE(reloaded.pages.size(), size_t(3));
    QCOMPARE(reloaded.pages[0].pdf()->entryName, w.widget->editor().document().pages[0].pdf()->entryName);
    QCOMPARE(reloaded.pages[1].pdf()->entryName, w.widget->editor().document().pages[1].pdf()->entryName);
    QVERIFY(reloaded.pages[0].pdf()->entryName != reloaded.pages[1].pdf()->entryName);
    QCOMPARE(reloaded.pages[2].pdfPage(), 1);
}

void TestPdfPages::pageAddedAfterAPdfPageTakesItsSize()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(pdfFile(dir, QStringLiteral("sheet.pdf"), {QSizeF(300, 200)})));
    w.widget->pageAddAfter();
    const QInkDoc::Page &added = w.widget->editor().document().pages.at(1);
    QCOMPARE(sizeOf(added), QSizeF(300, 200));
    QVERIFY(!added.hasPdf());
    QCOMPARE(added.backgroundColor(), QColor(Qt::white));
    QCOMPARE(added.background().style, QInkDoc::PageBackground::Style::Plain);
}

void TestPdfPages::pageSettingsKeepAPdfPagesPaper()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(pdfFile(dir, QStringLiteral("sheet.pdf"), {QSizeF(300, 200)})));
    w.widget->pageAddAfter();
    QInkDoc::Editor &editor = w.widget->editor();
    QInkDoc::PageBackground graph = editor.document().pages[1].background();
    graph.style = QInkDoc::PageBackground::Style::Graph;
    // As Page Settings applied to all pages does.
    editor.undoStack().beginMacro(QStringLiteral("Page Settings"));
    for (size_t i = 0; i < 2; ++i) {
        editor.undoStack().push(new ChangePageSettingsCommand(&editor, i, QSizeF(595, 842), QColor(Qt::yellow), graph));
    }
    editor.undoStack().endMacro();
    const QInkDoc::Page &pdfPage = editor.document().pages[0];
    QCOMPARE(sizeOf(pdfPage), QSizeF(300, 200));
    QCOMPARE(pdfPage.backgroundColor(), QColor(Qt::white));
    QCOMPARE(pdfPage.background().style, QInkDoc::PageBackground::Style::Plain);
    const QInkDoc::Page &paper = editor.document().pages[1];
    QCOMPARE(sizeOf(paper), QSizeF(595, 842));
    QCOMPARE(paper.background().style, QInkDoc::PageBackground::Style::Graph);
}

void TestPdfPages::pageSettingsDialogLocksAPdfPage()
{
    PageSettingsDialog dialog(QSizeF(300, 200), Qt::white, QInkDoc::PageBackground());
    dialog.setPdfPage(true);
    for (QWidget *child : dialog.findChildren<QWidget *>()) {
        if (qobject_cast<QLineEdit *>(child) || qobject_cast<QComboBox *>(child) || qobject_cast<QDoubleSpinBox *>(child)) {
            QVERIFY2(!child->isEnabled(), qPrintable(child->objectName()));
        }
    }
    // Applied to all pages, the PDF page's own size and paper would spread to them: off too.
    QVERIFY(!dialog.findChild<QCheckBox *>()->isEnabled());
    bool told = false;
    for (QLabel *label : dialog.findChildren<QLabel *>()) {
        told = told || label->text().contains(QStringLiteral("PDF"));
    }
    QVERIFY(told);
}

void TestPdfPages::pageSettingsForAllSkipPdfPages()
{
    // A PDF page keeps its own whatever is chosen: there is nothing to undo of it.
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(pdfFile(dir, QStringLiteral("sheet.pdf"), {QSizeF(300, 200)})));
    w.widget->pageAddAfter();
    w.widget->scrollDocumentToPageNum(1);
    QInkDoc::Editor &editor = w.widget->editor();
    const int steps = editor.undoStack().count();
    const quint64 revision = editor.document().pages[0].revision();
    const auto apply = [&w](const QString &width) {
        const auto answering = answerModals({[&width](QWidget *modal) {
            if (!width.isEmpty()) {
                modal->findChild<QLineEdit *>(QStringLiteral("width"))->setText(width);
            }
            modal->findChild<QCheckBox *>(QStringLiteral("applyToAll"))->setChecked(true);
            qobject_cast<QDialog *>(modal)->accept();
        }});
        actionNamed(w.window, u"Page Settings…")->trigger();
    };
    apply(QString()); // as the page is
    QCOMPARE(editor.undoStack().count(), steps);
    apply(QStringLiteral("400"));
    QCOMPARE(editor.undoStack().count(), steps + 1);
    QCOMPARE(editor.document().pages[1].width(), 400.0);
    QCOMPARE(editor.document().pages[0].revision(), revision);
}

namespace
{

// The colour of a page's buffer at a point of the page (page units).
QRgb bufferPixel(Widget *widget, size_t pageNum, QPointF pagePos)
{
    const QPixmap &buffer = widget->pageBuffers().at(pageNum);
    if (buffer.isNull()) {
        return qRgba(0, 0, 0, 0);
    }
    const QPoint at = (pagePos * widget->zoom() * buffer.devicePixelRatio()).toPoint();
    return buffer.toImage().pixel(at);
}

bool isRedPixel(QRgb pixel)
{
    return qRed(pixel) > 200 && qGreen(pixel) < 80 && qBlue(pixel) < 80;
}

bool isWhitePixel(QRgb pixel)
{
    return qRed(pixel) > 240 && qGreen(pixel) > 240 && qBlue(pixel) > 240;
}

// Draws pages as they are, after waiting ms on the queue's thread.
PdfRenderQueue::RenderFunction slowly(int ms)
{
    return [ms](const QInkDoc::PdfRef &source, int pageIndex, QSize size, const std::atomic<bool> &abort) {
        QThread::msleep(static_cast<unsigned long>(ms));
        return QInkDoc::Pdf::Reader(source).render(pageIndex, size, &abort);
    };
}

}

void TestPdfPages::pdfPageShowsOnTheCanvas()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(redSquarePdf(dir)));
    QTRY_VERIFY(isRedPixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
    QVERIFY(isWhitePixel(bufferPixel(w.widget, 0, QPointF(150, 250))));
    QVERIFY(w.widget->pdfQueue().renderedCount() >= 1);
    QCOMPARE(w.widget->pdfQueue().renderedOnMainThread(), 0);
}

void TestPdfPages::strokesStayOverThePdf()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(redSquarePdf(dir)));
    QTRY_VERIFY(isRedPixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
    w.window.setPenColor(Qt::black);
    const QInkDoc::PageLayout layout = w.widget->pageLayout();
    w.pen(QEvent::MouseButtonPress, layout.toCanvas(QPointF(20, 80), 0));
    w.pen(QEvent::MouseMove, layout.toCanvas(QPointF(40, 80), 0));
    w.pen(QEvent::MouseMove, layout.toCanvas(QPointF(60, 80), 0));
    w.pen(QEvent::MouseButtonRelease, layout.toCanvas(QPointF(60, 80), 0));
    // Drawn again whole, as after the stroke: the stroke stays over the PDF.
    w.widget->updateAllPageBuffers(true);
    QTRY_VERIFY(!isRedPixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
    QVERIFY(isRedPixel(bufferPixel(w.widget, 0, QPointF(40, 95))));
    QCOMPARE(qGray(bufferPixel(w.widget, 0, QPointF(40, 80))) < 100, true);
}

void TestPdfPages::noPdfPictureWhileThePenIsDown()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(redSquarePdf(dir)));
    // Down before the picture comes back: it waits in its queue until the pen is up. Taken, every
    // page would be asked for again, though what comes of that waits too.
    QSignalSpy ready(&w.widget->pdfQueue(), &PdfRenderQueue::ready);
    w.pen(QEvent::MouseButtonPress, w.widget->pageLayout().toCanvas(QPointF(150, 250), 0));
    QTRY_VERIFY(w.widget->pdfQueue().renderedCount() >= 1);
    QTest::qWait(100);
    QCOMPARE(ready.count(), 0);
    QVERIFY(!isRedPixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
    w.pen(QEvent::MouseButtonRelease, w.widget->pageLayout().toCanvas(QPointF(150, 250), 0));
    QTRY_VERIFY(ready.count() >= 1);
    QTRY_VERIFY(isRedPixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
}

void TestPdfPages::zoomAsksForTheNewSize()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(redSquarePdf(dir)));
    QTRY_VERIFY(isRedPixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
    w.widget->zoomTo(2.0);
    const QInkDoc::Page &page = w.widget->editor().document().pages[0];
    const qreal dpr = w.widget->devicePixelRatio();
    const QSize sharp(page.pixelWidth(2.0, dpr), page.pixelHeight(2.0, dpr));
    QTRY_VERIFY(w.widget->pdfQueue().hasPicture(page.pdf(), 0, sharp));
    QTRY_VERIFY(isRedPixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
    // The edge of the square, sharp: a picture of the old size stretched would blur it.
    QVERIFY(isRedPixel(bufferPixel(w.widget, 0, QPointF(20.6, 80))));
    QVERIFY(isWhitePixel(bufferPixel(w.widget, 0, QPointF(19.4, 80))));
}

void TestPdfPages::hugePdfDrawsOnlyThePagesInView()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(redSquarePdf(dir, QStringLiteral("huge.pdf"), 500)));
    QCOMPARE(w.widget->editor().document().pages.size(), size_t(500));
    QTRY_VERIFY(isRedPixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
    QTRY_COMPARE(w.widget->pdfQueue().waiting(), 0);
    const int drawn = w.widget->pdfQueue().renderedCount();
    QVERIFY2(drawn <= 10, qPrintable(QString::number(drawn)));

    w.widget->scrollDocumentToPageNum(250);
    QTRY_VERIFY(isRedPixel(bufferPixel(w.widget, 250, QPointF(40, 80))));
    QTRY_COMPARE(w.widget->pdfQueue().waiting(), 0);
    QVERIFY(w.widget->pdfQueue().renderedCount() <= drawn + 10);

    // Inserted, its pages out of view get no buffer either.
    QVERIFY(w.window.insertPdf(redSquarePdf(dir, QStringLiteral("more.pdf"), 500)));
    QCOMPARE(w.widget->editor().document().pages.size(), size_t(1000));
    const auto &buffers = w.widget->pageBuffers();
    const auto drawnBuffers = std::count_if(buffers.begin(), buffers.end(), [](const QPixmap &buffer) {
        return !buffer.isNull() && buffer.width() > 0;
    });
    QVERIFY2(drawnBuffers <= 10, qPrintable(QString::number(drawnBuffers)));
}

void TestPdfPages::failedPageShowsPaperOnce()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    std::atomic<int> tried = 0;
    w.widget->pdfQueue().setRenderFunction([&tried](const QInkDoc::PdfRef &, int, QSize, const std::atomic<bool> &) {
        ++tried;
        return QImage();
    });
    QVERIFY(w.window.loadFile(redSquarePdf(dir)));
    QTRY_COMPARE(tried.load(), 1);
    for (int i = 0; i < 5; ++i) {
        w.widget->updateAllPageBuffers(true);
        QTest::qWait(20);
    }
    QCOMPARE(tried.load(), 1);
    QVERIFY(isWhitePixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
}

// Without memory for it a PDF's page shows paper, and the pages after it are drawn.
void TestPdfPages::pdfPageWithoutMemoryShowsPaper()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    std::atomic<int> tried = 0;
    w.widget->pdfQueue().setRenderFunction([&tried](const QInkDoc::PdfRef &, int, QSize size, const std::atomic<bool> &) {
        if (++tried == 1) {
            throw std::bad_alloc();
        }
        QImage image(size, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::red);
        return image;
    });
    QVERIFY(w.window.loadFile(redSquarePdf(dir)));
    QTRY_COMPARE(tried.load(), 1);
    QVERIFY(isWhitePixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
    w.widget->zoomTo(1.5); // another size: asked for anew
    QTRY_VERIFY(tried.load() > 1);
    QTRY_VERIFY(!isWhitePixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
}

void TestPdfPages::cacheStaysInBudget()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    const qint64 budget = 600 * 1024;
    w.widget->pdfQueue().setBudget(budget);
    QVERIFY(w.window.loadFile(redSquarePdf(dir)));
    const QInkDoc::Page &page = w.widget->editor().document().pages[0];
    const qreal dpr = w.widget->devicePixelRatio();
    for (const qreal zoom : {0.5, 0.75, 1.0, 1.25, 1.5}) {
        w.widget->zoomTo(zoom);
        const QSize size(page.pixelWidth(zoom, dpr), page.pixelHeight(zoom, dpr));
        QTRY_VERIFY(w.widget->pdfQueue().hasPicture(page.pdf(), 0, size));
        const qint64 shown = qint64(size.width()) * size.height() * 4;
        QVERIFY2(w.widget->pdfQueue().cachedBytes() <= std::max(budget, shown), qPrintable(QString::number(w.widget->pdfQueue().cachedBytes())));
    }
}

void TestPdfPages::closingWhileDrawingIsSafe()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = redSquarePdf(dir);
    {
        Window w;
        w.widget->pdfQueue().setRenderFunction(slowly(300));
        QVERIFY(w.window.loadFile(pdf));
        QTest::qWait(50); // drawing now
    }
    QTest::qWait(400); // its result would come now
}

void TestPdfPages::newDocumentDropsLateResults()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString red = redSquarePdf(dir);
    PdfFixtures::Spec plain;
    plain.size = QSizeF(200, 300);
    const QString white = dir.filePath(QStringLiteral("white.pdf"));
    QVERIFY(PdfFixtures::write(white, PdfFixtures::pages({plain})));
    Window w;
    w.widget->pdfQueue().setRenderFunction(slowly(200));
    QVERIFY(w.window.loadFile(red));
    QTest::qWait(30);
    QVERIFY(w.window.loadFile(white));
    QTRY_COMPARE(w.widget->pdfQueue().waiting(), 0);
    QTest::qWait(400);
    QVERIFY(isWhitePixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
    QVERIFY(w.widget->pdfQueue().hasPicture(w.widget->editor().document().pages[0].pdf(), 0, w.widget->pageBuffers().at(0).size()));
}

// Another document shown: the pictures of the PDF the last one showed, and the poppler reader that
// drew them, are let go at once, not when the budget or a new request calls for it.
void TestPdfPages::newDocumentLetsThePdfGo()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(redSquarePdf(dir)));
    QTRY_VERIFY(isRedPixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
    QVERIFY(w.widget->pdfQueue().cachedBytes() > 0);
    QTRY_COMPARE(w.widget->pdfQueue().readerCount(), 1);
    const QString plain = dir.filePath(QStringLiteral("plain.qink"));
    QVERIFY(QInkDoc::Document().saveQInk(plain));
    QVERIFY(w.window.loadFile(plain));
    QVERIFY(!w.widget->editor().document().pages[0].hasPdf());
    QCOMPARE(w.widget->pdfQueue().cachedBytes(), qint64(0));
    QTRY_COMPARE(w.widget->pdfQueue().readerCount(), 0);
}

// Zoomed twice quickly, the picture for the first zoom comes back after the one for the second: the
// page stays sharp at the second.
void TestPdfPages::lateOldSizeKeepsThePageSharp()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(redSquarePdf(dir)));
    QTRY_VERIFY(isRedPixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
    const QInkDoc::Page &page = w.widget->editor().document().pages[0];
    const qreal dpr = w.widget->devicePixelRatio();
    const QSize first(page.pixelWidth(2.0, dpr), page.pixelHeight(2.0, dpr));
    const QSize second(page.pixelWidth(3.0, dpr), page.pixelHeight(3.0, dpr));
    std::atomic<bool> firstStarted = false;
    std::atomic<bool> firstDone = false;
    w.widget->pdfQueue().setRenderFunction(
        [first, &firstStarted, &firstDone](const QInkDoc::PdfRef &source, int pageIndex, QSize size, const std::atomic<bool> &abort) {
            if (size == first) {
                firstStarted = true;
                QThread::msleep(400); // drawn slowly, so that it comes back last
            }
            QImage image = QInkDoc::Pdf::Reader(source).render(pageIndex, size, &abort);
            if (size == first) {
                firstDone = true;
            }
            return image;
        });
    w.widget->zoomTo(2.0);
    QTRY_VERIFY(firstStarted.load()); // only waiting, it would be dropped for the second
    w.widget->zoomTo(3.0);
    QTRY_VERIFY(firstDone.load());
    QTRY_COMPARE(w.widget->pdfQueue().waiting(), 0);
    QTRY_VERIFY(w.widget->pdfQueue().hasPicture(page.pdf(), 0, second));
    QTest::qWait(100);
    QVERIFY(w.widget->pdfQueue().hasPicture(page.pdf(), 0, first)); // it came, and is kept
    w.widget->updateAllPageBuffers(true); // drawn again, with both pictures there to choose from
    QCOMPARE(w.widget->pageBuffers().at(0).size(), second);
    // The edge of the square, sharp at zoom 3: the first picture stretched would blur it.
    QVERIFY(isRedPixel(bufferPixel(w.widget, 0, QPointF(20.4, 80))));
    QVERIFY(isWhitePixel(bufferPixel(w.widget, 0, QPointF(19.6, 80))));
}

// A window closed while a page takes long to draw closes at once: the drawing is stopped.
void TestPdfPages::closingDoesNotWaitForTheDrawing()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = redSquarePdf(dir);
    std::atomic<bool> drawing = false;
    std::atomic<bool> stopped = false;
    {
        Window w;
        w.widget->pdfQueue().setRenderFunction([&drawing, &stopped](const QInkDoc::PdfRef &, int, QSize, const std::atomic<bool> &abort) {
            drawing = true;
            QElapsedTimer timer; // a page that takes 10 s, unless stopped
            timer.start();
            while (!abort && timer.elapsed() < 10000) {
                QThread::msleep(5);
            }
            stopped = abort.load();
            return QImage();
        });
        QVERIFY(w.window.loadFile(pdf));
        QTRY_VERIFY(drawing.load());
    }
    QVERIFY(stopped.load());
}

void TestPdfPages::pdfThumbnailShowsThePdf()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QInkDoc::Pdf::OpenedFile opened = QInkDoc::Pdf::openFile(redSquarePdf(dir), {});
    QVERIFY(opened.source);
    PanelWindow w({842.0});
    QInkDoc::Document document;
    document.pages.edit(0).setWidth(200);
    document.pages.edit(0).setHeight(300);
    document.pages.edit(0).setPdf(opened.source, 0);
    w.canvas->setDocument(document);
    // Drawn first without the PDF, then again once its picture is drawn.
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    const auto thumbnailPixel = [&w](QPointF pagePos) {
        const QPixmap thumbnail = w.list->thumbnail(0);
        const qreal scale = thumbnail.width() / 200.0;
        return thumbnail.toImage().pixel((pagePos * scale).toPoint());
    };
    QTRY_VERIFY(isRedPixel(thumbnailPixel(QPointF(40, 80))));
    QVERIFY(isWhitePixel(thumbnailPixel(QPointF(150, 250))));
    QCOMPARE(w.list->pdfQueue().renderedOnMainThread(), 0);
}

// The PDF page's picture coming: the thumbnail shown keeps showing, strokes and all, until it is
// drawn again with the picture.
void TestPdfPages::pdfPictureKeepsTheThumbnailShown()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QInkDoc::Pdf::OpenedFile opened = QInkDoc::Pdf::openFile(redSquarePdf(dir), {});
    QVERIFY(opened.source);
    PanelWindow w({842.0});
    w.list->pdfQueue().setRenderFunction(slowly(300));
    QInkDoc::Document document;
    document.pages.edit(0).setWidth(200);
    document.pages.edit(0).setHeight(300);
    document.pages.edit(0).setPdf(opened.source, 0);
    document.pages.edit(0).appendElement(strokeAt(150, 250));
    w.canvas->setDocument(document);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0)); // without the picture: it takes 300 ms
    QCOMPARE(w.list->pdfQueue().renderedCount(), 0);
    bool shownWhenReady = false;
    bool arrived = false;
    connect(&w.list->pdfQueue(), &PdfRenderQueue::ready, w.list, [&]() {
        arrived = true;
        shownWhenReady = w.list->hasThumbnail(0);
    });
    QTRY_VERIFY(arrived);
    QVERIFY(shownWhenReady);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
}

void TestPdfPages::duplicatePdfPageSharesThePdf()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(redSquarePdf(dir)));
    w.widget->duplicatePage(0);
    const auto &pages = w.widget->editor().document().pages;
    QCOMPARE(pages.size(), size_t(2));
    QCOMPARE(pages[1].pdf().get(), pages[0].pdf().get());
    QCOMPARE(pages[1].pdfPage(), 0);
    w.widget->scrollDocumentToPageNum(1);
    QTRY_VERIFY(isRedPixel(bufferPixel(w.widget, 1, QPointF(40, 80))));
}

void TestPdfPages::copyPastePdfPageAcrossDocuments()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window a;
    QVERIFY(a.window.loadFile(redSquarePdf(dir)));
    a.widget->copyPage(0);
    Window b;
    b.widget->pastePage(1);
    const auto &pages = b.widget->editor().document().pages;
    QCOMPARE(pages.size(), size_t(2));
    QVERIFY(pages[1].hasPdf());
    QCOMPARE(pages[1].pdf()->data, a.widget->editor().document().pages[0].pdf()->data);
    QCOMPARE(QSizeF(pages[1].width(), pages[1].height()), QSizeF(200, 300));
    b.widget->scrollDocumentToPageNum(1);
    QTRY_VERIFY(isRedPixel(bufferPixel(b.widget, 1, QPointF(40, 80))));
}

void TestPdfPages::pastedPdfPageReusesTheSameSource()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(redSquarePdf(dir)));
    w.widget->copyPage(0);
    w.widget->pastePage(1);
    const auto &pages = w.widget->editor().document().pages;
    QCOMPARE(pages.size(), size_t(2));
    QCOMPARE(pages[1].pdf().get(), pages[0].pdf().get());
}

void TestPdfPages::protectedPdfPasteAsksForThePassword()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "pa55-word");
    int askedA = 0;
    Window a;
    a.window.setPasswordPrompt(answering(askedA, "pa55-word"));
    QVERIFY(a.window.loadFile(pdf));
    QCOMPARE(askedA, 1);
    a.widget->copyPage(0);
    // The same document has the PDF open: not asked again.
    a.widget->pastePage(1);
    QCOMPARE(askedA, 1);
    QCOMPARE(a.widget->editor().document().pages.size(), size_t(2));

    // Another document asks; cancelled, nothing is pasted.
    int askedB = 0;
    Window b;
    b.window.setPasswordPrompt(answering(askedB, QByteArray()));
    b.widget->pastePage(1);
    QCOMPARE(askedB, 1);
    QCOMPARE(b.widget->editor().document().pages.size(), size_t(1));
    b.window.setPasswordPrompt(answering(askedB, "pa55-word"));
    b.widget->pastePage(1);
    QCOMPARE(askedB, 2);
    QCOMPARE(b.widget->editor().document().pages.size(), size_t(2));
    QVERIFY(b.widget->editor().document().pages[1].hasPdf());
}

void TestPdfPages::clipboardNeverHoldsThePassword()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "pa55-word");
    int asked = 0;
    Window w;
    w.window.setPasswordPrompt(answering(asked, "pa55-word"));
    QVERIFY(w.window.loadFile(pdf));
    w.widget->copyPage(0);
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    // The PDF is there, for another QInk to paste...
    QVERIFY(data->data(QString::fromLatin1(QInkDoc::Clipboard::PageMime)).contains("<pdf name=\"pdfs/"));
    // ...but its password is in no format.
    for (const QString &format : data->formats()) {
        QVERIFY2(!data->data(format).contains("pa55-word"), qPrintable(format));
    }
}

// A copy of a document showing a PDF, its PDF kept beside it, restores with the PDF drawn.
void TestPdfPages::restoredCopyShowsItsPdf()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QInkDoc::Pdf::OpenedFile opened = QInkDoc::Pdf::openFile(redSquarePdf(dir), {});
    QVERIFY(opened.source);
    QInkDoc::Document document = documentWith(1);
    document.pages.edit(0).setWidth(200);
    document.pages.edit(0).setHeight(300);
    document.pages.edit(0).setPdf(opened.source, 0);
    QString path;
    {
        QInkDoc::Recovery::Copy copy(folder, QStringLiteral("red"), QDateTime::currentDateTime());
        QVERIFY(copy.write(document, {QStringLiteral("red"), QString(), std::nullopt, QDateTime::currentDateTimeUtc()}));
        path = copy.path();
    }
    QVERIFY(QDir(path.chopped(5) + QStringLiteral(".pdfs")).exists());
    const std::optional<QInkDoc::Recovery::Leftover> left = [&]() -> std::optional<QInkDoc::Recovery::Leftover> {
        for (const QInkDoc::Recovery::Leftover &found : QInkDoc::Recovery::leftovers(folder)) {
            if (found.copyPath == path) {
                return found;
            }
        }
        return std::nullopt;
    }();
    QVERIFY(left);
    Window w;
    QVERIFY(w.window.restore(*left));
    const auto &pages = w.widget->editor().document().pages;
    QVERIFY(pages[0].hasPdf());
    QCOMPARE(pages[0].elements().size(), size_t(1));
    QTRY_VERIFY(isRedPixel(bufferPixel(w.widget, 0, QPointF(40, 80))));
}

// A copy whose PDF's password is not given at start is skipped: not told as unreadable, not asked
// again in a window of its own, and kept.
void TestPdfPages::restoreCancelledAtStartIsNotUnreadable()
{
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    const QString saved = dir.filePath(QStringLiteral("locked.qink"));
    {
        Window source;
        source.window.setPasswordPrompt([](const QString &, bool) -> std::optional<QByteArray> {
            return QByteArray("secret");
        });
        QVERIFY(source.window.loadFile(pdf));
        QVERIFY(source.widget->editor().document().saveQInk(saved));
    }
    const QString folder = emptyRecoveryFolder();
    {
        QInkDoc::Document document;
        QVERIFY(document.loadQInk(saved, [](const QString &, bool) -> std::optional<QByteArray> {
            return QByteArray("secret");
        }));
        QInkDoc::Recovery::Copy copy(folder, QStringLiteral("locked"), QDateTime::currentDateTime());
        QVERIFY(copy.write(document, {QStringLiteral("locked"), QString(), QInkDoc::Recovery::fingerprint(QString()), QDateTime::currentDateTimeUtc()}));
    }
    const QList<QWidget *> before = QApplication::topLevelWidgets();
    Window w(60000, 60000);
    w.window.setPasswordPrompt([](const QString &, bool) -> std::optional<QByteArray> {
        return std::nullopt;
    });
    int more = 0;
    const auto refuse = [&more](QWidget *modal) {
        if (qobject_cast<QProgressDialog *>(modal)) {
            return; // the opening's own, not a question
        }
        ++more;
        if (auto dialog = qobject_cast<QDialog *>(modal)) {
            dialog->reject();
        }
    };
    const auto answering = answerModals({clickNamed(QStringLiteral("restoreButton")), refuse, refuse, refuse, refuse, refuse});
    MainWindow::offerRecovery(&w.window);
    QCOMPARE(more, 0);
    QCOMPARE(otherWindows(before).size(), 1); // w's own window
    QCOMPARE(QInkDoc::Recovery::leftovers(folder).size(), size_t(1));
}

// Opening a file and its unsaved changes, cancelled at the copy's password: nothing is told, the
// window stays as it was, without the older saved file either, and the copy is kept.
void TestPdfPages::restoreCancelledOnOpeningOpensNothing()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    int opened = 0;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    const QInkDoc::Pdf::OpenedFile locked = QInkDoc::Pdf::openFile(pdf, answering(opened, "secret"));
    QVERIFY(locked.source);
    {
        QInkDoc::Document document = documentWith(2);
        document.pages.edit(0).setPdf(locked.source, 0);
        QInkDoc::Recovery::Copy copy(folder, QStringLiteral("kept"), QDateTime::currentDateTime());
        QVERIFY(copy.write(document, {QStringLiteral("kept"), fileName, QInkDoc::Recovery::fingerprint(fileName), QDateTime::currentDateTimeUtc()}));
    }
    Window w(60000, 60000);
    const QByteArray before = snapshot(w.widget->editor().document());
    int asked = 0;
    w.window.setPasswordPrompt(answering(asked, QByteArray()));
    const auto answers = answerModals({clickButton(QMessageBox::Yes)}); // any other dialog fails the test
    QVERIFY(!w.window.loadFile(fileName));
    QCOMPARE(asked, 1);
    QVERIFY(w.window.wasCancelled());
    QCOMPARE(snapshot(w.widget->editor().document()), before);
    QVERIFY(QInkDoc::Recovery::leftoverFor(folder, fileName));
}

QTEST_MAIN(TestPdfPages)

#include "tst_pdfpages.moc"
