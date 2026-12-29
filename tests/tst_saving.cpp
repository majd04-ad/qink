// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for saving and exporting from a main window: names asked for, saves that fail or are still
// under way, and documents too large to open again.

#include "answermodals.h"
#include "app/canvas/widget.h"
#include "app/panels/pagelist.h"
#include "app/ui/autosave.h"
#include "app/ui/mainwindow.h"
#include "app/ui/passwordprompt.h"
#include "apptests.h"
#include "core/formats/container.h"
#include "core/formats/recovery.h"
#include "core/formats/sizelimit.h"
#include "core/formats/xopp.h"
#include "core/model/stroke.h"
#include "filedialogs.h"
#include "nomemory.h"
#include "pdffiles.h"
#include "pdffixtures.h"
#include "savingwindow.h"
#include "testcanvas.h"
#include "version.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace SizeLimit = QInkDoc::SizeLimit;

class TestSaving : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void cleanup();
    void saveAsNamesTheNewFile();
    void backgroundSaveMarksSavedOnceWritten();
    void changesDuringSaveStayUnsaved();
    void failedBackgroundSaveStaysUnsaved();
    void saveOfADocumentGoneTouchesNothing();
    void saveShowsSavingUntilWritten();
    void newerFileIsNotSavedOver();
    void restoredCopyOfANewerFileIsNotSavedOver();
    void fileForANewerVersionSaysSo();
    void repairedFileIsSaidAndNotSavedOver();
    void pdfOfTooLargeAPageIsRefused();
    void failedSaveWarnsAndKeepsTheOldName();
    void saveWithoutMemorySaysSo();
    void exportWithoutMemorySaysSo();
    void closeWaitsForTheSaveUnderWay();
    void saveInTheCloseQuestionWaits();
    void failedSaveThenSavedKeepsTheName();
    void failedSavesGiveBackTheFirstName();
    void failedSaveOfADocumentGoneKeepsTheNewName();
    void undoDuringSaveKeepsACopy();
    void saveWarningWaitsForThePen();
    void saveAfterStopMarksSaved();
    void savingAMojFileAsksForAQInkName();
    void saveWritesTheFileThatWasNamed_data();
    void saveWritesTheFileThatWasNamed();
    void addingTheSuffixAsksBeforeReplacing();
    void anUpperCaseSuffixIsKept();
    void saveAsksWhenTheFileChanged_data();
    void saveAsksWhenTheFileChanged();
    void saveDoesNotAskWithoutAReason();
    void theOtherWindowsSaveIsNotReplacedSilently();
    void saveOnExitShowsProgress();
    void exportPdfShowsProgressAndCancels();
    void exportWhileEditingIsRefused();
    void exportXournalppShowsProgressAndCancels();
    void exportNameOfAnOpenedPdf();
    void exportNameOfASavedDocument();
    void exportWritesTheFile();
    void failedExportIsTold();
    void xoppOnAProtectedPdfAsksThePassword();
    void openLargeAsksYesOpens();
    void openLargeNoKeepsWindow();
    void openTooLargeTellsAndKeepsWindow();
    void restoreLargeCopyAsks();
    void insertPdfAsks();
    void importXoppTooLargeTells();
    void tooLargeSaveAskedThenWritten();
    void tooLargeSaveCancelLeavesUnsaved();
    void tooLargeSaveAskedOnce();
    void tooLargeSaveDuringCloseIsAsked();
    void largeButOpenableSaveNotAsked();
    void tooLargeSaveWaitsForThePenToLift();
    void twoTooLargeSavesInFlightAskOnce();
    void cancelWinsOverASaveFinishedMeanwhile();
    void exportTooLargeAsksThenWrites();
    void exportTooLargeCancelWritesNothing();
};

void TestSaving::initTestCase()
{
    prepareAppTests();
}

void TestSaving::cleanup()
{
    SizeLimit::setMachineMemoryForTests(0);
    SizeLimit::setAskAboveForTests(0);
}

// A file opened as .moj is not overwritten, nor is a .qink file beside it: the first save asks for
// a name, proposing the document's own.
void TestSaving::savingAMojFileAsksForAQInkName()
{
    QTemporaryDir dir;
    const QString moj = dir.filePath(QStringLiteral("note.moj"));
    const QString qink = dir.filePath(QStringLiteral("note.qink"));
    QVERIFY(QFile::copy(dataFile(QStringLiteral("MrWriter.moj")), moj));
    QVERIFY(documentWith(5).saveQInk(qink));
    const QByteArray original = bytesOf(moj);
    const QByteArray other = bytesOf(qink);

    Window w;
    QVERIFY(w.window.loadFile(moj));
    w.draw(100);
    QString proposed;
    {
        const auto cancelling = answerModals({[&proposed](QWidget *modal) {
            auto *dialog = qobject_cast<QFileDialog *>(modal);
            QVERIFY(dialog);
            proposed = dialog->selectedFiles().value(0);
            dialog->reject();
        }});
        QVERIFY(!w.window.saveFile());
    }
    QCOMPARE(QFileInfo(proposed), QFileInfo(qink));
    QCOMPARE(bytesOf(qink), other);
    QVERIFY(w.window.isWindowModified());

    const QString named = dir.filePath(QStringLiteral("note 2.qink"));
    {
        const auto typing = answerModals({typeFileName(named)});
        QVERIFY(w.window.saveFile());
    }
    w.window.waitForSaves();
    QVERIFY(!w.window.isWindowModified());
    // From then on it is the file named, and nothing is asked.
    w.draw(200);
    const auto nothingAsked = answerModals({});
    QVERIFY(w.window.saveFile(MainWindow::SaveWait::Yes));
    QCOMPARE(elementsInFile(named), w.widget->editor().document().pages.at(0).elements().size());
    QCOMPARE(bytesOf(moj), original);
    QCOMPARE(bytesOf(qink), other);
}

void TestSaving::saveWritesTheFileThatWasNamed_data()
{
    QTest::addColumn<QString>("typed");
    QTest::addColumn<QString>("file");
    QTest::newRow("plain") << QStringLiteral("Math") << QStringLiteral("Math.qink");
    QTest::newRow("with the suffix") << QStringLiteral("Math.qink") << QStringLiteral("Math.qink");
    QTest::newRow("a dot") << QStringLiteral("Math 1.1") << QStringLiteral("Math 1.1.qink");
    QTest::newRow("a dot and the suffix") << QStringLiteral("Math 1.1.qink") << QStringLiteral("Math 1.1.qink");
    QTest::newRow("another suffix") << QStringLiteral("notes.txt") << QStringLiteral("notes.txt.qink");
}

