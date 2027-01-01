// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for recovery copies: when a window writes them, and how they are offered again.

#include "answermodals.h"
#include "app/canvas/widget.h"
#include "app/ui/autosave.h"
#include "app/ui/mainwindow.h"
#include "app/ui/recoverydialog.h"
#include "apptests.h"
#include "canvasview.h"
#include "core/editing/commands.h"
#include "core/formats/container.h"
#include "core/formats/recovery.h"
#include "core/formats/xopp.h"
#include "core/model/selection.h"
#include "core/model/text.h"
#include "filedialogs.h"
#include "savingwindow.h"
#include "testcanvas.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <memory>
#include <optional>
#include <thread>
#include <utility>

using State = Widget::State;

namespace
{

// Answers the recovery dialog when it shows, with the button named.
[[nodiscard]] std::unique_ptr<QTimer> answerRecoveryDialog(const QString &buttonName)
{
    return answerModals({clickNamed(buttonName)});
}

QString textInCopy(const QString &folder)
{
    const QStringList copies = recoveryCopies(folder);
    QInkDoc::Document copy;
    if (copies.size() != 1 || !copy.loadQInk(QDir(folder).filePath(copies.first()))) {
        return {};
    }
    for (const auto &element : copy.pages.at(0).elements()) {
        if (auto text = dynamic_cast<const QInkDoc::Text *>(element.get())) {
            return text->m_text;
        }
    }
    return {};
}

}

class TestAutosave : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void snapshotHasTheSelection();
    void snapshotSharesThePages();
    void snapshotHasTextBeingTyped();
    void snapshotOfExistingTextBeingEdited();
    void snapshotLeavesUnmodifiedDocumentUnmodified();
    void drawingWritesACopyAfterIdle();
    void noCopyForUnchangedDocument();
    void noWriteDuringAGesture();
    void ceilingWritesDuringLongWork();
    void typingIsProtected();
    void saveRemovesTheCopy();
    void undoToSavedRemovesTheCopy();
    void cancelInTheSaveQuestionKeepsEverything_data();
    void cancelInTheSaveQuestionKeepsEverything();
    void copiesAreWrittenSecondsAfterAChange();
    void windowGoneUnclosedKeepsItsWork();
    void discardKeepsTheCopyInDiscarded();
    void discardKeepsARestoredCopyNotYetReplaced();
    void aCopyOpenedFromItsFolderIsUntitled();
    void restoringOverAnotherRestoredCopyKeepsBoth();
    void newDocumentIsProtected();
    void failedWriteShowsOnce();
    void failedCopyWarningWaitsForThePen();
    void failedSaveIsKeptAgain();
    void saveAgainWhileTheFirstIsWritten();
    void restoredCopyOfUnchangedFileKeepsItsPath();
    void restoredCopyOfChangedFileHasNoPath();
    void restoredNewDocumentIsUntitled();
    void leftoverRemovedOnceRestoredCopyIsWritten();
    void openingAFileWithACopyOffersIt();
    void declinedCopyGoesToDiscarded();
    void dialogListsLeftoversNewestFirst();
    void dialogDiscardMovesToDiscarded();
    void offerRecoveryRestoresIntoTheFirstWindow();
    void typingAcrossIdleIsProtected();
    void pastedControlCharactersDoNotStopSaving_data();
    void pastedControlCharactersDoNotStopSaving();
    void pastingOnlyControlCharactersAddsNothing();
    void leftoverRestoredOnOpenIsNotOfferedAgain();
    void unreadableCopyOnOpenIsKept();
    void unreadableCopyAtStartIsTold();
    void leftoverRemovedWhenRestoredDocumentIsSavedAtOnce();
    void noWriteWhileErasing();
    void discardThenNotOpenedKeepsTheCopy();
    void closingTheOfferKeepsTheCopy();
    void mojFileIsOfferedItsCopy();
    void writerStopsWhenTheWindowCloses();
    void focusLossWritesACopy();
    void leavingInMidStrokeWritesACopy();
    void hidingWritesTheStrokeUnderWay();
    void windowDeletedInMidStroke();
    void discardOnOpeningAgainMovesTheCopy();
    void cloneWindowWritesACopy();
    void closeDoesNotWaitForACopy();
    void offerLaterKeepsLeftovers();
    void offerSkipsACopyRestoredMeanwhile();
    void offeredCopyIsClaimed();
    void offerDiscardAllMovesThem();
    void aRestoredImportHasNoFile();
    void exitDoesNotWaitForACopy();
};

void TestAutosave::initTestCase()
{
    prepareAppTests();
}

// A recovery copy is made of the document as it is being edited, with nothing ended or let go of.
void TestAutosave::snapshotHasTheSelection()
{
    Canvas canvas{QString()};
    canvas.page().appendElement(strokeAt(10, 10));
    canvas.page().appendElement(strokeAt(300, 300));
    canvas.select(QRectF(0, 0, 100, 100));
    QCOMPARE(canvas.page().elements().size(), size_t(1));
    const int steps = canvas.stack().count();

    const QInkDoc::Document snapshot = canvas.widget->snapshot();
    QCOMPARE(snapshot.pages.at(0).elements().size(), size_t(2));
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QVERIFY(canvas.widget->editor().isSelectionShown());
    QCOMPARE(canvas.page().elements().size(), size_t(1));
    QCOMPARE(canvas.stack().count(), steps);
}

// A snapshot copies no page but the one the shown selection is put back on.
void TestAutosave::snapshotSharesThePages()
{
    Canvas canvas{QString()};
    for (size_t i = 1; i < 10; ++i) {
        canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), i));
    }
    for (size_t i = 0; i < 10; ++i) {
        canvas.page(i).appendElement(strokeAt(10, 10));
        canvas.page(i).appendElement(strokeAt(300, 300));
    }
    QInkDoc::Selection selection;
    selection.setSelectionPolygon(QPolygonF(QRectF(0, 0, 100, 100)));
    selection.setPageNum(4);
    canvas.stack().push(new CreateSelectionCommand(&canvas.widget->editor(), 4, selection));
    QVERIFY(canvas.widget->editor().isSelectionShown());

    const QInkDoc::Document snapshot = canvas.widget->snapshot();
    const QInkDoc::Document &document = canvas.document();
    QCOMPARE(snapshot.pages.size(), size_t(10));
    for (size_t i = 0; i < 10; ++i) {
        QVERIFY2(snapshot.pages.shares(i, document.pages) == (i != 4), qPrintable(QStringLiteral("page %1").arg(i)));
    }
    QCOMPARE(snapshot.pages.at(4).elements().size(), size_t(2));
    QCOMPARE(document.pages.at(4).elements().size(), size_t(1));
}