// Every save writes the one file the name typed stands for, and no other: "Math 1.1" and
// "Math 1.2" are two files, neither of them "Math 1.qink".
void TestSaving::saveWritesTheFileThatWasNamed()
{
    QFETCH(QString, typed);
    QFETCH(QString, file);
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString other = dir.filePath(QStringLiteral("Math 1.qink"));
    QVERIFY(documentWith(7).saveQInk(other));
    const QByteArray before = bytesOf(other);
    Window w;
    w.draw(100);
    {
        const auto typing = answerModals({typeFileName(dir.filePath(typed))});
        QVERIFY(w.window.saveFile());
    }
    w.window.waitForSaves();
    w.draw(200);
    const auto nothingAsked = answerModals({});
    QVERIFY(w.window.saveFile(MainWindow::SaveWait::Yes));
    QStringList expected{QStringLiteral("Math 1.qink"), file};
    expected.sort();
    QCOMPARE(QDir(dir.path()).entryList(QDir::Files, QDir::Name), expected);
    QCOMPARE(elementsInFile(dir.filePath(file)), size_t(2));
    QCOMPARE(bytesOf(other), before);
    QVERIFY(w.window.windowTitle().contains(file.chopped(5)));
}

// The suffix QInk adds can make it the name of another document: that is not replaced unasked.
void TestSaving::addingTheSuffixAsksBeforeReplacing()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString other = dir.filePath(QStringLiteral("Math 1.1.qink"));
    QVERIFY(documentWith(7).saveQInk(other));
    const QByteArray before = bytesOf(other);
    Window w;
    w.draw(100);
    {
        const auto answers = answerModals(
            {typeFileName(dir.filePath(QStringLiteral("Math 1.1"))), clickButton(QMessageBox::No), typeFileName(dir.filePath(QStringLiteral("Math 1.2")))});
        QVERIFY(w.window.saveFile(MainWindow::SaveWait::Yes));
    }
    QCOMPARE(bytesOf(other), before);
    QCOMPARE(elementsInFile(dir.filePath(QStringLiteral("Math 1.2.qink"))), size_t(1));
    {
        const auto answers = answerModals({typeFileName(dir.filePath(QStringLiteral("Math 1.1"))), clickButton(QMessageBox::Yes)});
        QVERIFY(w.window.saveFileAs(MainWindow::SaveWait::Yes));
    }
    QCOMPARE(elementsInFile(other), size_t(1));
}

void TestSaving::anUpperCaseSuffixIsKept()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("NOTES.QINK"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    Window w;
    QVERIFY(w.window.loadFile(fileName));
    w.draw(100);
    const auto nothingAsked = answerModals({});
    QVERIFY(w.window.saveFile(MainWindow::SaveWait::Yes));
    QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList{QStringLiteral("NOTES.QINK")});
    QCOMPARE(elementsInFile(fileName), size_t(2));
}

void TestSaving::saveAsksWhenTheFileChanged_data()
{
    QTest::addColumn<QMessageBox::StandardButton>("answer");
    QTest::newRow("overwrite") << QMessageBox::Yes;
    QTest::newRow("save as") << QMessageBox::No;
    QTest::newRow("cancel") << QMessageBox::Cancel;
}

// Another program, or another computer through a synced folder, changed the file since it was
// opened: saving over it is the user's choice.
void TestSaving::saveAsksWhenTheFileChanged()
{
    QFETCH(QMessageBox::StandardButton, answer);
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("shared.qink"));
    const QString elsewhere = dir.filePath(QStringLiteral("mine.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    Window w;
    QVERIFY(w.window.loadFile(fileName));
    w.draw(100);
    QVERIFY(documentWith(4).saveQInk(fileName)); // by someone else
    QString told;
    QList<std::function<void(QWidget *)>> answers{[&told, answer](QWidget *modal) {
        if (auto *box = qobject_cast<QMessageBox *>(modal)) {
            told = box->text();
        }
        clickButton(answer)(modal);
    }};
    if (answer == QMessageBox::No) {
        answers.append(typeFileName(elsewhere));
    }
    {
        const auto answering = answerModals(answers);
        QCOMPARE(w.window.saveFile(MainWindow::SaveWait::Yes), answer != QMessageBox::Cancel);
    }
    QVERIFY(told.contains(QStringLiteral("shared.qink")));
    QCOMPARE(elementsInFile(fileName), answer == QMessageBox::Yes ? size_t(2) : size_t(4));
    QCOMPARE(QFile::exists(elsewhere), answer == QMessageBox::No);
    QCOMPARE(w.window.isWindowModified(), answer == QMessageBox::Cancel);
    if (answer != QMessageBox::Cancel) {
        // The file is this window's again.
        w.draw(200);
        const auto nothingAsked = answerModals({});
        QVERIFY(w.window.saveFile(MainWindow::SaveWait::Yes));
        QCOMPARE(elementsInFile(answer == QMessageBox::Yes ? fileName : elsewhere), size_t(3));
    }
}

// Nothing is asked for the window's own saves, however quickly they follow one another, for a file
// put back as it was with a new time, nor for one that is gone.
void TestSaving::saveDoesNotAskWithoutAReason()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("mine.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    const auto nothingAsked = answerModals({});
    Window w;
    QVERIFY(w.window.loadFile(fileName));
    for (int i = 0; i < 5; ++i) {
        w.draw(60 + 30 * i);
        QVERIFY(w.window.saveFile());
    }
    w.window.waitForSaves();
    QCOMPARE(elementsInFile(fileName), size_t(6));

    w.window.autosave().finish(); // its fingerprint is taken
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(-3600), QFileDevice::FileModificationTime));
    }
    w.draw(240);
    QVERIFY(w.window.saveFile(MainWindow::SaveWait::Yes));
    QCOMPARE(elementsInFile(fileName), size_t(7));

    QVERIFY(QFile::remove(fileName));
    w.draw(270);
    QVERIFY(w.window.saveFile(MainWindow::SaveWait::Yes));
    QCOMPARE(elementsInFile(fileName), size_t(8));
}

// One file in two windows, as when each belongs to a QInk of its own: the later save asks before it
// throws away what the other saved.
void TestSaving::theOtherWindowsSaveIsNotReplacedSilently()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("shared.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    Window a;
    Window b;
    QVERIFY(a.window.loadFile(fileName));
    QVERIFY(b.window.loadFile(fileName));
    a.draw(100);
    a.draw(150);
    QVERIFY(a.window.saveFile(MainWindow::SaveWait::Yes));
    b.draw(200);
    const auto answering = answerModals({clickButton(QMessageBox::Cancel)});
    QVERIFY(!b.window.saveFile(MainWindow::SaveWait::Yes));
    QCOMPARE(elementsInFile(fileName), size_t(3));
    QVERIFY(b.window.isWindowModified());
}

void TestSaving::saveAsNamesTheNewFile()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("named.qink"));
    Window w(60000, 60000); // copies written when asked for below, whatever the machine's speed
    w.draw(100);
    w.window.autosave().writeNow();
    w.window.autosave().finish();
    QVERIFY(w.window.saveAs(fileName)); // as Save As does with the name asked for
    w.window.waitForSaves();
    w.window.autosave().finish();
    QVERIFY(recoveryCopies(folder).isEmpty());
    w.draw(200);
    w.window.autosave().writeNow();
    w.window.autosave().finish();
    QCOMPARE(recoveryCopies(folder).size(), 1);
    QFile json(QDir(folder).filePath(recoveryCopies(folder).first().chopped(5) + QStringLiteral(".json")));
    QVERIFY(json.open(QIODevice::ReadOnly));
    const std::optional<QInkDoc::Recovery::Info> info = QInkDoc::Recovery::Info::fromJson(json.readAll());
    QVERIFY(info);
    QCOMPARE(QFileInfo(info->original), QFileInfo(fileName));
    QCOMPARE(info->docName, QStringLiteral("named"));
    QCOMPARE(info->fingerprint, QInkDoc::Recovery::fingerprint(fileName));
}