void TestAutosave::snapshotHasTextBeingTyped()
{
    Canvas canvas{QString()};
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(120, 120)).toPoint());
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    QTest::keyClicks(edit, QStringLiteral("hi"));

    const QInkDoc::Document snapshot = canvas.widget->snapshot();
    QCOMPARE(snapshot.pages.at(0).elements().size(), size_t(1));
    auto text = dynamic_cast<const QInkDoc::Text *>(snapshot.pages.at(0).elements().at(0).get());
    QVERIFY(text);
    QCOMPARE(text->m_text, QStringLiteral("hi"));
    QVERIFY(edit->isVisible());
    QVERIFY(canvas.page().elements().empty());
    QCOMPARE(canvas.widget->currentState(), State::TEXTING);
}

void TestAutosave::snapshotOfExistingTextBeingEdited()
{
    Canvas canvas{QString()};
    QInkDoc::Text text;
    text.m_text = QStringLiteral("Hello");
    text.m_font.setPointSizeF(12);
    text.m_transform = QTransform::fromTranslate(100, 100);
    canvas.page().appendElement(text.clone());
    canvas.page().appendElement(strokeAt(300, 300)); // drawn after it: over it in a copy too
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    const QPointF onText = canvas.widget->pageLayout().toCanvas(canvas.page().elements().at(0)->boundingRect().center(), 0);
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, onText).toPoint());
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    QCOMPARE(canvas.page().elements().size(), size_t(1)); // off the page while it is edited

    QInkDoc::Document snapshot = canvas.widget->snapshot();
    QCOMPARE(snapshot.pages.at(0).elements().size(), size_t(2));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(snapshot.pages.at(0).elements().at(0).get())->m_text, QStringLiteral("Hello"));

    edit->setPlainText(QStringLiteral("Hello again"));
    snapshot = canvas.widget->snapshot();
    QCOMPARE(snapshot.pages.at(0).elements().size(), size_t(2));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(snapshot.pages.at(0).elements().at(0).get())->m_text, QStringLiteral("Hello again"));
}

void TestAutosave::snapshotLeavesUnmodifiedDocumentUnmodified()
{
    Canvas canvas;
    QVERIFY(!canvas.widget->editor().isModified());
    const QByteArray before = snapshot(canvas.document());
    QInkDoc::Document copy = canvas.widget->snapshot();
    QCOMPARE(snapshot(copy), before);
    QVERIFY(!canvas.widget->editor().isModified());
}

// A copy of unsaved work is kept a moment after each change.
void TestAutosave::drawingWritesACopyAfterIdle()
{
    const QString folder = emptyRecoveryFolder();
    Window w;
    w.draw(100);
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
    QTRY_VERIFY(w.window.autosave().isProtected());
    QCOMPARE(w.elementsInCopy(folder), size_t(1));
    w.draw(200);
    QTRY_COMPARE(w.elementsInCopy(folder), size_t(2));
    QCOMPARE(recoveryCopies(folder).size(), 1);
}

void TestAutosave::noCopyForUnchangedDocument()
{
    const QString folder = emptyRecoveryFolder();
    Window w;
    w.window.autosave().writeNow();
    QTest::qWait(200);
    w.window.autosave().finish();
    QVERIFY(recoveryCopies(folder).isEmpty());
}

void TestAutosave::noWriteDuringAGesture()
{
    const QString folder = emptyRecoveryFolder();
    Window w(200, 60000);
    w.draw(100);
    // Pen down again before the copy is due, and held past it.
    w.pen(QEvent::MouseButtonPress, QPointF(100, 300));
    w.pen(QEvent::MouseMove, QPointF(150, 310));
    QTest::qWait(500);
    w.window.autosave().finish();
    QVERIFY(recoveryCopies(folder).isEmpty());
    w.pen(QEvent::MouseButtonRelease, QPointF(150, 310));
    QTRY_COMPARE(w.elementsInCopy(folder), size_t(2));
}

void TestAutosave::ceilingWritesDuringLongWork()
{
    const QString folder = emptyRecoveryFolder();
    // The idle delay never comes while strokes go on: only the ceiling makes a copy.
    Window w(60000, 200);
    for (int i = 0; i < 7; ++i) {
        w.draw(50 + 40 * i);
        QTest::qWait(100);
    }
    w.window.autosave().finish();
    QVERIFY(!recoveryCopies(folder).isEmpty());
}

void TestAutosave::typingIsProtected()
{
    const QString folder = emptyRecoveryFolder();
    Window w;
    w.window.setTool(Widget::Tool::TEXT);
    QTest::mouseClick(w.widget, Qt::LeftButton, {}, onWidget(*w.widget, QPoint(120, 120)).toPoint());
    auto edit = w.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    QTest::keyClicks(edit, QStringLiteral("hi"));
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
    w.window.autosave().finish();
    QInkDoc::Document copy;
    QVERIFY(copy.loadQInk(QDir(folder).filePath(recoveryCopies(folder).first())));
    QCOMPARE(copy.pages.at(0).elements().size(), size_t(1));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(copy.pages.at(0).elements().at(0).get())->m_text, QStringLiteral("hi"));
}

void TestAutosave::saveRemovesTheCopy()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(QInkDoc::Document().saveQInk(fileName));
    Window w;
    QVERIFY(w.window.loadFile(fileName));
    w.draw(100);
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
    QVERIFY(w.window.saveFile());
    w.window.waitForSaves();
    QVERIFY(!w.widget->editor().isModified());
    QTRY_VERIFY(recoveryCopies(folder).isEmpty());
    QInkDoc::Document saved;
    QVERIFY(saved.loadQInk(fileName));
    QCOMPARE(saved.pages.at(0).elements().size(), size_t(1));
    // The next change starts a copy again, its description naming the file.
    w.draw(200);
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
    w.window.autosave().finish();
    QFile json(QDir(folder).filePath(recoveryCopies(folder).first().chopped(5) + QStringLiteral(".json")));
    QVERIFY(json.open(QIODevice::ReadOnly));
    const std::optional<QInkDoc::Recovery::Info> info = QInkDoc::Recovery::Info::fromJson(json.readAll());
    QVERIFY(info);
    QCOMPARE(QFileInfo(info->original), QFileInfo(fileName));
    QCOMPARE(info->fingerprint, QInkDoc::Recovery::fingerprint(fileName));
}

void TestAutosave::undoToSavedRemovesTheCopy()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(QInkDoc::Document().saveQInk(fileName));
    Window w;
    QVERIFY(w.window.loadFile(fileName));
    w.draw(100);
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
    w.widget->undo();
    QVERIFY(!w.widget->editor().isModified());
    QTRY_VERIFY(recoveryCopies(folder).isEmpty());
    QTest::qWait(200);
    w.window.autosave().finish();
    QVERIFY(recoveryCopies(folder).isEmpty());
}