// Save is written on the writer's thread: until the file is written the document is unsaved, its
// copy kept; then it is saved and the copy goes.
void TestSaving::backgroundSaveMarksSavedOnceWritten()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("saved.qink"));
    Window w;
    w.draw(100);
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
    QStringList finished;
    QObject::connect(&w.window.autosave(), &Autosave::saveFinished, &w.window, [&finished](const QString &file, bool ok) {
        finished << (ok ? file : QString());
    });
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    w.window.autosave().save(fileName);
    QVERIFY(w.window.autosave().isSaving());
    QVERIFY(w.widget->editor().isModified());
    QVERIFY(!QFile::exists(fileName));
    blocker.release.release();
    QTRY_VERIFY(!w.window.autosave().isSaving());
    QVERIFY(!w.widget->editor().isModified());
    QCOMPARE(finished, QStringList{fileName});
    QCOMPARE(elementsInFile(fileName), size_t(1));
    w.window.autosave().finish();
    QVERIFY(recoveryCopies(folder).isEmpty());
}

// What is drawn while the file is written is not in it: the document stays unsaved, and undoing
// back to what was written does not claim the file has it.
void TestSaving::changesDuringSaveStayUnsaved()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("saved.qink"));
    Window w;
    w.draw(100);
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    w.window.autosave().save(fileName);
    w.draw(200);
    blocker.release.release();
    QTRY_VERIFY(!w.window.autosave().isSaving());
    QCOMPARE(elementsInFile(fileName), size_t(1));
    QVERIFY(w.widget->editor().isModified());
    // Back to before the first stroke, where the undo history was clean: the file has the stroke.
    w.widget->undo();
    w.widget->undo();
    QVERIFY(w.widget->editor().isModified());
    // The copy follows the canvas, not the copy written before the save.
    QTRY_VERIFY(w.window.autosave().isProtected());
    QCOMPARE(w.elementsInCopy(folder), size_t(0));
    QCOMPARE(recoveryCopies(folder).size(), 1);
}

void TestSaving::failedBackgroundSaveStaysUnsaved()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    QFile notAFolder(dir.filePath(QStringLiteral("file")));
    QVERIFY(notAFolder.open(QIODevice::WriteOnly));
    notAFolder.close();
    const QString fileName = notAFolder.fileName() + QStringLiteral("/saved.qink");
    Window w;
    w.draw(100);
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
    QStringList failed;
    QObject::connect(&w.window.autosave(), &Autosave::saveFinished, &w.window, [&failed](const QString &file, bool ok) {
        if (!ok) {
            failed << file;
        }
    });
    const auto answering = answerNextMessageBox(QMessageBox::Ok); // the window says so
    w.window.autosave().save(fileName);
    w.window.autosave().finishSaves();
    QCOMPARE(failed, QStringList{fileName});
    QVERIFY(!w.window.autosave().isSaving());
    QVERIFY(w.widget->editor().isModified());
    w.window.autosave().finish();
    QCOMPARE(recoveryCopies(folder).size(), 1);
}

// A save finished after another document took the canvas says how it went and nothing more.
void TestSaving::saveOfADocumentGoneTouchesNothing()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("saved.qink"));
    Window w;
    w.draw(100);
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    w.window.autosave().save(fileName);
    w.widget->newFile();
    w.window.autosave().documentShown();
    blocker.release.release();
    w.window.autosave().finishSaves();
    QCOMPARE(elementsInFile(fileName), size_t(1));
    QCOMPARE(w.widget->editor().document().docName(), QString());
    // The new document's copy names no file: the one saved was the other document's.
    w.draw(300);
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
    w.window.autosave().finish();
    QFile json(QDir(folder).filePath(recoveryCopies(folder).first().chopped(5) + QStringLiteral(".json")));
    QVERIFY(json.open(QIODevice::ReadOnly));
    const std::optional<QInkDoc::Recovery::Info> info = QInkDoc::Recovery::Info::fromJson(json.readAll());
    QVERIFY(info);
    QVERIFY(info->original.isEmpty());
}

// Ctrl+S returns at once; the status bar says Saving… until the file is written, then Saved.
void TestSaving::saveShowsSavingUntilWritten()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("named.qink"));
    Window w;
    w.draw(100);
    const auto saved = [&w] {
        return w.window.statusBar()->findChild<QLabel *>(QStringLiteral("savedStatus"))->text();
    };
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    QVERIFY(w.window.saveAs(fileName));
    QCOMPARE(saved(), QStringLiteral("Saving…"));
    QVERIFY(w.window.isWindowModified());
    QVERIFY(w.window.windowTitle().contains(QStringLiteral("named")));
    blocker.release.release();
    QTRY_COMPARE(saved(), QStringLiteral("Saved"));
    QVERIFY(!w.window.isWindowModified());
    QCOMPARE(elementsInFile(fileName), size_t(1));
}

// Save would leave out of the file what this version passed over: it asks for another name, and
// Cancel leaves everything as it is. Once saved, the file is this version's own.
void TestSaving::newerFileIsNotSavedOver()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("later.qink"));
    const QByteArray original =
        "<QInk docversion=\"" + QByteArray::number(DOC_VERSION) + "\"><page width=\"200\" height=\"300\"><layer/><recording>abc</recording></page></QInk>";
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(original), original.size());
    }
    Window w;
    {
        const auto told = answerModals({clickButton(QMessageBox::Ok)});
        QVERIFY(w.window.loadFile(fileName));
    }
    w.draw(100);
    QString proposed;
    {
        const auto cancelling = answerModals({[&proposed](QWidget *modal) {
            auto *dialog = qobject_cast<QFileDialog *>(modal);
            QVERIFY2(dialog, modal->metaObject()->className());
            proposed = dialog->selectedFiles().value(0);
            dialog->reject();
        }});
        QVERIFY(!w.window.saveFile());
    }
    QCOMPARE(QFileInfo(proposed), QFileInfo(dir.filePath(QStringLiteral("later copy.qink"))));
    QCOMPARE(bytesOf(fileName), original);
    QVERIFY(w.window.isWindowModified());

    const QString named = dir.filePath(QStringLiteral("mine.qink"));
    {
        const auto typing = answerModals({chooseFile(named)});
        QVERIFY(w.window.saveFile());
        // Again before the first is written: it goes to the same file, and nothing more is asked.
        w.draw(200);
        QVERIFY(w.window.saveFile());
    }
    w.window.waitForSaves();
    const auto nothingAsked = answerModals({});
    w.draw(300);
    QVERIFY(w.window.saveFile(MainWindow::SaveWait::Yes));
    QCOMPARE(elementsInFile(named), size_t(3));
    QCOMPARE(bytesOf(fileName), original);
}

// The copy is in this version's format and does not show that the file is a newer one's; its
// description does.
void TestSaving::restoredCopyOfANewerFileIsNotSavedOver()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("later.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    const QByteArray original = bytesOf(fileName);
    QInkDoc::Recovery::Leftover left = leftover(folder, QStringLiteral("later"), fileName, 2);
    left.info.fromNewerVersion = true;

    Window w;
    {
        const auto told = answerModals({clickButton(QMessageBox::Ok)}); // as when the file was opened
        QVERIFY(w.window.restore(left));
    }
    const auto cancelling = answerModals({[](QWidget *modal) {
        QVERIFY2(qobject_cast<QFileDialog *>(modal), modal->metaObject()->className());
        static_cast<QDialog *>(static_cast<QFileDialog *>(modal))->reject();
    }});
    QVERIFY(!w.window.saveFile());
    QCOMPARE(bytesOf(fileName), original);
}

// A file only a newer version can read says that, not that it is damaged.
void TestSaving::fileForANewerVersionSaysSo()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("later.qink"));
    const QByteArray next = QByteArray::number(DOC_VERSION + 1);
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("<QInk docversion=\"" + next + "\" readversion=\"" + next + "\"><page width=\"200\" height=\"300\"/></QInk>");
    }
    Window w;
    QString told;
    const auto answering = answerModals({chooseFile(fileName), [&told](QWidget *modal) {
                                             auto *box = qobject_cast<QMessageBox *>(modal);
                                             QVERIFY2(box, modal->metaObject()->className());
                                             told = box->text();
                                             box->button(QMessageBox::Ok)->click();
                                         }});
    openFile(w.window);
    QVERIFY2(told.contains(QStringLiteral("only be opened with that version")), qPrintable(told));
    QVERIFY(w.widget->editor().document().docName().isEmpty());
}

// A file with a number of no use in it opens put right, which is said, and Save asks for another name.
void TestSaving::repairedFileIsSaidAndNotSavedOver()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    const QByteArray content =
        "<QInk docversion=\"8\"><page width=\"200\" height=\"300\"><layer><stroke tool=\"pen\" color=\"#000000ff\" "
        "width=\"inf\" pressures=\"1 1\">1 2 30 40</stroke></layer></page></QInk>";
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }
    Window w;
    QString told;
    {
        const auto answering = answerModals({[&told](QWidget *modal) {
            auto *box = qobject_cast<QMessageBox *>(modal);
            QVERIFY2(box, modal->metaObject()->className());
            told = box->text();
            box->button(QMessageBox::Ok)->click();
        }});
        QVERIFY(w.window.loadFile(fileName));
    }
    QVERIFY2(told.contains(QStringLiteral("put right or left out")), qPrintable(told));
    const auto cancelling = answerModals({[](QWidget *modal) {
        QVERIFY2(qobject_cast<QFileDialog *>(modal), modal->metaObject()->className());
        static_cast<QDialog *>(static_cast<QFileDialog *>(modal))->reject();
    }});
    QVERIFY(!w.window.saveFile());
    QCOMPARE(bytesOf(fileName), content);
}

void TestSaving::pdfOfTooLargeAPageIsRefused()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString large = dir.filePath(QStringLiteral("large.pdf"));
    const QString largest = dir.filePath(QStringLiteral("largest.pdf"));
    PdfFixtures::Spec page;
    page.size = QSizeF(20, 14402);
    QVERIFY(PdfFixtures::write(large, PdfFixtures::pages({PdfFixtures::Spec(), page})));
    page.size = QSizeF(20, 14400);
    QVERIFY(PdfFixtures::write(largest, PdfFixtures::pages({page})));
    Window w;
    const size_t before = w.widget->editor().document().pages.size();
    for (const bool insert : {false, true}) {
        QString told;
        const auto answering = answerModals({[&told](QWidget *modal) {
            auto *box = qobject_cast<QMessageBox *>(modal);
            QVERIFY2(box, modal->metaObject()->className());
            told = box->text();
            box->button(QMessageBox::Ok)->click();
        }});
        QVERIFY(!(insert ? w.window.insertPdf(large) : w.window.loadFile(large)));
        QVERIFY2(told.contains(QStringLiteral("large.pdf has a page longer")), qPrintable(told));
        QCOMPARE(w.widget->editor().document().pages.size(), before);
    }
    const auto nothingSaid = answerModals({});
    QVERIFY(w.window.insertPdf(largest));
    QCOMPARE(w.widget->editor().document().pages.size(), before + 1);
    w.widget->editor().undoStack().undo();
}

// A save that fails is said so, naming the file; the document keeps the name it had, unsaved.
void TestSaving::failedSaveWarnsAndKeepsTheOldName()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    QFile notAFolder(dir.filePath(QStringLiteral("file")));
    QVERIFY(notAFolder.open(QIODevice::WriteOnly));
    notAFolder.close();
    const QString fileName = notAFolder.fileName() + QStringLiteral("/lost.qink");
    Window w;
    w.draw(100);
    QString told;
    const auto answering = answerModals({[&told](QWidget *modal) {
        if (auto box = qobject_cast<QMessageBox *>(modal)) {
            told = box->text();
            box->button(QMessageBox::Ok)->click();
        }
    }});
    QVERIFY(w.window.saveAs(fileName));
    w.window.waitForSaves();
    QTRY_VERIFY(told.contains(QDir::toNativeSeparators(fileName)));
    QCOMPARE(w.widget->editor().document().docName(), QString());
    QVERIFY(!w.window.windowTitle().contains(QStringLiteral("lost")));
    QCOMPARE(w.window.statusBar()->findChild<QLabel *>(QStringLiteral("savedStatus"))->text(), QStringLiteral("Unsaved"));
}

// A save there is no memory for says that, not only that it failed; the document stays unsaved.
void TestSaving::saveWithoutMemorySaysSo()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    Window w;
    QInkDoc::Document document;
    document.pages.edit(0).appendElement(std::make_unique<NoMemory>());
    document.setDocumentChanged(true);
    w.widget->setDocument(document);
    QString told;
    const auto answering = answerModals({[&told](QWidget *modal) {
        if (auto box = qobject_cast<QMessageBox *>(modal)) {
            told = box->text();
            box->button(QMessageBox::Ok)->click();
        }
    }});
    const auto enough = qScopeGuard([] {
        NoMemory::fails = false;
    });
    NoMemory::fails = true;
    QVERIFY(w.window.saveAs(fileName));
    w.window.waitForSaves();
    NoMemory::fails = false;
    QTRY_VERIFY2(told.contains(QStringLiteral("not enough memory to save")), qPrintable(told));
    QVERIFY(told.contains(QDir::toNativeSeparators(fileName)));
    QVERIFY(!QFile::exists(fileName));
    QVERIFY(w.widget->editor().document().documentChanged());
}

// An export there is no memory for leaves the file there was, and says so once.
void TestSaving::exportWithoutMemorySaysSo()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString out = dir.filePath(QStringLiteral("out.pdf"));
    QVERIFY(PdfFixtures::write(out, "there before"));
    Window w;
    QInkDoc::Document document;
    document.pages.edit(0).appendElement(std::make_unique<NoMemory>());
    w.widget->setDocument(document);
    QString name;
    QString told;
    const auto answering = answerModals({[&](QWidget *modal) {
        if (auto box = qobject_cast<QMessageBox *>(modal)) {
            name = box->objectName();
            told = box->text();
            box->button(QMessageBox::Ok)->click();
        }
    }});
    const auto enough = qScopeGuard([] {
        NoMemory::fails = false;
    });
    NoMemory::fails = true;
    QVERIFY(!w.window.exportPdfTo(out));
    NoMemory::fails = false;
    QCOMPARE(name, QStringLiteral("notEnoughMemory"));
    QVERIFY2(told.contains(QFileInfo(out).fileName()), qPrintable(told));
    QFile file(out);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("there before"));
    QCOMPARE(QDir(dir.path()).entryList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden).size(), 1);
}