void TestAutosave::cancelInTheSaveQuestionKeepsEverything_data()
{
    QTest::addColumn<QByteArray>("action");
    QTest::newRow("closing") << QByteArray("close");
    QTest::newRow("closing the tab") << QByteArray("closeTab");
    QTest::newRow("opening its file again") << QByteArray("openFile");
}

// Cancel in "Do you want to save your changes?" leaves the window, its document and its copy of the
// unsaved work as they are.
void TestAutosave::cancelInTheSaveQuestionKeepsEverything()
{
    QFETCH(QByteArray, action);
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    QVERIFY(QInkDoc::Document().saveQInk(fileName));
    Window w(60000, 60000);
    QVERIFY(w.window.loadFile(fileName));
    w.draw(100);
    bool asked = false;
    QList<std::function<void(QWidget *)>> answers = {[&](QWidget *modal) {
        asked = true;
        QTRY_VERIFY(w.window.autosave().isProtected());
        clickButton(QMessageBox::Cancel)(modal);
    }};
    if (action == "openFile") {
        answers.prepend(chooseFile(fileName));
    }
    const auto answering = answerModals(answers);
    QVERIFY(QMetaObject::invokeMethod(&w.window, action.constData()));
    QVERIFY(asked);
    QVERIFY(w.window.isVisible());
    QVERIFY(w.widget->editor().isModified());
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(1));
    QCOMPARE(w.elementsInCopy(folder), size_t(1));
    QVERIFY(QDir(folder + QStringLiteral("/discarded")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty());
}

// A window that goes without being closed, as when the system ends QInk, writes what is unsaved to
// its copy on the way.
void TestAutosave::windowGoneUnclosedKeepsItsWork()
{
    const QString folder = emptyRecoveryFolder();
    {
        Window w(60000, 60000);
        w.draw(100);
        w.window.autosave().finish();
        QVERIFY(recoveryCopies(folder).isEmpty());
    }
    QCOMPARE(elementsInCopy(folder), size_t(1));
}

// A window as the user has it writes a copy 3 seconds after a change, and at least every 45: the
// other tests set shorter delays, and would not see these grow.
void TestAutosave::copiesAreWrittenSecondsAfterAChange()
{
    MainWindow window;
    QCOMPARE(window.autosave().idleDelay(), 3000);
    QCOMPARE(window.autosave().ceilingDelay(), 45000);
}

void TestAutosave::discardKeepsTheCopyInDiscarded()
{
    const QString folder = emptyRecoveryFolder();
    // Long delays: the copy is brought up to date when the question takes the window's focus, and
    // answered once it is written (a copy still being written would be let go of).
    Window w(60000, 60000);
    w.draw(100);
    const auto answering = answerModals({[&w](QWidget *modal) {
        QTRY_VERIFY(w.window.autosave().isProtected());
        clickButton(QMessageBox::Discard)(modal);
    }});
    QVERIFY(w.window.close());
    QVERIFY(recoveryCopies(folder).isEmpty());
    QVERIFY(QInkDoc::Recovery::leftovers(folder).empty());
    QCOMPARE(elementsInCopy(folder + QStringLiteral("/discarded")), size_t(1));
}

// Discarded before the window wrote a copy of its own: the copy it was restored from is all there is.
void TestAutosave::discardKeepsARestoredCopyNotYetReplaced()
{
    const QString folder = emptyRecoveryFolder();
    const QInkDoc::Recovery::Leftover left = leftover(folder, QStringLiteral("Lecture"), QString(), 3);
    Window w(60000, 60000);
    Blocker blocker;
    QInkDoc::Recovery::Writer &writer = w.window.autosave().writer();
    blocker.block(writer);
    QVERIFY(w.window.restore(left));
    std::atomic_int jobs = 0;
    QSemaphore discarded;
    std::thread releaser([&]() {
        discarded.tryAcquire(1, 10000);
        for (int waited = 0; writer.postedJobs() <= jobs && waited < 10000; ++waited) {
            QThread::msleep(1);
        }
        blocker.release.release();
    });
    const auto answering = answerModals({[&](QWidget *modal) {
        jobs = writer.postedJobs();
        discarded.release();
        clickButton(QMessageBox::Discard)(modal);
    }});
    const bool closed = w.window.close();
    releaser.join();
    QVERIFY(closed);
    QVERIFY(QInkDoc::Recovery::leftovers(folder).empty());
    QCOMPARE(elementsInCopy(folder + QStringLiteral("/discarded")), size_t(3));
}

// QInk empties the folder of discarded copies: a document opened there must not be saved there.
void TestAutosave::aCopyOpenedFromItsFolderIsUntitled()
{
    const QString folder = emptyRecoveryFolder();
    QInkDoc::Recovery::discardLeftover(folder, leftover(folder, QStringLiteral("Lecture"), QString(), 2));
    const QDir discarded(folder + QStringLiteral("/discarded"));
    const QString copy = discarded.filePath(discarded.entryList({QStringLiteral("*.qink")}, QDir::Files).value(0));
    const QByteArray before = bytesOf(copy);
    QVERIFY(!before.isEmpty());
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("back.qink"));

    Window w(60000, 60000);
    QVERIFY(w.window.loadFile(copy));
    QVERIFY(w.widget->editor().document().fileName().isEmpty());
    QVERIFY(w.window.isWindowModified());
    w.draw(200);
    const auto typing = answerModals({typeFileName(fileName)});
    QVERIFY(w.window.saveFile(MainWindow::SaveWait::Yes));
    QCOMPARE(elementsInFile(fileName), size_t(3));
    QCOMPARE(bytesOf(copy), before);
}

// The document discarded for the one restored is the one before, not the one coming.
void TestAutosave::restoringOverAnotherRestoredCopyKeepsBoth()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    Window w(60000, 60000);
    QVERIFY(w.window.loadFile(fileName));
    w.draw(100);
    w.window.autosave().writeNow();
    w.window.autosave().finish();
    const QInkDoc::Recovery::Leftover left = leftover(folder, QStringLiteral("kept"), fileName, 4);
    const auto answering = answerModals({chooseFile(fileName), clickButton(QMessageBox::Discard), clickButton(QMessageBox::Yes)});
    openFile(w.window);
    w.window.autosave().finish();
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(4));
    QCOMPARE(elementsInCopy(folder + QStringLiteral("/discarded")), size_t(2)); // with what was drawn
    QTRY_VERIFY(!QFile::exists(left.copyPath)); // the window's own copy has it
    QCOMPARE(elementsInCopy(folder), size_t(4));
}