// Closing right after Ctrl+S waits for the save instead of asking to save again.
void TestSaving::closeWaitsForTheSaveUnderWay()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("named.qink"));
    Window w;
    w.draw(100);
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    QVERIFY(w.window.saveAs(fileName));
    bool asked = false;
    const auto answering = answerModals({[&asked](QWidget *modal) {
        asked = true;
        clickButton(QMessageBox::Cancel)(modal);
    }});
    blocker.release.release();
    QVERIFY(w.window.close());
    QVERIFY(!asked);
    QCOMPARE(elementsInFile(fileName), size_t(1));
}

// Save in the question on closing waits for the file: if it cannot be written, the window stays.
void TestSaving::saveInTheCloseQuestionWaits()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(QInkDoc::Document().saveQInk(fileName));
    Window w;
    QVERIFY(w.window.loadFile(fileName));
    w.draw(100);
    // The writer's thread reads the opened file once, for its checksum: Windows deletes no file that
    // is being read.
    w.window.autosave().writer().finish();
    // A folder where the file was: nothing can be written over it.
    QVERIFY(QFile::remove(fileName));
    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("kept.qink")));
    const auto answering = answerModals({clickButton(QMessageBox::Save), clickButton(QMessageBox::Ok)});
    QVERIFY(!w.window.close());
    QVERIFY(w.window.isVisible());
    QVERIFY(w.widget->editor().isModified());
}

namespace
{

// A file name under a plain file: nothing can be written there, on any system.
QString unwritable(const QTemporaryDir &dir, const QString &name)
{
    QFile notAFolder(dir.filePath(QStringLiteral("file")));
    if (!notAFolder.exists() && (!notAFolder.open(QIODevice::WriteOnly))) {
        qFatal("cannot make a file");
    }
    return notAFolder.fileName() + QLatin1Char('/') + name;
}

}

// Save As fails, a Save just after it works: the document is saved, under the name it was saved as.
void TestSaving::failedSaveThenSavedKeepsTheName()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("named.qink"));
    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("named.qink"))); // the first save fails
    Window w;
    w.draw(100);
    const auto answering = answerNextMessageBox(QMessageBox::Ok);
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    QVERIFY(w.window.saveAs(fileName));
    w.window.autosave().writer().runOnThread([fileName]() {
        QDir().rmdir(fileName); // the second works
    });
    QVERIFY(w.window.saveFile());
    blocker.release.release();
    w.window.waitForSaves();
    QCOMPARE(w.widget->editor().document().docName(), QStringLiteral("named"));
    QVERIFY(!w.widget->editor().isModified());
    QCOMPARE(elementsInFile(fileName), size_t(1));
}

// Two saves under other names fail: the document has the name it was opened with again.
void TestSaving::failedSavesGiveBackTheFirstName()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(QInkDoc::Document().saveQInk(fileName));
    Window w;
    QVERIFY(w.window.loadFile(fileName));
    w.draw(100);
    const auto answering = answerNextMessageBox(QMessageBox::Ok);
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    QVERIFY(w.window.saveAs(unwritable(dir, QStringLiteral("first.qink"))));
    QVERIFY(w.window.saveAs(unwritable(dir, QStringLiteral("second.qink"))));
    blocker.release.release();
    w.window.waitForSaves();
    QCOMPARE(w.widget->editor().document().docName(), QStringLiteral("kept"));
    QCOMPARE(QFileInfo(w.widget->editor().document().path()), QFileInfo(dir.path()));
    QVERIFY(w.widget->editor().isModified());
}

// A failed save of a document no longer shown is said, and leaves the one shown as it is.
void TestSaving::failedSaveOfADocumentGoneKeepsTheNewName()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString other = dir.filePath(QStringLiteral("other.qink"));
    QVERIFY(QInkDoc::Document().saveQInk(other));
    Window w;
    w.draw(100);
    bool told = false;
    const auto answering = answerModals({[&told](QWidget *modal) {
        told = true;
        clickButton(QMessageBox::Ok)(modal);
    }});
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    QVERIFY(w.window.saveAs(unwritable(dir, QStringLiteral("lost.qink"))));
    QVERIFY(w.window.loadFile(other));
    blocker.release.release();
    w.window.waitForSaves();
    QCOMPARE(w.widget->editor().document().docName(), QStringLiteral("other"));
    QTRY_VERIFY(told);
}

// Undone, while the file is written, back to the file as it was before: the canvas is kept in a copy.
void TestSaving::undoDuringSaveKeepsACopy()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("named.qink"));
    Window w;
    w.draw(100);
    QTRY_COMPARE(recoveryCopies(folder).size(), 1);
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    QVERIFY(w.window.saveAs(fileName));
    w.widget->undo(); // back to the empty page: the copy is let go
    blocker.release.release();
    w.window.waitForSaves();
    QCOMPARE(elementsInFile(fileName), size_t(1));
    QVERIFY(w.widget->editor().isModified());
    QTRY_VERIFY(w.window.autosave().isProtected());
    QCOMPARE(w.elementsInCopy(folder), size_t(0));
    QCOMPARE(recoveryCopies(folder).size(), 1);
}

// A save that fails while the pen is down is said once the stroke ends, not in the middle of it.
void TestSaving::saveWarningWaitsForThePen()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    w.draw(100);
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    QVERIFY(w.window.saveAs(unwritable(dir, QStringLiteral("lost.qink"))));
    w.pen(QEvent::MouseButtonPress, QPointF(100, 300));
    w.pen(QEvent::MouseMove, QPointF(150, 310));
    blocker.release.release();
    w.window.waitForSaves();
    QVERIFY(!QApplication::activeModalWidget());
    w.pen(QEvent::MouseMove, QPointF(200, 320));
    w.pen(QEvent::MouseButtonRelease, QPointF(200, 320));
    QWidget *box = QApplication::activeModalWidget();
    QVERIFY(qobject_cast<QMessageBox *>(box));
    QVERIFY(qobject_cast<QMessageBox *>(box)->text().contains(QStringLiteral("lost.qink")));
    box->close();
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(2));
}

// Once copies are stopped (the window closing), a save is written at once and the document saved.
void TestSaving::saveAfterStopMarksSaved()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("named.qink"));
    Window w;
    w.draw(100);
    w.window.autosave().stop();
    w.window.autosave().save(fileName);
    QCOMPARE(elementsInFile(fileName), size_t(1));
    QVERIFY(!w.widget->editor().isModified());
}

namespace
{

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

// While QInk waits for a long save to end (Save on Exit), it says so, rather than seem stuck.
void TestSaving::saveOnExitShowsProgress()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("notes.qink"));
    QVERIFY(documentWith(1).saveQInk(file));
    Window w(60000, 60000);
    QVERIFY(w.window.loadFile(file));
    w.draw(100);
    // A slow save: the writer is held until the progress shows, however busy the machine is; or for
    // 20 seconds, if it never does.
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    ProgressWatch watch;
    QElapsedTimer waited;
    waited.start();
    QTimer releaser;
    connect(&releaser, &QTimer::timeout, this, [&] {
        if (!watch.events.isEmpty() || waited.hasExpired(20000)) {
            releaser.stop();
            blocker.release.release();
        }
    });
    releaser.start(10);
    const auto answering = answerModals({clickButton(QMessageBox::Save)});
    QVERIFY(w.window.close());
    QVERIFY2(!watch.events.isEmpty() && watch.events.first().first == QEvent::Show, "no progress shown");
    QInkDoc::Document saved;
    QVERIFY(saved.loadQInk(file));
    QCOMPARE(saved.pages.at(0).elements().size(), size_t(2));
}

namespace
{

// A document whose export takes a while: many pages of many strokes. times: the pages so many times
// over, sharing their strokes' points. An export to be cancelled in its progress dialog has to last
// well past the half second until that shows, however fast the build and the computer are.
QInkDoc::Document longToExport(int times = 1)
{
    QInkDoc::Document document;
    document.pages.clear();
    for (int i = 0; i < 1500; ++i) {
        QInkDoc::Page page;
        for (int j = 0; j < 40; ++j) {
            QPolygonF points;
            QVector<qreal> pressures;
            for (int k = 0; k < 30; ++k) {
                points << QPointF(20 + j * 10 + k, 30 + k * 20 + (i % 7));
                pressures << 0.5 + 0.01 * k;
            }
            QInkDoc::Stroke stroke;
            stroke.points = points;
            stroke.pressures = pressures;
            stroke.penWidth = 1.5;
            page.appendElement(stroke.clone());
        }
        document.pages.push_back(std::move(page));
    }
    const QInkDoc::PageList once = document.pages;
    for (int i = 1; i < times; ++i) {
        for (const QInkDoc::Page &page : once) {
            document.pages.push_back(page);
        }
    }
    return document;
}

// Notes, and closes, any message box shown (not the progress dialog, which is modal too).
[[nodiscard]] std::unique_ptr<QTimer> noteMessages(bool &told)
{
    auto timer = std::make_unique<QTimer>();
    QObject::connect(timer.get(), &QTimer::timeout, [&told] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            told = true;
            box->reject();
        }
    });
    timer->start(10);
    return timer;
}

// Presses Cancel in the first progress dialog shown in window, noting its text.
[[nodiscard]] std::unique_ptr<QTimer> cancelProgress(QWidget &window, QString &label)
{
    auto timer = std::make_unique<QTimer>();
    QObject::connect(timer.get(), &QTimer::timeout, &window, [&window, &label, t = timer.get()] {
        auto *dialog = window.findChild<QProgressDialog *>();
        if (dialog && dialog->isVisible()) {
            label = dialog->labelText();
            if (auto *cancel = dialog->findChild<QPushButton *>()) {
                cancel->click(); // as the user presses it
            }
            t->stop();
        }
    });
    timer->start(20);
    return timer;
}

}

// An export that takes a while shows its progress, named, and Cancel there writes nothing, says
// nothing and leaves the document as it was.
void TestSaving::exportPdfShowsProgressAndCancels()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    w.widget->setDocument(longToExport(10));
    const QInkDoc::PageList before = w.widget->editor().document().pages;
    QString label;
    const auto cancelling = cancelProgress(w.window, label);
    bool told = false;
    const auto telling = noteMessages(told);
    const QString out = dir.filePath(QStringLiteral("out.pdf"));
    QVERIFY(!w.window.exportPdfTo(out));
    QCOMPARE(label, QStringLiteral("Exporting out.pdf…"));
    QVERIFY(w.window.wasCancelled());
    QVERIFY(!told);
    QCOMPARE(QDir(dir.path()).entryList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden), QStringList());
    const QInkDoc::PageList &after = w.widget->editor().document().pages;
    QCOMPARE(after.size(), before.size());
    for (size_t i = 0; i < before.size(); ++i) {
        QVERIFY(after.shares(i, before)); // a page changed is a new one
    }
}

// While an export runs, the window takes no input, as while a file opens.
void TestSaving::exportWhileEditingIsRefused()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    w.widget->setDocument(longToExport());
    const size_t before = w.widget->editor().document().pages.at(0).elements().size();
    std::optional<size_t> drawn;
    QTimer::singleShot(100, &w.window, [&] {
        w.pen(QEvent::MouseButtonPress, {100, 100});
        w.pen(QEvent::MouseMove, {150, 120});
        w.pen(QEvent::MouseButtonRelease, {150, 120});
        drawn = w.widget->editor().document().pages.at(0).elements().size();
    });
    QVERIFY(w.window.exportPdfTo(dir.filePath(QStringLiteral("out.pdf"))));
    QCOMPARE(drawn, std::optional<size_t>(before));
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), before);
}

// The Xournal++ export shows its progress too, and Cancel there writes nothing.
void TestSaving::exportXournalppShowsProgressAndCancels()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    w.widget->setDocument(longToExport(10));
    QString label;
    const auto cancelling = cancelProgress(w.window, label);
    bool told = false;
    const auto telling = noteMessages(told);
    QVERIFY(!w.window.exportXournalppTo(dir.filePath(QStringLiteral("out.xopp"))));
    QCOMPARE(label, QStringLiteral("Exporting out.xopp…"));
    QVERIFY(w.window.wasCancelled());
    QVERIFY(!told);
    QCOMPARE(QDir(dir.path()).entryList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden), QStringList());
}

// A document opened from a PDF and never saved is exported beside the PDF, never over it.
void TestSaving::exportNameOfAnOpenedPdf()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(redSquarePdf(dir, QStringLiteral("lecture.pdf"))));
    QCOMPARE(QFileInfo(w.window.exportFileName()), QFileInfo(dir.filePath(QStringLiteral("lecture annotated.pdf"))));
    // Inserted into a new document, the same.
    Window other;
    QCOMPARE(other.window.exportFileName(), QDir::homePath());
    QVERIFY(other.window.insertPdf(redSquarePdf(dir, QStringLiteral("slides.pdf"))));
    QCOMPARE(QFileInfo(other.window.exportFileName()), QFileInfo(dir.filePath(QStringLiteral("slides annotated.pdf"))));
}

// A document saved is exported under its own name, beside it.
void TestSaving::exportNameOfASavedDocument()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(redSquarePdf(dir, QStringLiteral("lecture.pdf"))));
    QVERIFY(w.window.saveAs(dir.filePath(QStringLiteral("notes.qink")), MainWindow::SaveWait::Yes));
    QCOMPARE(QFileInfo(w.window.exportFileName()), QFileInfo(dir.filePath(QStringLiteral("notes.pdf"))));
    // Saved under the PDF's own name, beside it: the export would be the PDF it shows.
    QVERIFY(w.window.saveAs(dir.filePath(QStringLiteral("lecture.qink")), MainWindow::SaveWait::Yes));
    QCOMPARE(QFileInfo(w.window.exportFileName()), QFileInfo(dir.filePath(QStringLiteral("lecture annotated.pdf"))));
    // Opened again, it is still told apart.
    Window reopened;
    QVERIFY(reopened.window.loadFile(dir.filePath(QStringLiteral("lecture.qink"))));
    QCOMPARE(QFileInfo(reopened.window.exportFileName()), QFileInfo(dir.filePath(QStringLiteral("lecture annotated.pdf"))));
}