void TestAutosave::newDocumentIsProtected()
{
    const QString folder = emptyRecoveryFolder();
    Window w;
    w.draw(100);
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
    w.window.autosave().finish();
    QVERIFY(recoveryCopies(folder).first().contains(QStringLiteral(" Untitled ")));
    QFile json(QDir(folder).filePath(recoveryCopies(folder).first().chopped(5) + QStringLiteral(".json")));
    QVERIFY(json.open(QIODevice::ReadOnly));
    const std::optional<QInkDoc::Recovery::Info> info = QInkDoc::Recovery::Info::fromJson(json.readAll());
    QVERIFY(info);
    QVERIFY(info->original.isEmpty());
    QVERIFY(!info->fingerprint);
}

void TestAutosave::failedWriteShowsOnce()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString folder = notAFolder(dir);
    const QString before = QInkDoc::Recovery::defaultFolder();
    QInkDoc::Recovery::setDefaultFolder(folder);
    Window w;
    QInkDoc::Recovery::setDefaultFolder(before);
    const auto *sign = w.window.findChild<QLabel *>(QStringLiteral("copyStatus"));
    QVERIFY(sign);
    QVERIFY(!sign->isVisible());
    QSignalSpy failed(&w.window.autosave(), &Autosave::failed);
    QStringList told;
    const auto answering = answerModals({[&told](QWidget *modal) {
        told << modal->objectName();
        clickButton(QMessageBox::Ok)(modal);
    }}); // a second one would fail the test
    w.draw(100);
    QTRY_COMPARE(failed.size(), 1);
    QTRY_COMPARE(told, QStringList{QStringLiteral("noRecoveryCopy")});
    QVERIFY(sign->isVisible());
    QCOMPARE(sign->text(), QStringLiteral("No recovery copy"));
    QVERIFY(!sign->toolTip().isEmpty()); // why
    QCOMPARE(sign->toolTip(), failed.first().first().toString());
    w.draw(200);
    QTRY_COMPARE(failed.size(), 2);
    QTest::qWait(50);
    QVERIFY(sign->isVisible());

    // Nothing is unsaved: nothing needs a copy.
    QVERIFY(w.window.saveAs(dir.filePath(QStringLiteral("saved.qink"))));
    w.window.waitForSaves();
    QVERIFY(!sign->isVisible());
    w.draw(300);
    QVERIFY(sign->isVisible());
    // Gone once a copy is written.
    QVERIFY(QFile::remove(folder));
    w.draw(400);
    QTRY_VERIFY(w.window.autosave().isProtected());
    QTRY_VERIFY(!sign->isVisible());
    QVERIFY(w.widget->editor().isModified());
}

// The box would take the rest of the stroke: it shows once the pen is lifted.
void TestAutosave::failedCopyWarningWaitsForThePen()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString before = QInkDoc::Recovery::defaultFolder();
    QInkDoc::Recovery::setDefaultFolder(notAFolder(dir));
    Window w(60000, 60000);
    QInkDoc::Recovery::setDefaultFolder(before);
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    w.draw(100);
    w.window.autosave().writeNow();
    QSignalSpy failed(&w.window.autosave(), &Autosave::failed);
    w.pen(QEvent::MouseButtonPress, QPointF(100, 200));
    w.pen(QEvent::MouseMove, QPointF(150, 210));
    blocker.release.release();
    QTRY_COMPARE(failed.size(), 1);
    QTest::qWait(50);
    QVERIFY(!w.window.findChild<QMessageBox *>(QStringLiteral("noRecoveryCopy")));
    w.pen(QEvent::MouseButtonRelease, QPointF(200, 220));
    QTRY_VERIFY(w.window.findChild<QMessageBox *>(QStringLiteral("noRecoveryCopy")));
    w.window.findChild<QMessageBox *>(QStringLiteral("noRecoveryCopy"))->close();
}

// A save lets go of the copy waiting, as the file will have it all. If it fails, the copy is
// written after all, without another change.
void TestAutosave::failedSaveIsKeptAgain()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    w.draw(100);
    QTRY_VERIFY(w.window.autosave().writer().waitingStamp() > 0);
    const auto answering = answerNextMessageBox(QMessageBox::Ok);
    QVERIFY(w.window.saveAs(notAFolder(dir) + QStringLiteral("/lost.qink")));
    blocker.release.release();
    w.window.waitForSaves();
    QTRY_VERIFY(w.window.autosave().isProtected());
    QVERIFY(w.widget->editor().isModified());
    QCOMPARE(elementsInCopy(folder), size_t(1));
}

// Ctrl+S, a stroke, Ctrl+S again before the first is written: the second file has it all, so
// nothing is unsaved and closing does not ask.
void TestAutosave::saveAgainWhileTheFirstIsWritten()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    Window w;
    w.draw(100);
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    QVERIFY(w.window.saveAs(fileName));
    w.draw(200);
    QVERIFY(w.window.saveFile());
    blocker.release.release();
    w.window.waitForSaves();
    QCOMPARE(elementsInFile(fileName), size_t(2));
    QVERIFY(!w.widget->editor().isModified());
    QVERIFY(!w.window.isWindowModified());
    const auto nothingAsked = answerModals({});
    QVERIFY(w.window.close());
    QVERIFY(recoveryCopies(folder).isEmpty());
}

// A copy restored over a file that is as it was keeps the file: Save writes it.
void TestAutosave::restoredCopyOfUnchangedFileKeepsItsPath()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    const std::optional<QInkDoc::Recovery::Fingerprint> before = QInkDoc::Recovery::fingerprint(fileName);
    const QInkDoc::Recovery::Leftover left = leftover(folder, QStringLiteral("kept"), fileName, 2);

    Window w;
    QVERIFY(w.window.restore(left));
    QInkDoc::Document &document = w.widget->editor().document();
    QCOMPARE(document.pages.at(0).elements().size(), size_t(2));
    QCOMPARE(QFileInfo(document.path()), QFileInfo(dir.path()));
    QCOMPARE(document.docName(), QStringLiteral("kept"));
    QVERIFY(w.widget->editor().isModified());
    QCOMPARE(QInkDoc::Recovery::fingerprint(fileName), before);
}