void TestSaving::exportWritesTheFile()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    QVERIFY(w.window.loadFile(redSquarePdf(dir, QStringLiteral("lecture.pdf"))));
    const QString out = dir.filePath(QStringLiteral("out.pdf"));
    QVERIFY(w.window.exportPdfTo(out));
    QFile file(out);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(QInkDoc::Pdf::inspect(file.readAll()).status, QInkDoc::Pdf::OpenStatus::Ok);
}

// A failed export is told, not passed over in silence.
void TestSaving::failedExportIsTold()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    bool told = false;
    const auto answering = answerModals({[&told](QWidget *modal) {
        told = qobject_cast<QMessageBox *>(modal) != nullptr;
        clickButton(QMessageBox::Ok)(modal);
    }});
    QVERIFY(!w.window.exportPdfTo(dir.filePath(QStringLiteral("missing/out.pdf"))));
    QVERIFY(told);
}

// A Xournal++ file drawn on a protected PDF asks for its password as Open does.
void TestSaving::xoppOnAProtectedPdfAsksThePassword()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "pa55-word");
    int asked = 0;
    const QInkDoc::Pdf::OpenedFile opened = QInkDoc::Pdf::openFile(pdf, answering(asked, "pa55-word"));
    QVERIFY(opened.source);
    QInkDoc::Document document;
    document.pages.edit(0).setWidth(200);
    document.pages.edit(0).setHeight(300);
    document.pages.edit(0).setPdf(opened.source, 0);
    const QString xopp = dir.filePath(QStringLiteral("notes.xopp"));
    QInkDoc::XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(document, xopp, losses));

    int askedAgain = 0;
    Window w;
    w.window.setPasswordPrompt(answering(askedAgain, "pa55-word"));
    QVERIFY(w.window.loadFile(xopp));
    QCOMPARE(askedAgain, 1);
    QVERIFY(w.widget->editor().document().pages[0].hasPdf());

    // Cancelled: nothing opens, and nothing is told.
    int cancelled = 0;
    Window other;
    other.window.setPasswordPrompt(answering(cancelled, QByteArray()));
    QVERIFY(!other.window.loadFile(xopp));
    QVERIFY(other.window.wasCancelled());
    QVERIFY(!other.widget->editor().document().pages[0].hasPdf());
}

namespace
{

// Answers the modal dialogs that show, the first with button and any after it with Escape,
// keeping the object names of the message boxes among them in titles.
[[nodiscard]] std::unique_ptr<QTimer> answerAndRecord(QMessageBox::StandardButton button, QStringList &titles)
{
    const auto record = [&titles](QMessageBox::StandardButton answer) {
        return [&titles, answer](QWidget *modal) {
            // Not the progress of the opening, which may show behind a question.
            if (auto box = qobject_cast<QMessageBox *>(modal)) {
                titles.append(box->objectName()); // macOS shows no title
                if (QAbstractButton *chosen = box->button(answer)) {
                    chosen->click();
                } else {
                    box->reject();
                }
            }
        };
    };
    return answerModals({record(button), record(QMessageBox::Escape), record(QMessageBox::Escape)});
}

// A .qink of strokes in dir.
QString savedQink(const QTemporaryDir &dir, int strokes = 3)
{
    const QString fileName = dir.filePath(QStringLiteral("large.qink"));
    QInkDoc::Document document = documentWith(strokes);
    if (!document.saveQInk(fileName)) {
        qFatal("cannot save");
    }
    return fileName;
}

}

// Past the question's size, opening asks first, and a Yes opens the document.
void TestSaving::openLargeAsksYesOpens()
{
    QTemporaryDir dir;
    const QString fileName = savedQink(dir);
    SizeLimit::setAskAboveForTests(100);
    Window w;
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Yes, titles);
    QVERIFY(w.window.loadFile(fileName));
    QCOMPARE(titles, QStringList{QStringLiteral("veryLargeDocument")});
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(3));
}

// A No leaves the window as it was, and nothing else is said.
void TestSaving::openLargeNoKeepsWindow()
{
    QTemporaryDir dir;
    const QString fileName = savedQink(dir);
    SizeLimit::setAskAboveForTests(100);
    Window w;
    const QString title = w.window.windowTitle();
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::No, titles);
    QVERIFY(!w.window.loadFile(fileName));
    QTest::qWait(100);
    QCOMPARE(titles, QStringList{QStringLiteral("veryLargeDocument")});
    QVERIFY(w.widget->editor().document().pages.at(0).elements().empty());
    QCOMPARE(w.window.windowTitle(), title);
}

// Past the stop nothing is asked: the window says why, and the file is left as it is.
void TestSaving::openTooLargeTellsAndKeepsWindow()
{
    QTemporaryDir dir;
    const QString fileName = savedQink(dir);
    const QByteArray before = [&fileName] {
        QFile file(fileName);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }();
    SizeLimit::setMachineMemoryForTests(2);
    Window w;
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Ok, titles);
    QVERIFY(!w.window.loadFile(fileName));
    QTest::qWait(100);
    QCOMPARE(titles, QStringList{QStringLiteral("documentTooLarge")});
    QVERIFY(w.widget->editor().document().pages.at(0).elements().empty());
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), before);
}

// Restoring a copy of unsaved work asks as opening a file does.
void TestSaving::restoreLargeCopyAsks()
{
    QTemporaryDir dir;
    const QInkDoc::Recovery::Leftover left = leftover(dir.path(), QStringLiteral("notes"), QString(), 3);
    SizeLimit::setAskAboveForTests(100);
    Window w;
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Yes, titles);
    QVERIFY(w.window.restore(left));
    QCOMPARE(titles, QStringList{QStringLiteral("veryLargeDocument")});
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(3));
}

// Insert PDF… counts the PDF at its size.
void TestSaving::insertPdfAsks()
{
    QTemporaryDir dir;
    const QString pdf = redSquarePdf(dir);
    SizeLimit::setAskAboveForTests(100);
    Window w;
    QStringList titles;
    QString text;
    const auto answering = answerModals({[&titles, &text](QWidget *modal) {
        if (auto box = qobject_cast<QMessageBox *>(modal)) {
            titles.append(box->objectName()); // macOS shows no title
            text = box->text();
            box->button(QMessageBox::No)->click();
        }
    }});
    QVERIFY(!w.window.insertPdf(pdf));
    QTest::qWait(100);
    QCOMPARE(titles, QStringList{QStringLiteral("veryLargeDocument")});
    // A PDF is not unpacked: its size is said as it is.
    QVERIFY2(!text.contains(QStringLiteral("unpacks")), qPrintable(text));
    QCOMPARE(w.widget->editor().document().pages.size(), size_t(1));
}

// An .xopp past the stop is not imported, and the window says why.
void TestSaving::importXoppTooLargeTells()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.xopp"));
    QInkDoc::Document document = documentWith(3);
    QInkDoc::XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(document, fileName, losses));
    SizeLimit::setMachineMemoryForTests(2);
    Window w;
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Ok, titles);
    QVERIFY(!w.window.loadFile(fileName));
    QTest::qWait(100);
    QCOMPARE(titles, QStringList{QStringLiteral("documentTooLarge")});
}

namespace
{

size_t strokesSaved(const QString &fileName)
{
    SizeLimit::setMachineMemoryForTests(0); // to read it back
    SizeLimit::setAskAboveForTests(0);
    QInkDoc::Document document;
    return document.loadQInk(fileName) ? document.pages.at(0).elements().size() : 0;
}

}

// Saving a document this machine would not open warns first; Save writes it all the same.
void TestSaving::tooLargeSaveAskedThenWritten()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.qink"));
    Window w;
    w.draw(100);
    SizeLimit::setMachineMemoryForTests(2);
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Save, titles);
    QVERIFY(w.window.saveAs(fileName, MainWindow::SaveWait::Yes));
    QCOMPARE(titles, QStringList{QStringLiteral("saveVeryLargeDocument")});
    QVERIFY(!w.widget->editor().isModified());
    QCOMPARE(strokesSaved(fileName), size_t(1));
}

// Cancel leaves the document unsaved, as before the click, with no word of a failure.
void TestSaving::tooLargeSaveCancelLeavesUnsaved()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.qink"));
    Window w;
    w.draw(100);
    SizeLimit::setMachineMemoryForTests(2);
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Cancel, titles);
    QVERIFY(!w.window.saveAs(fileName, MainWindow::SaveWait::Yes));
    QTest::qWait(100);
    QCOMPARE(titles, QStringList{QStringLiteral("saveVeryLargeDocument")});
    QVERIFY(!QFile::exists(fileName));
    QVERIFY(w.widget->editor().isModified());
    QVERIFY(w.widget->editor().document().docName().isEmpty());
}

// Once saved anyway, the same document is not asked about again at every Ctrl+S.
void TestSaving::tooLargeSaveAskedOnce()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.qink"));
    Window w;
    w.draw(100);
    SizeLimit::setMachineMemoryForTests(2);
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Save, titles);
    QVERIFY(w.window.saveAs(fileName, MainWindow::SaveWait::Yes));
    w.draw(200);
    QVERIFY(w.window.saveAs(fileName, MainWindow::SaveWait::Yes));
    QTest::qWait(100);
    QCOMPARE(titles, QStringList{QStringLiteral("saveVeryLargeDocument")});
    QCOMPARE(strokesSaved(fileName), size_t(2));
}

// Closing waits for a save under way, and its question is asked then: no hang, the file written.
void TestSaving::tooLargeSaveDuringCloseIsAsked()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.qink"));
    Window w;
    w.draw(100);
    SizeLimit::setMachineMemoryForTests(2);
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Save, titles);
    QVERIFY(w.window.saveAs(fileName));
    QVERIFY(w.window.close());
    QCOMPARE(titles, QStringList{QStringLiteral("saveVeryLargeDocument")});
    QCOMPARE(strokesSaved(fileName), size_t(1));
}

// Past the question's size but within the stop, saving says nothing: opening will ask.
void TestSaving::largeButOpenableSaveNotAsked()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.qink"));
    Window w;
    w.draw(100);
    SizeLimit::setAskAboveForTests(100);
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Save, titles);
    QVERIFY(w.window.saveAs(fileName, MainWindow::SaveWait::Yes));
    QTest::qWait(100);
    QVERIFY(titles.isEmpty());
    QCOMPARE(strokesSaved(fileName), size_t(1));
}

// The question waits for the pen to lift: it would take the rest of the stroke.
void TestSaving::tooLargeSaveWaitsForThePenToLift()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.qink"));
    Window w;
    w.draw(100);
    SizeLimit::setMachineMemoryForTests(2);
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Save, titles);
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    QVERIFY(w.window.saveAs(fileName));
    w.pen(QEvent::MouseButtonPress, QPointF(100, 300));
    w.pen(QEvent::MouseMove, QPointF(150, 310));
    blocker.release.release();
    w.window.autosave().writer().finish();
    QTest::qWait(200);
    QVERIFY(titles.isEmpty());
    QVERIFY(w.window.autosave().isSaving());
    w.pen(QEvent::MouseMove, QPointF(200, 320));
    w.pen(QEvent::MouseButtonRelease, QPointF(200, 320));
    QTRY_COMPARE(titles, QStringList{QStringLiteral("saveVeryLargeDocument")});
    w.window.autosave().finishSaves();
    QCOMPARE(strokesSaved(fileName), size_t(2));
}

// An .xopp this machine would not import is exported after a warning, as Save does.
void TestSaving::exportTooLargeAsksThenWrites()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.xopp"));
    Window w;
    w.draw(100);
    SizeLimit::setMachineMemoryForTests(2);
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Save, titles);
    QVERIFY(w.window.exportXournalppTo(fileName));
    QCOMPARE(titles, QStringList{QStringLiteral("exportVeryLargeDocument")});
    QVERIFY(QFile::exists(fileName));
}

void TestSaving::exportTooLargeCancelWritesNothing()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.xopp"));
    Window w;
    w.draw(100);
    SizeLimit::setMachineMemoryForTests(2);
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Cancel, titles);
    QVERIFY(!w.window.exportXournalppTo(fileName));
    QTest::qWait(100);
    QCOMPARE(titles, QStringList{QStringLiteral("exportVeryLargeDocument")});
    QVERIFY(!QFile::exists(fileName));
}

namespace
{

// Two saves of a document too large to open here, both under way before either is answered.
void twoSavesInFlight(Window &w, const QString &fileName)
{
    w.draw(100);
    SizeLimit::setMachineMemoryForTests(2);
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    QVERIFY(w.window.saveAs(fileName));
    QVERIFY(w.window.saveAs(fileName));
    blocker.release.release();
    w.window.autosave().writer().finish();
    w.window.autosave().finishSaves();
}

}

// The second save, done while the first is being asked about, is not asked about again.
void TestSaving::twoTooLargeSavesInFlightAskOnce()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.qink"));
    Window w;
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Save, titles);
    twoSavesInFlight(w, fileName);
    QCOMPARE(titles, QStringList{QStringLiteral("saveVeryLargeDocument")});
    QVERIFY(!w.window.autosave().isSaving());
    QVERIFY(!w.widget->editor().isModified());
    QCOMPARE(strokesSaved(fileName), size_t(1));
}

// Cancel is the answer for both: nothing is written.
void TestSaving::cancelWinsOverASaveFinishedMeanwhile()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.qink"));
    Window w;
    QStringList titles;
    const auto answering = answerAndRecord(QMessageBox::Cancel, titles);
    twoSavesInFlight(w, fileName);
    QTest::qWait(100);
    QCOMPARE(titles, QStringList{QStringLiteral("saveVeryLargeDocument")});
    QVERIFY(!QFile::exists(fileName));
    QVERIFY(w.widget->editor().isModified());
    QVERIFY(!w.window.autosave().isSaving());
}

QTEST_MAIN(TestSaving)

#include "tst_saving.moc"