// Never over a file that changed since: the copy opens without one.
void TestAutosave::restoredCopyOfChangedFileHasNoPath()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    const QInkDoc::Recovery::Leftover left = leftover(folder, QStringLiteral("kept"), fileName, 2);
    QVERIFY(documentWith(3).saveQInk(fileName));

    Window w;
    QVERIFY(w.window.restore(left));
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(2));
    QVERIFY(w.widget->editor().document().docName().isEmpty());
    QVERIFY(w.widget->editor().isModified());

    // Nor when it is gone.
    const QInkDoc::Recovery::Leftover gone = leftover(folder, QStringLiteral("kept"), fileName, 1);
    QVERIFY(QFile::remove(fileName));
    Window w2;
    QVERIFY(w2.window.restore(gone));
    QVERIFY(w2.widget->editor().document().docName().isEmpty());
}

void TestAutosave::restoredNewDocumentIsUntitled()
{
    const QString folder = emptyRecoveryFolder();
    const QInkDoc::Recovery::Leftover left = leftover(folder, QString(), QString(), 2);
    Window w;
    QVERIFY(w.window.restore(left));
    QVERIFY(w.widget->editor().document().docName().isEmpty());
    QVERIFY(w.widget->editor().isModified());
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(2));
}

void TestAutosave::leftoverRemovedOnceRestoredCopyIsWritten()
{
    const QString folder = emptyRecoveryFolder();
    const QInkDoc::Recovery::Leftover left = leftover(folder, QString(), QString(), 2);
    Window w;
    QVERIFY(w.window.restore(left));
    QTRY_VERIFY(!QFile::exists(left.copyPath));
    QCOMPARE(recoveryCopies(folder).size(), 1); // the window's own
    QVERIFY(QInkDoc::Recovery::leftovers(folder).empty());
    QCOMPARE(w.elementsInCopy(folder), size_t(2));
}

void TestAutosave::openingAFileWithACopyOffersIt()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    leftover(folder, QStringLiteral("kept"), fileName, 3);

    Window w;
    const auto answering = answerNextMessageBox(QMessageBox::Yes);
    QVERIFY(w.window.loadFile(fileName));
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(3));
    QCOMPARE(w.widget->editor().document().docName(), QStringLiteral("kept"));
    QVERIFY(w.widget->editor().isModified());
}

void TestAutosave::declinedCopyGoesToDiscarded()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    leftover(folder, QStringLiteral("kept"), fileName, 3);

    Window w;
    const auto answering = answerNextMessageBox(QMessageBox::No);
    QVERIFY(w.window.loadFile(fileName));
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(1));
    QVERIFY(!w.widget->editor().isModified());
    QVERIFY(QInkDoc::Recovery::leftovers(folder).empty());
    QCOMPARE(elementsInCopy(folder + QStringLiteral("/discarded")), size_t(3));
}

void TestAutosave::dialogListsLeftoversNewestFirst()
{
    const QString folder = emptyRecoveryFolder();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    leftover(folder, QStringLiteral("older"), QStringLiteral("/somewhere/older.qink"), 1, now.addSecs(-60));
    leftover(folder, QString(), QString(), 1, now);
    RecoveryDialog dialog(folder, QInkDoc::Recovery::leftovers(folder));
    auto list = dialog.findChild<QListWidget *>();
    QVERIFY(list);
    QCOMPARE(list->count(), 2);
    QVERIFY(list->item(0)->text().contains(QStringLiteral("Untitled")));
    QVERIFY(list->item(0)->text().contains(QStringLiteral("never saved")));
    QVERIFY(list->item(1)->text().contains(QStringLiteral("older")));
    QVERIFY(list->item(1)->text().contains(QDir::toNativeSeparators(QStringLiteral("/somewhere/older.qink"))));
    QCOMPARE(list->selectedItems().size(), 2);
}

void TestAutosave::dialogDiscardMovesToDiscarded()
{
    const QString folder = emptyRecoveryFolder();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    leftover(folder, QStringLiteral("keep"), QString(), 1, now.addSecs(-60));
    leftover(folder, QStringLiteral("drop"), QString(), 2, now);
    RecoveryDialog dialog(folder, QInkDoc::Recovery::leftovers(folder));
    auto list = dialog.findChild<QListWidget *>();
    list->clearSelection();
    list->item(0)->setSelected(true);
    dialog.findChild<QPushButton *>(QStringLiteral("discardButton"))->click();
    QCOMPARE(list->count(), 1);
    QCOMPARE(elementsInCopy(folder + QStringLiteral("/discarded")), size_t(2));
    list->item(0)->setSelected(true);
    dialog.findChild<QPushButton *>(QStringLiteral("restoreButton"))->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QCOMPARE(dialog.toRestore().size(), size_t(1));
    QCOMPARE(dialog.toRestore().front().info.docName, QStringLiteral("keep"));
}

void TestAutosave::offerRecoveryRestoresIntoTheFirstWindow()
{
    const QString folder = emptyRecoveryFolder();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    leftover(folder, QStringLiteral("second"), QString(), 1, now.addSecs(-60));
    leftover(folder, QStringLiteral("first"), QString(), 2, now);
    // An old discarded copy is pruned on the way.
    QVERIFY(QDir().mkpath(folder + QStringLiteral("/discarded")));
    QFile old(folder + QStringLiteral("/discarded/old.qink"));
    QVERIFY(old.open(QIODevice::WriteOnly));
    QVERIFY(old.setFileTime(now.addDays(-8), QFileDevice::FileModificationTime));
    old.close();

    const QList<QWidget *> before = QApplication::topLevelWidgets();
    Window w;
    const auto answering = answerRecoveryDialog(QStringLiteral("restoreButton"));
    MainWindow::offerRecovery(&w.window);
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(2));
    QVERIFY(!QFile::exists(old.fileName()));
    MainWindow *other = nullptr;
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (auto window = qobject_cast<MainWindow *>(widget); window && window != &w.window && !before.contains(widget)) {
            other = window;
        }
    }
    QVERIFY(other);
    QCOMPARE(other->findChild<Widget *>()->editor().document().pages.at(0).elements().size(), size_t(1));
    delete other;
}

// Text typed into one text box over a long time is kept as it grows, not only its start.
void TestAutosave::typingAcrossIdleIsProtected()
{
    const QString folder = emptyRecoveryFolder();
    Window w;
    w.window.setTool(Widget::Tool::TEXT);
    QTest::mouseClick(w.widget, Qt::LeftButton, {}, onWidget(*w.widget, QPoint(120, 120)).toPoint());
    auto edit = w.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    QTest::keyClicks(edit, QStringLiteral("ab"));
    QTRY_VERIFY(w.window.autosave().isProtected() && !recoveryCopies(folder).isEmpty());
    QTest::qWait(150);
    QTest::keyClicks(edit, QStringLiteral("cd"));
    QTRY_COMPARE((w.window.autosave().finish(), textInCopy(folder)), QStringLiteral("abcd"));
}

void TestAutosave::pastedControlCharactersDoNotStopSaving_data()
{
    QTest::addColumn<bool>("intoTheTextBox");
    QTest::newRow("into the text box") << true;
    QTest::newRow("Paste Text") << false;
}

// A line break copied from a slide is a vertical tab, which the file cannot hold: the document is
// saved, and copied for recovery, all the same, with a line break in its place.
void TestAutosave::pastedControlCharactersDoNotStopSaving()
{
    QFETCH(bool, intoTheTextBox);
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("slides.qink"));
    Window w;
    QSignalSpy failed(&w.window.autosave(), &Autosave::failed);
    QGuiApplication::clipboard()->setText(QStringLiteral("first line\vsecond\x01 line"));
    if (intoTheTextBox) {
        w.window.setTool(Widget::Tool::TEXT);
        QTest::mouseClick(w.widget, Qt::LeftButton, {}, onWidget(*w.widget, QPoint(120, 120)).toPoint());
        auto edit = w.widget->findChild<QPlainTextEdit *>();
        QVERIFY(edit && edit->isVisible());
        edit->paste();
        QTRY_COMPARE((w.window.autosave().finish(), textInCopy(folder)), QStringLiteral("first line\nsecond line")); // still open
        w.widget->finishEditing();
    } else {
        w.widget->pasteText();
        w.widget->letGoSelection();
        QTRY_COMPARE((w.window.autosave().finish(), textInCopy(folder)), QStringLiteral("first line\nsecond line"));
    }
    QCOMPARE(failed.size(), 0);

    QVERIFY(w.window.saveAs(fileName));
    w.window.autosave().finishSaves();
    QInkDoc::Document saved;
    QVERIFY(saved.loadQInk(fileName));
    QCOMPARE(saved.pages.at(0).elements().size(), size_t(1));
    const auto *text = dynamic_cast<const QInkDoc::Text *>(saved.pages.at(0).elements().at(0).get());
    QVERIFY(text);
    QCOMPARE(text->m_text, QStringLiteral("first line\nsecond line"));
}

// Nothing is left of such a text: no empty text is added, which nobody could see or select.
void TestAutosave::pastingOnlyControlCharactersAddsNothing()
{
    Canvas canvas;
    const size_t before = canvas.page().elements().size();
    QGuiApplication::clipboard()->setText(QStringLiteral("\x01\x02"));
    canvas.widget->pasteText();
    QVERIFY(!canvas.widget->editor().isSelectionShown());
    QCOMPARE(canvas.page().elements().size(), before);
    QVERIFY(!canvas.stack().canUndo());
}

// A copy restored when its file is opened (as from the command line) is not offered again at start.
void TestAutosave::leftoverRestoredOnOpenIsNotOfferedAgain()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    leftover(folder, QStringLiteral("kept"), fileName, 3);
    Window w(60000, 60000);
    const auto answering = answerNextMessageBox(QMessageBox::Yes);
    QVERIFY(w.window.loadFile(fileName));
    bool offered = false;
    const auto answeringOffer = answerModals({[&offered](QWidget *modal) {
        offered = true;
        if (auto dialog = qobject_cast<QDialog *>(modal)) {
            dialog->reject();
        }
    }});
    const QList<QWidget *> before = QApplication::topLevelWidgets();
    MainWindow::offerRecovery(&w.window);
    QVERIFY(!offered);
    QVERIFY(otherWindows(before).isEmpty());
}

// A copy that cannot be read is said so, and kept where it was.
void TestAutosave::unreadableCopyOnOpenIsKept()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    const QInkDoc::Recovery::Leftover left = leftover(folder, QStringLiteral("kept"), fileName, 3);
    QFile copy(left.copyPath);
    QVERIFY(copy.open(QIODevice::WriteOnly));
    copy.write("damaged");
    copy.close();

    Window w(60000, 60000);
    bool told = false;
    const auto answering = answerModals({clickButton(QMessageBox::Yes), [&told](QWidget *modal) {
                                             told = true;
                                             clickButton(QMessageBox::Ok)(modal);
                                         }});
    QVERIFY(w.window.loadFile(fileName));
    QVERIFY(told);
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(1));
    QVERIFY(QFile::exists(left.copyPath));
    QCOMPARE(QInkDoc::Recovery::leftovers(folder).size(), size_t(1));
}

void TestAutosave::unreadableCopyAtStartIsTold()
{
    const QString folder = emptyRecoveryFolder();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    leftover(folder, QStringLiteral("good"), QString(), 2, now.addSecs(-60));
    const QInkDoc::Recovery::Leftover bad = leftover(folder, QStringLiteral("bad"), QString(), 1, now);
    QFile copy(bad.copyPath);
    QVERIFY(copy.open(QIODevice::WriteOnly));
    copy.write("damaged");
    copy.close();

    const QList<QWidget *> before = QApplication::topLevelWidgets();
    Window w(60000, 60000);
    bool told = false;
    const auto answering = answerModals({clickNamed(QStringLiteral("restoreButton")), [&told](QWidget *modal) {
                                             told = true;
                                             clickButton(QMessageBox::Ok)(modal);
                                         }});
    MainWindow::offerRecovery(&w.window);
    QVERIFY(told);
    // The good one went into the first window, which the bad one did not take.
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(2));
    const QList<MainWindow *> others = otherWindows(before);
    QCOMPARE(others.size(), 1); // w's own window
    QVERIFY(QFile::exists(bad.copyPath));
}

// Saved before its first copy is written, a restored document leaves no leftover behind.
void TestAutosave::leftoverRemovedWhenRestoredDocumentIsSavedAtOnce()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    const QInkDoc::Recovery::Leftover left = leftover(folder, QStringLiteral("kept"), fileName, 2);
    Window w(60000, 60000);
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    QVERIFY(w.window.restore(left));
    QVERIFY(w.window.saveFile());
    blocker.release.release();
    w.window.autosave().finish();
    QTRY_VERIFY(!QFile::exists(left.copyPath));
    QVERIFY(recoveryCopies(folder).isEmpty());
}

// Erasing is a gesture like drawing: no copy is made while the eraser is down.
void TestAutosave::noWriteWhileErasing()
{
    const QString folder = emptyRecoveryFolder();
    Window w(200, 60000);
    w.draw(100);
    w.window.setTool(Widget::Tool::ERASER);
    w.pen(QEvent::MouseButtonPress, QPointF(400, 500));
    w.pen(QEvent::MouseMove, QPointF(420, 510));
    QTest::qWait(500);
    w.window.autosave().finish();
    QVERIFY(recoveryCopies(folder).isEmpty());
    w.pen(QEvent::MouseButtonRelease, QPointF(420, 510));
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
}

// Discard, then the file cannot be opened again: the document stays, and so does its copy.
void TestAutosave::discardThenNotOpenedKeepsTheCopy()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    QVERIFY(QInkDoc::Document().saveQInk(fileName));
    Window w(60000, 60000);
    QVERIFY(w.window.loadFile(fileName));
    w.draw(100);
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("this is no document");
    }
    const auto answering = answerModals({chooseFile(fileName), clickButton(QMessageBox::Discard), clickButton(QMessageBox::Ok)});
    openFile(w.window);
    QVERIFY(w.widget->editor().isModified());
    w.window.autosave().writeNow();
    QCOMPARE(w.elementsInCopy(folder), size_t(1));
    QVERIFY(QDir(folder + QStringLiteral("/discarded")).entryList(QDir::Files).isEmpty());
}

// Closing the offer, rather than answering it, keeps the copy for later.
void TestAutosave::closingTheOfferKeepsTheCopy()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    const QInkDoc::Recovery::Leftover left = leftover(folder, QStringLiteral("kept"), fileName, 3);
    Window w(60000, 60000);
    const auto answering = answerModals({[](QWidget *modal) {
        QTest::keyClick(modal, Qt::Key_Escape);
    }});
    QVERIFY(w.window.loadFile(fileName));
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(1));
    QVERIFY(QFile::exists(left.copyPath));
    QCOMPARE(QInkDoc::Recovery::leftovers(folder).size(), size_t(1));
}

// An imported document has no file of its own, nor has the copy of it a crash left: Save asks for a
// name, and never writes the .qink file named as the one imported.
void TestAutosave::aRestoredImportHasNoFile()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString xopp = dir.filePath(QStringLiteral("maths.xopp"));
    QInkDoc::Document exported = documentWith(2);
    QInkDoc::XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(exported, xopp, losses));
    const QInkDoc::Recovery::Leftover left = leftover(folder, QString(), xopp, 3);
    Window w;
    QVERIFY(w.window.restore(left));
    QVERIFY(w.widget->editor().document().fileName().isEmpty());
    const auto cancelling = answerModals({[](QWidget *modal) {
        QVERIFY(qobject_cast<QFileDialog *>(modal));
        static_cast<QDialog *>(static_cast<QFileDialog *>(modal))->reject();
    }});
    QVERIFY(!w.window.saveFile());
}

// A copy names the file that was opened, so that opening it again finds the copy.
void TestAutosave::mojFileIsOfferedItsCopy()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("old.moj"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    {
        Window w;
        QVERIFY(w.window.loadFile(fileName));
        w.draw(300);
        QTRY_COMPARE(recoveryCopies(folder).size(), 1);
        w.window.autosave().finish();
    }
    const std::optional<QInkDoc::Recovery::Leftover> found = QInkDoc::Recovery::leftoverFor(folder, fileName);
    QVERIFY(found);
    QCOMPARE(QFileInfo(found->info.original), QFileInfo(fileName));
}

void TestAutosave::writerStopsWhenTheWindowCloses()
{
    emptyRecoveryFolder();
    Window w;
    QVERIFY(w.window.autosave().isRunning());
    QVERIFY(w.window.close());
    QVERIFY(!w.window.autosave().isRunning());
}

void TestAutosave::focusLossWritesACopy()
{
    const QString folder = emptyRecoveryFolder();
    Window w(60000, 60000);
    w.window.activateWindow();
    QTRY_VERIFY(w.window.isActiveWindow());
    w.draw(100);
    QWidget other;
    other.show();
    other.activateWindow();
    QTRY_VERIFY(!w.window.isActiveWindow());
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
}

void TestAutosave::leavingInMidStrokeWritesACopy()
{
    // The window is left with the mouse or pen still down, whose release may go elsewhere: what was
    // drawn before is kept at once. The stroke goes on, should more of it come.
    const QString folder = emptyRecoveryFolder();
    Window w(60000, 60000);
    w.window.activateWindow();
    QTRY_VERIFY(w.window.isActiveWindow());
    w.draw(100);
    w.pen(QEvent::MouseButtonPress, {100, 300});
    w.pen(QEvent::MouseMove, {200, 300});
    QWidget other;
    other.show();
    other.activateWindow();
    QTRY_VERIFY(!w.window.isActiveWindow());
    QCOMPARE(w.elementsInCopy(folder), size_t(1));
    QVERIFY(w.widget->gestureUnderWay());
    w.pen(QEvent::MouseButtonRelease, {200, 300});
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(2));
}

void TestAutosave::hidingWritesTheStrokeUnderWay()
{
    const QString folder = emptyRecoveryFolder();
    Window w(60000, 60000);
    w.draw(100);
    w.pen(QEvent::MouseButtonPress, {100, 300});
    w.pen(QEvent::MouseMove, {200, 300});
    w.window.hide();
    QVERIFY(!w.widget->gestureUnderWay());
    QCOMPARE(w.elementsInCopy(folder), size_t(2));
}

void TestAutosave::windowDeletedInMidStroke()
{
    // The canvas, hidden as its window goes, must not tell a window that is half gone.
    auto w = std::make_unique<Window>(60000, 60000);
    w->pen(QEvent::MouseButtonPress, {100, 300});
    w->pen(QEvent::MouseMove, {200, 300});
    QSignalSpy pushed(&w->widget->editor().undoStack(), &QUndoStack::indexChanged);
    w.reset();
    QCOMPARE(pushed.count(), 1);
}

void TestAutosave::discardOnOpeningAgainMovesTheCopy()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    QVERIFY(QInkDoc::Document().saveQInk(fileName));
    Window w(60000, 60000);
    QVERIFY(w.window.loadFile(fileName));
    w.draw(100);
    const auto answering = answerModals({chooseFile(fileName), [&w](QWidget *modal) {
                                             QTRY_VERIFY(w.window.autosave().isProtected()); // the copy is written, as in the test above
                                             clickButton(QMessageBox::Discard)(modal);
                                         }});
    openFile(w.window);
    QVERIFY(w.widget->editor().document().pages.at(0).elements().empty());
    w.window.autosave().finish();
    QVERIFY(recoveryCopies(folder).isEmpty());
    QCOMPARE(::elementsInCopy(folder + QStringLiteral("/discarded")), size_t(1));
}

void TestAutosave::cloneWindowWritesACopy()
{
    const QString folder = emptyRecoveryFolder();
    Window w(60000, 60000);
    w.draw(100);
    const QList<QWidget *> before = QApplication::topLevelWidgets();
    QVERIFY(QMetaObject::invokeMethod(&w.window, "cloneWindow"));
    const QList<MainWindow *> clones = otherWindows(before);
    QCOMPARE(clones.size(), 1);
    clones.first()->autosave().finish();
    QCOMPARE(recoveryCopies(folder).size(), 1);
    QCOMPARE(::elementsInCopy(folder), size_t(1));
    delete clones.first();
}

// Closing waits for the copy being written.
// Closing does not wait for a copy still to be written (as one of a large document takes long):
// asked to discard, the copy not yet written is let go of, and closing goes on as soon as the
// writer is free.
void TestAutosave::closeDoesNotWaitForACopy()
{
    const QString folder = emptyRecoveryFolder();
    Window w(60000, 60000);
    w.draw(100);
    Blocker blocker;
    QInkDoc::Recovery::Writer &writer = w.window.autosave().writer();
    blocker.block(writer);
    w.window.autosave().writeNow();
    std::optional<bool> heldWhenAsked;
    std::atomic_bool released = false;
    std::atomic_int jobs = 0;
    QSemaphore asked;
    std::thread releaser([&]() {
        released = !asked.tryAcquire(1, 10000); // let go of all the same if nothing is asked
        // Only once the window let go of the copy: until then the writer would still finish it.
        for (int waited = 0; !released && writer.postedJobs() <= jobs && waited < 10000; ++waited) {
            QThread::msleep(1);
        }
        blocker.release.release();
    });
    const auto answering = answerModals({[&](QWidget *modal) {
        heldWhenAsked = !released;
        jobs = writer.postedJobs();
        asked.release();
        clickButton(QMessageBox::Discard)(modal);
    }});
    QVERIFY(w.window.close());
    releaser.join();
    QCOMPARE(heldWhenAsked, std::optional<bool>(true)); // asked while the writer was still busy
    QVERIFY(QDir(folder + QStringLiteral("/discarded")).entryList({QStringLiteral("*.qink")}, QDir::Files).isEmpty());
    QVERIFY(QInkDoc::Recovery::leftovers(folder).empty());
}

void TestAutosave::offerLaterKeepsLeftovers()
{
    const QString folder = emptyRecoveryFolder();
    leftover(folder, QStringLiteral("later"), QString(), 1);
    const QList<QWidget *> before = QApplication::topLevelWidgets();
    Window w(60000, 60000);
    const auto answering = answerRecoveryDialog(QStringLiteral("laterButton"));
    MainWindow::offerRecovery(&w.window);
    QVERIFY(w.widget->editor().document().pages.at(0).elements().empty());
    QCOMPARE(QInkDoc::Recovery::leftovers(folder).size(), size_t(1));
    QCOMPARE(otherWindows(before).size(), 1);
}

// Two QInks started after a crash: what the other restored meanwhile is not called unreadable.
void TestAutosave::offerSkipsACopyRestoredMeanwhile()
{
    const QString folder = emptyRecoveryFolder();
    const QInkDoc::Recovery::Leftover left = leftover(folder, QStringLiteral("Lecture"), QString(), 1);
    const QList<QWidget *> before = QApplication::topLevelWidgets();
    Window w(60000, 60000);
    const auto answering = answerModals({[&left](QWidget *modal) {
        QInkDoc::Recovery::removeLeftover(left);
        clickNamed(QStringLiteral("restoreButton"))(modal);
    }}); // a message box would fail the test
    MainWindow::offerRecovery(&w.window);
    QVERIFY(w.widget->editor().document().pages.at(0).elements().empty());
    QCOMPARE(otherWindows(before).size(), 1);
}

// While one QInk asks about a copy or shows it, no other offers it.
void TestAutosave::offeredCopyIsClaimed()
{
    const QString folder = emptyRecoveryFolder();
    leftover(folder, QStringLiteral("Lecture"), QString(), 2);
    Window w(60000, 60000);
    Blocker blocker; // the window's own copy waits, so that it does not replace the one restored
    blocker.block(w.window.autosave().writer());
    size_t offeredMeanwhile = 99;
    const auto answering = answerModals({[&](QWidget *modal) {
        offeredMeanwhile = QInkDoc::Recovery::leftovers(folder).size();
        clickNamed(QStringLiteral("restoreButton"))(modal);
    }});
    MainWindow::offerRecovery(&w.window);
    QCOMPARE(offeredMeanwhile, size_t(0));
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(2));
    QVERIFY(QInkDoc::Recovery::leftovers(folder).empty());
    QCOMPARE(recoveryCopies(folder).size(), 1);
}

void TestAutosave::offerDiscardAllMovesThem()
{
    const QString folder = emptyRecoveryFolder();
    leftover(folder, QStringLiteral("one"), QString(), 1);
    leftover(folder, QStringLiteral("two"), QString(), 1);
    Window w(60000, 60000);
    const auto answering = answerRecoveryDialog(QStringLiteral("discardButton"));
    MainWindow::offerRecovery(&w.window);
    QVERIFY(QInkDoc::Recovery::leftovers(folder).empty());
    QCOMPARE(QDir(folder + QStringLiteral("/discarded")).entryList({QStringLiteral("*.qink")}, QDir::Files).size(), 2);
    QVERIFY(w.widget->editor().document().pages.at(0).elements().empty());
}

namespace
{

// A document that takes a while to turn into a file: many pages of many strokes.
QInkDoc::Document longDocument()
{
    QInkDoc::Document doc;
    doc.pages.clear();
    for (int p = 0; p < 400; ++p) {
        QInkDoc::Page page;
        for (int i = 0; i < 300; ++i) {
            page.appendElement(strokeAt(20 + i % 50, 20 + i));
        }
        doc.pages.push_back(std::move(page));
    }
    return doc;
}

}

// Exit asks about unsaved changes at once, even while a copy of a large document is written: the
// copy, no longer wanted once the answer is Discard, stops.
void TestAutosave::exitDoesNotWaitForACopy()
{
    const QString folder = emptyRecoveryFolder();
    Window w(60000, 60000);
    w.widget->setDocument(longDocument());
    w.draw(100);
    const size_t drawnFirst = w.widget->editor().document().pages.at(0).elements().size();
    w.window.autosave().writeNow();
    w.window.autosave().finish();
    w.draw(200);
    w.window.autosave().writeNow();
    QInkDoc::Recovery::Writer &writer = w.window.autosave().writer();
    while (writer.waitingStamp() != 0 || writer.postedJobs() != 0) {
        QThread::yieldCurrentThread(); // until the copy is being written
    }
    const auto answering = answerModals({clickButton(QMessageBox::Discard)});
    QVERIFY(w.window.close());
    // Had the question or the closing waited for the copy, it would hold the second stroke.
    QCOMPARE(::elementsInCopy(folder + QStringLiteral("/discarded")), drawnFirst);
}

QTEST_MAIN(TestAutosave)

#include "tst_autosave.moc"
