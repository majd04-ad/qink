// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the undo commands on a real canvas: each test sets up a Widget inside a scroll area,
// the way MainWindow does, and pushes commands onto its editor's undo stack, so that what the
// canvas shows (its state, page buffers and size) is checked too. tst_editor checks the commands
// on an editor alone.

#include "answermodals.h"
#include "app/appsettings.h"
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/pagerenderer.h"
#include "app/canvas/pdfrenderqueue.h"
#include "app/canvas/ruler.h"
#include "app/canvas/tools/shapegeometry.h"
#include "app/canvas/widget.h"
#include "app/panels/pagelist.h"
#include "app/panels/savedlist.h"
#include "app/panels/sidepanel.h"
#include "app/panels/snippetstore.h"
#include "app/ui/autosave.h"
#include "app/ui/backgroundopen.h"
#include "app/ui/mainwindow.h"
#include "app/ui/pagesettingsdialog.h"
#include "app/ui/passwordprompt.h"
#include "app/ui/quickmenu.h"
#include "app/ui/recoverydialog.h"
#include "canvasview.h"
#include "core/editing/commands.h"
#include "core/formats/clipboardformat.h"
#include "core/formats/container.h"
#include "core/formats/qinkdoc.h"
#include "core/formats/recovery.h"
#include "core/formats/sizelimit.h"
#include "core/formats/xopp.h"
#include "core/model/image.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "core/view/canvasplace.h"
#include "dragevents.h"
#include "nomemory.h"
#include "pagesummary.h"
#include "pdffixtures.h"
#include "photofixture.h"
#include "version.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QInputMethodEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPageSize>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QSemaphore>
#include <QSet>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>
#include <QThread>
#include <QTimer>
#include <QToolBar>
#include <QTouchEvent>
#include <QTranslator>
#include <QXmlStreamWriter>
#include <algorithm>
#include <atomic>
#include <functional>
#include <thread>

#include <memory>
#include <mutex>
#include <type_traits>

using QInkDoc::Stroke;
using State = Widget::State;

namespace
{

QString dataFile(const QString &name)
{
    return QStringLiteral(QINK_TEST_DATA_DIR "/") + name;
}

std::unique_ptr<QInkDoc::Element> strokeAt(qreal x, qreal y)
{
    Stroke stroke;
    stroke.points = QPolygonF({QPointF(x, y), QPointF(x + 10, y + 5)});
    stroke.pressures = {1.0, 1.0};
    stroke.color = QInkDoc::blue;
    stroke.penWidth = 1.41;
    stroke.pattern = QInkDoc::solidLinePattern;
    return stroke.clone();
}

// The full contents of a page (size, background and every element as .moj XML),
// so that two states can be compared exactly.
QByteArray snapshot(const QInkDoc::Page &page)
{
    QByteArray xml;
    QXmlStreamWriter writer(&xml);
    writer.writeStartElement(QStringLiteral("page"));
    writer.writeAttribute(QStringLiteral("size"), QStringLiteral("%1x%2").arg(page.width()).arg(page.height()));
    writer.writeAttribute(QStringLiteral("background"), page.backgroundColor().name(QColor::HexArgb));
    for (const auto &element : page.elements()) {
        element->toXml(writer);
    }
    writer.writeEndElement();
    return xml;
}

QByteArray snapshot(const QInkDoc::Document &document)
{
    QByteArray all;
    for (const auto &page : document.pages) {
        all.append(snapshot(page));
    }
    return all;
}

// A Widget wired up like MainWindow does it, showing a sample document (or an
// empty one for an empty file name), opened the way File > Open does it.
struct Canvas {
    QAbstractScrollArea area;
    Widget *widget;

    explicit Canvas(const QString &file = QStringLiteral("MrWriter.moj"))
    {
        area.resize(800, 600);
        widget = new Widget(&area);
        area.show();

        QInkDoc::Document document;
        if (!file.isEmpty() && !document.loadQInk(dataFile(file))) {
            qFatal("cannot load %s", qPrintable(file));
        }
        widget->setDocument(document);
    }

    QInkDoc::Document &document()
    {
        return widget->editor().document();
    }

    QInkDoc::Page &page(size_t pageNum = 0)
    {
        return widget->editor().document().pages.edit(pageNum);
    }

    QUndoStack &stack()
    {
        return widget->editor().undoStack();
    }

    // Lassoes the given rectangle of page 0 (clockwise, so touched elements are selected).
    void select(QRectF rect)
    {
        QInkDoc::Selection selection;
        selection.setSelectionPolygon(QPolygonF({rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()}));
        stack().push(new CreateSelectionCommand(&widget->editor(), 0, selection));
    }

    // Two A4 pages at zoom 1: page 0 covers y 0-842 on the canvas, the gap
    // between the pages 842-852, page 1 starts at 852.
    void twoPages()
    {
        stack().push(new AddPageCommand(&widget->editor(), 1));
        widget->zoomTo(1.0);
        widget->setCurrentTool(Widget::Tool::PEN);
    }

    // Sends the mouse event the pen tool reacts to, at a canvas position.
    void pen(QEvent::Type type, QPointF pos)
    {
        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, onWidget(*widget, pos), widget->toGlobal(pos), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    }

    // Draws a pen stroke through the given canvas positions.
    void draw(const QList<QPointF> &path)
    {
        pen(QEvent::MouseButtonPress, path.first());
        for (qsizetype i = 1; i < path.size(); ++i) {
            pen(QEvent::MouseMove, path.at(i));
        }
        pen(QEvent::MouseButtonRelease, path.last());
    }

    const Stroke *stroke(size_t pageNum, size_t elementNum)
    {
        return dynamic_cast<const Stroke *>(page(pageNum).elements().at(elementNum).get());
    }
};

// The recovery folder of this run, emptied.
QString emptyRecoveryFolder()
{
    const QString folder = QInkDoc::Recovery::defaultFolder();
    QDir(folder).removeRecursively();
    QDir().mkpath(folder);
    return folder;
}

QStringList recoveryCopies(const QString &folder)
{
    return QDir(folder).entryList({QStringLiteral("*.qink")}, QDir::Files);
}

size_t elementsInCopy(const QString &folder)
{
    const QStringList copies = recoveryCopies(folder);
    QInkDoc::Document copy;
    if (copies.size() != 1 || !copy.loadQInk(QDir(folder).filePath(copies.first()))) {
        return 0;
    }
    return copy.pages.at(0).elements().size();
}

// A main window shown with the pen, writing copies 50 ms after a change (or 500 ms into changes).
struct Window {
    MainWindow window;
    Widget *widget;
    explicit Window(int idleMs = 50, int ceilingMs = 500)
    {
        window.autosave().setDelays(idleMs, ceilingMs);
        window.show();
        if (!QTest::qWaitForWindowExposed(&window)) {
            qFatal("the window is not shown");
        }
        widget = window.findChild<Widget *>();
        window.setTool(Widget::Tool::PEN);
    }

    void pen(QEvent::Type type, QPointF pos)
    {
        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, onWidget(*widget, pos), widget->toGlobal(pos), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    }

    // The elements in the window's copy, once every copy asked for is written.
    size_t elementsInCopy(const QString &folder)
    {
        window.autosave().finish();
        return ::elementsInCopy(folder);
    }

    void draw(qreal y)
    {
        pen(QEvent::MouseButtonPress, QPointF(100, y));
        pen(QEvent::MouseMove, QPointF(150, y + 10));
        pen(QEvent::MouseMove, QPointF(200, y + 20));
        pen(QEvent::MouseButtonRelease, QPointF(200, y + 20));
    }
};

QInkDoc::Document documentWith(int strokes)
{
    QInkDoc::Document document;
    for (int i = 0; i < strokes; ++i) {
        document.pages.edit(0).appendElement(strokeAt(20, 20 + 30 * i));
    }
    return document;
}

// A copy left by a window gone, of a document with strokes, for a file (or none).
QInkDoc::Recovery::Leftover
leftover(const QString &folder, const QString &docName, const QString &original, int strokes, const QDateTime &written = QDateTime::currentDateTimeUtc())
{
    QString path;
    {
        QInkDoc::Recovery::Copy copy(folder, docName, QDateTime::currentDateTime());
        QInkDoc::Recovery::Info info{docName, original, QInkDoc::Recovery::fingerprint(original), written};
        if (!copy.write(documentWith(strokes), info)) {
            qFatal("cannot write a copy");
        }
        path = copy.path();
    }
    const auto all = QInkDoc::Recovery::leftovers(folder);
    const auto found = std::find_if(all.begin(), all.end(), [&path](const QInkDoc::Recovery::Leftover &one) {
        return one.copyPath == path;
    });
    if (found == all.end()) {
        qFatal("no leftover");
    }
    return *found;
}

// Answers the recovery dialog when it shows, with the button named.
[[nodiscard]] std::unique_ptr<QTimer> answerRecoveryDialog(const QString &buttonName)
{
    return answerModals({clickNamed(buttonName)});
}

// Holds a writer's thread until released, so that work can be queued behind it. A test that fails
// while it holds lets go when it ends, so that the window's thread can stop.
struct Blocker {
    QSemaphore started;
    QSemaphore release;
    QSemaphore done;
    bool blocking = false;
    void block(QInkDoc::Recovery::Writer &writer)
    {
        blocking = true;
        writer.runOnThread([this]() {
            started.release();
            release.acquire();
            done.release();
        });
        started.acquire();
    }
    ~Blocker()
    {
        if (blocking) {
            if (!done.tryAcquire()) {
                release.release();
                done.acquire();
            }
        }
    }
};

size_t elementsInFile(const QString &fileName)
{
    QInkDoc::Document saved;
    return saved.loadQInk(fileName) ? saved.pages.at(0).elements().size() : 0;
}

QByteArray bytesOf(const QString &fileName)
{
    QFile file(fileName);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Gives an open file dialog a name and accepts it.
std::function<void(QWidget *)> chooseFile(const QString &path)
{
    return [path](QWidget *modal) {
        auto *edit = modal->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
        QVERIFY2(edit, modal->metaObject()->className());
        // Not key by key: Qt selects the folders on the way in its list as they are typed and loaded,
        // and would take those for the answer, or complete the name by a file that is there.
        for (auto *view : modal->findChildren<QAbstractItemView *>()) {
            if (view->selectionModel()) {
                view->selectionModel()->clear();
            }
        }
        const QSignalBlocker noCompletion(edit);
        edit->setText(path);
        static_cast<QDialog *>(qobject_cast<QFileDialog *>(modal))->accept();
    };
}

// File › Open file, whose dialogs the test answers.
void openFile(MainWindow &window)
{
    for (QAction *action : window.actions()) {
        if (action->text() == QStringLiteral("&Open File…")) {
            action->trigger();
            return;
        }
    }
    qFatal("no Open file action");
}

// Gives the Save dialog a name and accepts it.
std::function<void(QWidget *)> typeFileName(const QString &path)
{
    return [path](QWidget *modal) {
        auto *edit = modal->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
        QVERIFY2(edit, modal->metaObject()->className());
        QCOMPARE(edit->selectedText(), edit->text()); // the first key replaces all of the name proposed, suffix too
        chooseFile(path)(modal);
    };
}

// A path in dir that no folder can be made at, as a file is there.
QString notAFolder(const QTemporaryDir &dir)
{
    QFile file(dir.filePath(QStringLiteral("file")));
    if (!file.open(QIODevice::WriteOnly)) {
        qFatal("cannot make a file");
    }
    return file.fileName();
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

QList<MainWindow *> otherWindows(const QList<QWidget *> &before)
{
    QList<MainWindow *> windows;
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (auto window = qobject_cast<MainWindow *>(widget); window && !before.contains(widget)) {
            windows << window;
        }
    }
    return windows;
}

}

class TestCommands : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void sidePanelHiddenAndToggled();
    void sidePanelNeverCoversThePages();
    void savedTabShowsItemsNewestFirst();
    void savedItemCopiedPastes();
    void savedItemDeletedAfterAsking();
    void saveToSidePanelKeepsAndShows();
    void sidePanelNeverFloats();
    void savedThumbnailsWaitWhileTheCanvasIsBusy();
    void savedItemDroppedWhileWritingTextLands();
    void failedKeepIsSaidInTheStatusBar();
    void pasteActionTakesElementsFromAnotherQInk();
    void copiedPageIsNoElementsToPaste();
    void cutWithoutASelectionLeavesTheClipboard();
    void pageListShowsEveryPageInOrder();
    void narrowPagesThumbnailIsBounded();
    void pageTooLargeForItsPictureIsWrittenOn();
    void pdfPageTooLargeIsDrawnAtItsPicturesSize();
    void pageListFollowsTheView();
    void thumbnailsDrawnOnlyInSightAndWhenIdle();
    void thumbnailsWaitWhileFingersPanTheCanvas();
    void thumbnailsWaitWhileWritingText();
    void changeWhileBusyStartsNoTimer();
    void shownSelectionStaysInItsThumbnail();
    void thumbnailsFarOutOfSightAreDropped();
    void thumbnailsWaitForAStrokeBegunBeforeTheyWereDue();
    void otherPixelRatioDrawsThumbnailsAgain();
    void tappingAThumbnailJumps();
    void copiedPagePastesWhole();
    void copyPutsQInkElementsOnTheClipboard();
    void pasteTakesElementsFromAnotherQInk();
    void pageFromAnotherQInkPastes();
    void movedPageKeepsItsBuffer();
    void rulerStaysOnItsMovedPage();
    void pageActionsByNumberFinishEditingAndUndo();
    void initTestCase();
    void addElement();
    void insertElement();
    void removeElement();
    void createSelection();
    void releaseSelection_data();
    void releaseSelection();
    void endOfAGestureMerges();
    void changeSelectionProperties();
    void rotatingNothingIsNoUndoStep();
    void addPage();
    void removePage();
    void narrowerPageIsCentred();
    void removedPageIsReplacedInView();
    void documentShownWithoutCopyingItsElements();
    void pagesLieOnADeskWithAShadow_data();
    void pagesLieOnADeskWithAShadow();
    void theDeskIsNotPaintedUnderPages();
    void shadowsLeaveNothingBehind();
    void viewCentredOnThePages();
    void undoingPageChangesResizesCanvas();
    void pageChangesKeepCanvasInPlace();
    void eraserStrokeIsOneUndoStep();
    void eraserSplitsWhileASaveHoldsThePage();
    void eraserErasesStrokeWithoutWidth();
    void pageBufferShowsTheBackground();
    void erasedStrokeShowsTheBackgroundAgain();
    void pageChangedOutOfViewIsDrawnWhenItComesIntoView();
    void eraserThatErasesNothingIsNoUndoStep();
    void eraserReachesAsFarAsItsCursor_data();
    void positionsInTheViewAndOnTheCanvas_data();
    void positionsInTheViewAndOnTheCanvas();
    void canvasIsAsLargeAsTheView();
    void strokeGoesOnWhereThePenIsAsTheViewScrolls();
    void resizedAtTheEndStaysAtTheEnd();
    void scrollBarsComeAndGoAtOnce();
    void clonedWindowShowsTheSamePlace_data();
    void clonedWindowShowsTheSamePlace();
    void textEditorFollowsTheScroll();
    void textEditorEndsWhereTheCanvasDoes();
    void arrowKeysScrollTheirWayInARightToLeftWindow();
    void longDocumentZoomsNoFurtherThanItsLastPageShows();
    void pagesAddedAtTheLargestZoomCanBeReached();
    void farDownALongDocument();
    void shiftPressedDuringADragIsSeen();
    void eraserReachesAsFarAsItsCursor();
    void eraserCutsAGapAsWideAsItsCursor_data();
    void eraserCutsAGapAsWideAsItsCursor();
    void eraserKeepsTheWidthOfWhatItLeaves();
    void eraserTouchesTheInkOfAThickStroke();
    void quickEraserMissesNothingOnItsWay();
    void eraserDoesNotEraseTheWayAZoomMakes();
    void snapToGridSnapsToFiveMillimetres();
    void selectionMovesByTheGrid();
    void changePageSettings();
    void pageSettingsDialogChecksTheSize();
    void pageSettingsTakesOnlyASizeAPageCanHave();
    void pageSettingsKeepsASizeItRounds();
    void pageSettingsColoursTakeTheKeyboard();
    void pageSettingsApplyToAllPages();
    void pageSettingsDialogOffersXournalsPapers();
    void pageSettingsLineColourFollowsThePageColour();
    void pageSettingsKeepCanvasInPlace();
    void rulerShowsAtTheMiddleOfTheView();
    void rulerMeasuresThePage_data();
    void rulerMeasuresThePage();
    void rulerStaysOnItsPageWhenZoomed();
    void rulerIsPaintedOverThePage();
    void rulerShowsOverTheDeskBesideThePage();
    void rulerScrollsWithItsPageLeavingNothingBehind();
    void rulerShowsWhereItLiesAfterTheViewChanges();
    void rulerIsPlacedOncePerZoomStep();
    void rulerGoesWithTheCanvas();
    void rulerFollowsPagesAddedAndRemoved();
    void newDocumentHidesTheRuler();
    void pasteCutDelete();
    void undoAllRestoresDocument();
    void textEditorShowsTextColors();
    void penStopsAtPageEdge_data();
    void penStopsAtPageEdge();
    void penResumesOnReturnToPage();
    void penDownOffPage_data();
    void penDownOffPage();
    void shapesStayOnPage_data();
    void shapesStayOnPage();
    void everyShapeIsOneStrokeOfThePen_data();
    void everyShapeIsOneStrokeOfThePen();
    void shiftDrawsASquare();
    void closedShapesTakeTheFill_data();
    void closedShapesTakeTheFill();
    void polygonTakesTheFillOnlyClosed();
    void polygonClosesOnTheFirstCorner();
    void polygonLeftOpenIsKeptWhenTheToolChanges();
    void polygonLeftOpenIsKeptWhenEditingFinishes();
    void polygonOfOneCornerLeavesNothing();
    void polygonNeedsThreeCornersToClose();
    void polygonShowsBetweenTaps();
    void polygonOnAnotherPageStartsAgain();
    void polygonPendingIsUndoneWhole();
    void squareShapesStaySquareAtThePageEdge_data();
    void squareShapesStaySquareAtThePageEdge();
    void otherPagesStayVisibleWhileDrawing();
    void pagesFillTheirPlace();
    void shapePreviewFollowsThePen();
    void filledShapePreviewLeavesNoFillBehind();
    void drawingIsSmoothWhileItIsDrawn_data();
    void drawingIsSmoothWhileItIsDrawn();
    void dragTheSelection();
    void turnedSelectionKeepsItsBox();
    void textGoesOnThePageItWasStartedOn();
    void textIsOneUndoStep();
    void wordStillComposedGoesOnThePage();
    void blankTextIsNotAdded_data();
    void blankTextIsNotAdded();
    void textEditedToBlankIsRemoved();
    void textOpenedAndClosedIsUnchanged_data();
    void textOpenedAndClosedIsUnchanged();
    void editedTextStaysInItsPlace();
    void cutRedoneAfterACopiedPagePastesNoElements();
    void pageSettingsUnchangedAreNoUndoStep();
    void editsMarkTheDocumentModified_data();
    void editsMarkTheDocumentModified();
    void undoingToTheSavedStateIsUnmodified();
    void windowShowsUnsavedChanges();
    void pageChangesEndTextEditing_data();
    void pageChangesEndTextEditing();
    void removingThePageOfTheSelection();
    void savingEndsTextEditing();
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
    void pasteWithNothingOnTheClipboard();
    void pasteActionsTellWhatTheyPaste();
    void statusTipsAreTranslated();
    void dialogItsAnswerLeavesOpenIsClosed();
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
    void discardThenCancelKeepsTheCopy();
    void closingTheOfferKeepsTheCopy();
    void mojFileIsOfferedItsCopy();
    void writerStopsWhenTheWindowCloses();
    void focusLossWritesACopy();
    void leavingInMidStrokeWritesACopy();
    void hidingWritesTheStrokeUnderWay();
    void windowDeletedInMidStroke();
    void saveAsNamesTheNewFile();
    void backgroundSaveMarksSavedOnceWritten();
    void changesDuringSaveStayUnsaved();
    void failedBackgroundSaveStaysUnsaved();
    void saveOfADocumentGoneTouchesNothing();
    void saveShowsSavingUntilWritten();
    void newerFileOpensWithTheWarning_data();
    void newerFileOpensWithTheWarning();
    void newerFileIsNotSavedOver();
    void restoredCopyOfANewerFileIsNotSavedOver();
    void fileForANewerVersionSaysSo();
    void unreadablePicturesAreSaid_data();
    void unreadablePicturesAreSaid();
    void aPdfFromElsewhereIsAskedAbout();
    void repairedFileIsSaidAndNotSavedOver();
    void repairedImportIsSaid();
    void pdfOfTooLargeAPageIsRefused();
    void slowStopIsSaid();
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
    void discardOnNewMovesTheCopy();
    void cloneWindowWritesACopy();
    void closeDoesNotWaitForACopy();
    void offerLaterKeepsLeftovers();
    void offerSkipsACopyRestoredMeanwhile();
    void offeredCopyIsClaimed();
    void offerDiscardAllMovesThem();
    void restoreCancelledAtStartIsNotUnreadable();
    void restoreCancelledOnOpeningOpensNothing();
    void dropWaitsForTextEditing();
    void backgroundOpenReadsOffTheMainThread();
    void backgroundOpenWithoutMemoryGivesUp();
    void backgroundOpenAsksOnTheMainThread();
    void backgroundOpenCancels();
    void backgroundExportFinishedCountsOverCancel();
    void backgroundOpenShowsProgressOnlyWhenSlow();
    void backgroundOpenShowsProgressBeforeAskingAPassword();
    void backgroundOpenShowsProgressLongEnoughToRead();
    void backgroundOpenStaysHiddenAfterCancel();
    void droppedPhotoLiesUpright();
    void droppedPictureSnapsToTheGrid();
    void dropOfNoPictureChangesNothing();
    void tooLargePictureIsMadeSmallerAndSaysSo();
    void cloneOfWindowWritingText();
    void quickMenuIsPopupAtPen_data();
    void quickMenuIsPopupAtPen();
    void quickMenuIsWholeOnTheScreen_data();
    void quickMenuIsWholeOnTheScreen();
    void aboutNamesWhoseWorkItIs();
    void windowClosesWithQuickMenuOpen();
    void widgetLivesInItsScrollArea();
    void clipboardIsSharedBetweenWindows();
    void cloneShowsTheSameDocument();
    void cloneWithContentIsUnsaved();
    void rendererKeepsBuffersForPagesInView();
    void rendererRedrawsDirtyRegions();
    void regionsDrawnAgainLeaveNoSeams_data();
    void regionsDrawnAgainLeaveNoSeams();
    void rendererLeavesPagesOutOfViewAlone();
    void windowCloses();
    void windowClosesWithUndoHistory();
    void windowOpensFilesByExtension_data();
    void windowOpensFilesByExtension();
    void windowShowsTheFileItOpened();
    void windowKeepsItsDocumentWhenOpeningFails();
    void openFailureNamesTheFileAndWhy_data();
    void openFailureNamesTheFileAndWhy();
    void fileThatDoesNotOpenIsToldInTheWindow();
    void filesGivenAtStartEachGetAWindow();
    void namesInDialogsArePlainText();
    void titleShowsAFileNameWithThePlaceholder();
    void titleMarkFollowsTextBeingTyped();
    void savingAMojFileAsksForAQInkName();
    void saveWritesTheFileThatWasNamed_data();
    void saveWritesTheFileThatWasNamed();
    void addingTheSuffixAsksBeforeReplacing();
    void anUpperCaseSuffixIsKept();
    void saveAsksWhenTheFileChanged_data();
    void saveAsksWhenTheFileChanged();
    void saveDoesNotAskWithoutAReason();
    void theOtherWindowsSaveIsNotReplacedSilently();
    void anOpenFileRaisesItsWindow();
    void aRestoredImportHasNoFile();
    void xoppLossMessageListsEveryLoss();
    void toolbarsKeepTheirPlace();
    void toolbarActionFollowsTheToolbars();
    void penCursorChosenIsKept();
    void pagePositionsWithMixedPageSizes();
    void textEditorMatchesThePage_data();
    void textEditorMatchesThePage();
    void openPdfMakesAnUnsavedDocument();
    void openPdfAsksForThePassword();
    void cancelWhileOpeningLeavesTheWindowAsItWas();
    void passwordAskedOnMainThreadWhileOpening();
    void closingWhileOpeningCancels();
    void exitDoesNotWaitForACopy();
    void saveOnExitShowsProgress();
    void quickFileShowsNoProgress();
    void textReadOnTheThreadShowsTheSame();
    void inputIgnoredWhileOpening();
    void inputToOtherWindowsIgnoredWhileOpening();
    void secondOpenWhileOpeningIsRefused();
    void exportPdfShowsProgressAndCancels();
    void exportWhileEditingIsRefused();
    void exportXournalppShowsProgressAndCancels();
    void openFromSystemWaitsForAnOpening();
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
    void exportNameOfAnOpenedPdf();
    void exportNameOfASavedDocument();
    void exportWritesTheFile();
    void failedExportIsTold();
    void xoppOnAProtectedPdfAsksThePassword();
    // Very large documents (SizeLimit).
    void cleanup();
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
    // Last: it asks the application to quit, which ends every event loop until its own has run.
    void backgroundOpenEndsWhenTheAppQuits();
};

void TestCommands::addElement()
{
    Canvas canvas;
    const QByteArray before = snapshot(canvas.document());
    const size_t count = canvas.page().elements().size();

    canvas.stack().push(new AddElementCommand(&canvas.widget->editor(), 0, strokeAt(300, 300)));
    QCOMPARE(canvas.page().elements().size(), count + 1);
    QCOMPARE(dynamic_cast<const Stroke *>(canvas.page().elements().back().get())->points.first(), QPointF(300, 300));
    const QByteArray after = snapshot(canvas.document());

    canvas.stack().undo();
    QCOMPARE(snapshot(canvas.document()), before);
    canvas.stack().redo();
    QCOMPARE(snapshot(canvas.document()), after);
    QCOMPARE(canvas.stack().undoText(), QStringLiteral("Add Element"));
}

void TestCommands::insertElement()
{
    Canvas canvas;
    const QByteArray before = snapshot(canvas.document());

    canvas.stack().push(new AddElementCommand(&canvas.widget->editor(), 0, strokeAt(300, 300), false, 2));
    QCOMPARE(dynamic_cast<const Stroke *>(canvas.page().elements().at(2).get())->points.first(), QPointF(300, 300));

    canvas.stack().undo();
    QCOMPARE(snapshot(canvas.document()), before);
}

void TestCommands::removeElement()
{
    Canvas canvas;
    const QByteArray before = snapshot(canvas.document());
    const size_t count = canvas.page().elements().size();

    const QRectF removedRect = canvas.page().elements().at(3)->boundingRect();
    const QRectF nextRect = canvas.page().elements().at(4)->boundingRect();

    canvas.stack().push(new RemoveElementCommand(&canvas.widget->editor(), 0, 3));
    QCOMPARE(canvas.page().elements().size(), count - 1);
    QCOMPARE(canvas.page().elements().at(3)->boundingRect(), nextRect);
    QVERIFY(removedRect != nextRect);

    canvas.stack().undo();
    QCOMPARE(snapshot(canvas.document()), before);
}

void TestCommands::createSelection()
{
    Canvas canvas{QString()};
    canvas.page().appendElement(strokeAt(10, 10)); // 0: selected
    canvas.page().appendElement(strokeAt(300, 300)); // 1: not selected
    canvas.page().appendElement(strokeAt(20, 30)); // 2: selected
    const QByteArray before = snapshot(canvas.document());

    canvas.select(QRectF(0, 0, 100, 100));
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QCOMPARE(canvas.page().elements().size(), size_t(1));
    QCOMPARE(canvas.widget->editor().selection().elements().size(), size_t(2));
    // The selection keeps the page order and is wrapped by the elements' bounding box.
    QCOMPARE(dynamic_cast<const Stroke *>(canvas.widget->editor().selection().elements().at(0).get())->points.first(), QPointF(10, 10));
    QCOMPARE(dynamic_cast<const Stroke *>(canvas.widget->editor().selection().elements().at(1).get())->points.first(), QPointF(20, 30));
    QCOMPARE(canvas.widget->editor().selection().boundingRect(), QRectF(10, 10, 20, 25).adjusted(-1.41, -1.41, 1.41, 1.41));
    const QByteArray selected = snapshot(canvas.document());

    canvas.stack().undo();
    QCOMPARE(canvas.widget->currentState(), State::IDLE);
    QCOMPARE(snapshot(canvas.document()), before);

    canvas.stack().redo();
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QCOMPARE(snapshot(canvas.document()), selected);
}

void TestCommands::releaseSelection_data()
{
    QTest::addColumn<bool>("toTheBack");
    QTest::newRow("to the front") << false;
    QTest::newRow("to the back") << true;
}

void TestCommands::releaseSelection()
{
    // Releasing puts the selected elements back on top of the page, or below
    // everything else when sent to the back.
    QFETCH(bool, toTheBack);

    Canvas canvas{QString()};
    canvas.page().appendElement(strokeAt(10, 10));
    canvas.page().appendElement(strokeAt(300, 300));
    canvas.page().appendElement(strokeAt(20, 30));
    canvas.select(QRectF(0, 0, 100, 100));
    const QByteArray selected = snapshot(canvas.document());

    canvas.stack().push(new ReleaseSelectionCommand(&canvas.widget->editor(), 0, toTheBack));
    QCOMPARE(canvas.widget->currentState(), State::IDLE);
    QList<qreal> xs;
    for (const auto &element : canvas.page().elements()) {
        xs.append(dynamic_cast<const Stroke *>(element.get())->points.first().x());
    }
    QCOMPARE(xs, toTheBack ? QList<qreal>({10, 20, 300}) : QList<qreal>({300, 10, 20}));

    canvas.stack().undo();
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QCOMPARE(snapshot(canvas.document()), selected);
    QCOMPARE(canvas.widget->editor().selection().elements().size(), size_t(2));
}

void TestCommands::endOfAGestureMerges()
{
    Canvas canvas{QString()};
    canvas.page().appendElement(strokeAt(10, 10));
    canvas.select(QRectF(0, 0, 100, 100));
    const QByteArray original = snapshot(canvas.widget->editor().selection());
    const int depth = canvas.stack().count();

    // What ends a gesture merges with it into one undo step.
    canvas.stack().push(new TransformSelectionCommand(&canvas.widget->editor(), 0, QTransform::fromTranslate(5, 0)));
    canvas.stack().push(
        new TransformSelectionCommand(&canvas.widget->editor(), 0, QTransform::fromTranslate(0, 7), TransformSelectionCommand::Part::EndOfGesture));
    QCOMPARE(canvas.stack().count(), depth + 1);
    const auto stroke = [&canvas]() {
        return dynamic_cast<const Stroke *>(canvas.widget->editor().selection().elements().at(0).get());
    };
    QCOMPARE(stroke()->points.first(), QPointF(15, 17));
    const QByteArray moved = snapshot(canvas.widget->editor().selection());

    canvas.stack().undo();
    QCOMPARE(snapshot(canvas.widget->editor().selection()), original);
    canvas.stack().redo();
    QCOMPARE(snapshot(canvas.widget->editor().selection()), moved);
}

void TestCommands::changeSelectionProperties()
{
    Canvas canvas{QString()};
    canvas.page().appendElement(strokeAt(10, 10));
    QInkDoc::Text text;
    text.m_text = QStringLiteral("Hi");
    text.m_color = QInkDoc::black;
    text.m_font = QFont(QStringLiteral("Sans Serif"), 12);
    text.m_transform = QTransform::fromTranslate(30, 30);
    canvas.page().appendElement(text.clone());
    canvas.select(QRectF(0, 0, 100, 100));
    QCOMPARE(canvas.widget->editor().selection().elements().size(), size_t(2));
    const QByteArray original = snapshot(canvas.widget->editor().selection());

    const QFont font(QStringLiteral("Serif"), 20);
    canvas.stack().push(new ChangeColorOfSelectionCommand(&canvas.widget->editor(), QInkDoc::red));
    canvas.stack().push(new ChangePatternOfSelectionCommand(&canvas.widget->editor(), QInkDoc::dashLinePattern));
    canvas.stack().push(new ChangePenWidthOfSelectionCommand(&canvas.widget->editor(), 4.0));
    canvas.stack().push(new ChangeFontOfSelectionCommand(&canvas.widget->editor(), font));

    auto stroke = dynamic_cast<const Stroke *>(canvas.widget->editor().selection().elements().at(0).get());
    QCOMPARE(stroke->color, QInkDoc::red);
    QCOMPARE(stroke->pattern, QInkDoc::dashLinePattern);
    QCOMPARE(stroke->penWidth, 4.0);
    auto changedText = dynamic_cast<const QInkDoc::Text *>(canvas.widget->editor().selection().elements().at(1).get());
    QCOMPARE(changedText->m_color, QInkDoc::red);
    QCOMPARE(changedText->m_font, font);
    const QByteArray changed = snapshot(canvas.widget->editor().selection());

    for (int i = 0; i < 4; ++i) {
        canvas.stack().undo();
    }
    QCOMPARE(snapshot(canvas.widget->editor().selection()), original);
    for (int i = 0; i < 4; ++i) {
        canvas.stack().redo();
    }
    QCOMPARE(snapshot(canvas.widget->editor().selection()), changed);
}

// Rotating without a selection does nothing, not even an undo step.
void TestCommands::rotatingNothingIsNoUndoStep()
{
    Canvas canvas;
    const int count = canvas.stack().count();
    canvas.widget->rotateSelection(30);
    QCOMPARE(canvas.stack().count(), count);
}

void TestCommands::addPage()
{
    // A new page copies the size and background of the page before it (or of the
    // first page when added at the front), and gets a page buffer of its own.
    Canvas canvas;
    canvas.page().setWidth(400);
    canvas.page().setBackgroundColor(QInkDoc::yellow);
    canvas.widget->updateAllPageBuffers(true);
    QCOMPARE(canvas.widget->pageBuffers().size(), size_t(1));
    const QByteArray before = snapshot(canvas.document());

    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 0));
    QCOMPARE(canvas.document().pages.size(), size_t(3));
    QCOMPARE(canvas.widget->pageBuffers().size(), size_t(3));
    for (size_t pageNum : {size_t(0), size_t(2)}) {
        QCOMPARE(canvas.page(pageNum).width(), 400.0);
        QCOMPARE(canvas.page(pageNum).height(), 842.0);
        QCOMPARE(canvas.page(pageNum).backgroundColor(), QInkDoc::yellow);
        QVERIFY(canvas.page(pageNum).elements().empty());
    }
    QVERIFY(!canvas.page(1).elements().empty());

    canvas.stack().undo();
    canvas.stack().undo();
    QCOMPARE(canvas.widget->pageBuffers().size(), size_t(1));
    QCOMPARE(snapshot(canvas.document()), before);
}

void TestCommands::removePage()
{
    Canvas canvas;
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    canvas.page(1).appendElement(strokeAt(1, 2));
    const QByteArray before = snapshot(canvas.document());

    canvas.stack().push(new RemovePageCommand(&canvas.widget->editor(), 0));
    QCOMPARE(canvas.document().pages.size(), size_t(1));
    QCOMPARE(canvas.widget->pageBuffers().size(), size_t(1));
    // The page left is the former second page.
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.page(0).elements().at(0)->boundingRect(), strokeAt(1, 2)->boundingRect());

    canvas.stack().undo();
    QCOMPARE(canvas.widget->pageBuffers().size(), size_t(2));
    QCOMPARE(snapshot(canvas.document()), before);
}

void TestCommands::narrowerPageIsCentred()
{
    // A page 300 wide above an A4 page (595 wide) lies in the middle of the canvas, 147 from its
    // left: painted there, and drawn on there, while the pen is down and after.
    Canvas canvas{QString()};
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    canvas.page(0).setWidth(300);
    canvas.page(0).setBackgroundColor(QInkDoc::yellow);
    canvas.widget->zoomTo(1.0);
    canvas.widget->updateAllPageBuffers(true);

    const auto paintedOnlyOnThePage = [&canvas] {
        const CanvasPicture image = pictureOfAll(*canvas.widget);
        const auto at = [&image](qreal x) {
            return image.pixelColor((QPointF(x, 300) * image.devicePixelRatio()).toPoint()); // the image has device pixels
        };
        return at(140) != QInkDoc::yellow && at(150) == QInkDoc::yellow && at(445) == QInkDoc::yellow && at(450) != QInkDoc::yellow;
    };
    QVERIFY(paintedOnlyOnThePage());

    QTest::mousePress(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(200, 100)).toPoint());
    QTest::mouseMove(canvas.widget, onWidget(*canvas.widget, QPoint(225, 100)).toPoint());
    QTest::mouseMove(canvas.widget, onWidget(*canvas.widget, QPoint(250, 100)).toPoint());
    QCOMPARE(canvas.widget->currentState(), State::DRAWING);
    QVERIFY(paintedOnlyOnThePage());
    QTest::mouseRelease(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(250, 100)).toPoint());

    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    const QRectF drawn = canvas.page(0).elements().at(0)->boundingRect();
    QVERIFY2(qAbs(drawn.center().x() - 78.0) < 2.0, qPrintable(QString::number(drawn.center().x()))); // (200 + 250) / 2 - 147
}

// A document handed to the canvas is taken as it is: its elements are not copied, which for a
// document of a million strokes took most of a second after opening it.
void TestCommands::documentShownWithoutCopyingItsElements()
{
    Canvas canvas{QString()};
    QInkDoc::Document document;
    document.pages.edit(0).appendElement(strokeAt(10, 10));
    const QInkDoc::Element *read = document.pages.at(0).elements().at(0).get();
    canvas.widget->setDocument(std::move(document));
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.page(0).elements().at(0).get(), read);
}

void TestCommands::removedPageIsReplacedInView()
{
    // Removing the page in view shows the next page in its place right away. That page was
    // off-screen before, so it had no page buffer drawn yet.
    Canvas canvas{QString()};
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    canvas.widget->zoomTo(1.0); // page 0 is 842 high, so the 600 high view shows only page 0
    canvas.page(1).setBackgroundColor(QInkDoc::yellow);
    canvas.widget->updateAllPageBuffers(true);

    canvas.widget->pageRemove();
    QCOMPARE(canvas.document().pages.size(), size_t(1));
    QCOMPARE(canvas.page(0).backgroundColor(), QInkDoc::yellow);
    const CanvasPicture image = pictureOfAll(*canvas.widget);
    QCOMPARE(image.pixelColor(300, 300), QInkDoc::yellow);

    // The same when undoing an added page brings the next page into view.
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 0));
    canvas.page(0).setBackgroundColor(QInkDoc::white);
    canvas.widget->updateAllPageBuffers(true); // as after scrolling: the hidden yellow page loses its buffer
    QCOMPARE(pictureOfAll(*canvas.widget).pixelColor(300, 300), QInkDoc::white);
    canvas.stack().undo();
    QCOMPARE(pictureOfAll(*canvas.widget).pixelColor(300, 300), QInkDoc::yellow);
}

void TestCommands::undoingPageChangesResizesCanvas()
{
    // Undo and redo (Ctrl+Z, Ctrl+Y) of adding or removing a page resize the canvas like the page
    // buttons do, so there is no empty space below the last page and no page is cut off.
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    const int onePage = canvas.widget->canvasRect().height();

    canvas.widget->pageAddEnd();
    const int twoPages = canvas.widget->canvasRect().height();
    QVERIFY(twoPages > onePage);

    canvas.widget->undo();
    QCOMPARE(canvas.widget->canvasRect().height(), onePage);
    canvas.widget->redo();
    QCOMPARE(canvas.widget->canvasRect().height(), twoPages);

    canvas.widget->pageRemove();
    QCOMPARE(canvas.widget->canvasRect().height(), onePage);
    canvas.widget->undo();
    QCOMPARE(canvas.widget->canvasRect().height(), twoPages);
    canvas.widget->redo();
    QCOMPARE(canvas.widget->canvasRect().height(), onePage);
}

void TestCommands::pageChangesKeepCanvasInPlace()
{
    // Adding or removing a page, and undoing or redoing that, keeps the pages centered in the view
    // (MainWindow centers them horizontally) and keeps the view where it was scrolled to.
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0); // pages are 595 wide, narrower than the 800 wide view
    canvas.widget->pageAddEnd();
    canvas.area.verticalScrollBar()->setValue(300);
    const int centered = canvas.widget->canvasRect().x();
    QVERIFY(centered > 0);

    const auto check = [&](const char *step) {
        QVERIFY2(canvas.widget->canvasRect().x() == centered,
                 qPrintable(QStringLiteral("%1: x is %2, not %3").arg(QLatin1String(step)).arg(canvas.widget->canvasRect().x()).arg(centered)));
        QVERIFY2(canvas.area.verticalScrollBar()->value() == 300, step);
        QVERIFY2(canvas.widget->canvasRect().y() == -300,
                 qPrintable(QStringLiteral("%1: y is %2, scrolled to %3")
                                .arg(QLatin1String(step))
                                .arg(canvas.widget->canvasRect().y())
                                .arg(canvas.area.verticalScrollBar()->value())));
    };
    canvas.widget->pageAddEnd();
    check("add");
    canvas.widget->undo();
    check("undo add");
    canvas.widget->redo();
    check("redo add");
    canvas.widget->pageRemove();
    check("remove");
    canvas.widget->undo();
    check("undo remove");
}

namespace
{

// The colour of a page buffer at a page position, at zoom 1.
QColor bufferAt(Canvas &canvas, QPointF pos)
{
    const QImage image = canvas.widget->pageBuffers().at(0).toImage();
    return image.pixelColor((pos * image.devicePixelRatio()).toPoint());
}

bool greyish(QColor color)
{
    return std::abs(color.red() - 0xbd) < 30 && std::abs(color.green() - 0xbd) < 30 && std::abs(color.blue() - 0xbd) < 30;
}

}

// The page's paper is drawn into its buffer, under the ink.
void TestCommands::pageBufferShowsTheBackground()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.page(0).setBackground(QInkDoc::PageBackground::fromXournal(u"graph", u"lw=2"));
    canvas.widget->updateAllPageBuffers(true);
    QVERIFY(greyish(bufferAt(canvas, {4 * 14.17, 100})));
    QCOMPARE(bufferAt(canvas, {4.5 * 14.17, 7.5 * 14.17}), QColor(Qt::white));
}

// Erasing a stroke draws the paper under it again.
void TestCommands::erasedStrokeShowsTheBackgroundAgain()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.page(0).setBackground(QInkDoc::PageBackground::fromXournal(u"graph", u"lw=2"));
    canvas.widget->updateAllPageBuffers(true);
    const QPointF onLine(4 * 14.17, 7.5 * 14.17);
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    canvas.draw({onLine - QPointF(20, 0), onLine + QPointF(20, 0)});
    QVERIFY(!greyish(bufferAt(canvas, onLine)));

    canvas.widget->setCurrentTool(Widget::Tool::STROKE_ERASER);
    canvas.draw({onLine - QPointF(0, 10), onLine, onLine + QPointF(0, 10)});
    QVERIFY(canvas.page(0).elements().empty());
    QTRY_VERIFY(greyish(bufferAt(canvas, onLine))); // when the page is drawn again where it changed
}

// A page changed out of view, as by Apply to all pages, is drawn when it comes into view, not
// before: each page drawn costs time and memory, the more so on a paper of many lines.
void TestCommands::pageChangedOutOfViewIsDrawnWhenItComesIntoView()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    for (int i = 0; i < 4; ++i) {
        canvas.widget->pageAddEnd();
    }
    canvas.area.verticalScrollBar()->setValue(0);
    canvas.widget->updateAllPageBuffers();
    QVERIFY(canvas.widget->pageBuffers().at(4).isNull());

    canvas.stack().push(
        new ChangePageSettingsCommand(&canvas.widget->editor(), 4, QSizeF(595, 842), Qt::white, QInkDoc::PageBackground::fromXournal(u"graph", u"lw=2")));
    QVERIFY(canvas.widget->pageBuffers().at(4).isNull());

    canvas.area.verticalScrollBar()->setValue(canvas.area.verticalScrollBar()->maximum());
    canvas.widget->updateAllPageBuffers();
    const QImage image = canvas.widget->pageBuffers().at(4).toImage();
    QVERIFY(!image.isNull());
    QVERIFY(greyish(image.pixelColor((QPointF(4 * 14.17, 100) * image.devicePixelRatio()).toPoint())));
}

void TestCommands::eraserErasesStrokeWithoutWidth()
{
    // A straight stroke with no width has a box with no height, and is still erased.
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.draw({{100, 100}, {200, 100}});
    QVERIFY(canvas.page(0).changePenWidth(0, 0.0));
    QCOMPARE(canvas.page(0).elementBounds(0).height(), 0.0);

    canvas.widget->setCurrentTool(Widget::Tool::STROKE_ERASER);
    canvas.draw({{150, 90}, {150, 100}, {150, 110}});
    QVERIFY(canvas.page(0).elements().empty());
}

// The eraser splits a stroke on a page a save or recovery copy still holds (shares) as on any
// other: the page is copied once, and the copy keeps the page as it was.
void TestCommands::eraserSplitsWhileASaveHoldsThePage()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.draw({{100, 100}, {300, 100}});
    canvas.draw({{100, 300}, {300, 300}});
    QCOMPARE(canvas.document().pages.at(0).elements().size(), size_t(2));
    const QInkDoc::Document held = canvas.widget->snapshot();
    canvas.widget->setCurrentTool(Widget::Tool::ERASER);
    QList<QPointF> path;
    for (int y = 60; y <= 140; y += 2) {
        path.append(QPointF(200, y));
    }
    canvas.draw(path);
    QCOMPARE(canvas.document().pages.at(0).elements().size(), size_t(3));
    QCOMPARE(held.pages.at(0).elements().size(), size_t(2));
}

void TestCommands::eraserStrokeIsOneUndoStep()
{
    // Everything one eraser stroke removes is undone in one step. Letting go of the pen closes
    // that undo group, and only when the eraser opened one: after a pen stroke there is none.
    QTest::failOnWarning(QRegularExpression(QStringLiteral("endMacro")));
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.draw({{100, 100}, {200, 100}});
    canvas.draw({{100, 200}, {200, 200}});
    QCOMPARE(canvas.page(0).elements().size(), size_t(2));
    const int depth = canvas.stack().count();

    canvas.widget->setCurrentTool(Widget::Tool::STROKE_ERASER);
    canvas.draw({{150, 100}, {150, 200}});
    QVERIFY(canvas.page(0).elements().empty());
    QCOMPARE(canvas.stack().count(), depth + 1);
    canvas.stack().undo();
    QCOMPARE(canvas.page(0).elements().size(), size_t(2));
}

// An eraser stroke that erases nothing leaves the undo history as it was: no empty step, and what
// can be redone still can.
void TestCommands::eraserThatErasesNothingIsNoUndoStep()
{
    QTest::failOnWarning(QRegularExpression(QStringLiteral("endMacro")));
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.draw({{100, 100}, {200, 150}});
    canvas.stack().undo();
    QVERIFY(canvas.stack().canRedo());
    const int count = canvas.stack().count();

    for (Widget::Tool eraser : {Widget::Tool::ERASER, Widget::Tool::STROKE_ERASER}) {
        canvas.widget->setCurrentTool(eraser);
        canvas.draw({{400, 500}, {420, 520}});
        QCOMPARE(canvas.stack().count(), count);
        QVERIFY(canvas.stack().canRedo());
    }
    canvas.stack().redo();
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
}

namespace
{

QInkDoc::Document tallPages(int count)
{
    QInkDoc::Document document;
    document.pages.clear();
    for (int i = 0; i < count; ++i) {
        QInkDoc::Page page;
        page.setWidth(100);
        page.setHeight(QInkDoc::Page::MaxSide);
        document.pages.push_back(page);
    }
    return document;
}

}

void TestCommands::longDocumentZoomsNoFurtherThanItsLastPageShows()
{
    // A canvas can be CanvasPlace::MaxSide pixels high, half of what an int holds: taller, its last
    // pages could not be reached. The zoom stops before, and says so.
    Canvas canvas{QString()};
    canvas.widget->setDocument(tallPages(13000)); // 187,200,000 points
    canvas.widget->zoomTo(5.0);
    QCOMPARE(canvas.widget->zoom(), 5.0);
    QCOMPARE(canvas.widget->statusText(), QString());
    canvas.widget->zoomTo(8.0);
    QVERIFY(canvas.widget->zoom() > 5.7);
    QVERIFY(canvas.widget->canvasRect().height() < QInkDoc::CanvasPlace::MaxSide); // not cut
    QVERIFY(canvas.widget->canvasRect().height() > QInkDoc::CanvasPlace::MaxSide * 0.999);
    QVERIFY(canvas.widget->statusText().contains(QStringLiteral("too long")));
    canvas.widget->pageLast();
    QCOMPARE(canvas.widget->currentPage(), size_t(12999));
    const qreal largest = canvas.widget->zoom();
    canvas.widget->zoomIn();
    QCOMPARE(canvas.widget->zoom(), largest);
    QVERIFY(!canvas.widget->statusText().isEmpty());
    canvas.widget->zoomOut();
    QVERIFY(canvas.widget->zoom() < largest);
    QCOMPARE(canvas.widget->statusText(), QString());
    // A short document zooms as far as ever.
    canvas.widget->setDocument(QInkDoc::Document());
    canvas.widget->zoomTo(20.0);
    QCOMPARE(canvas.widget->zoom(), MAX_ZOOM);
    QCOMPARE(canvas.widget->statusText(), QString());
}

void TestCommands::pagesAddedAtTheLargestZoomCanBeReached()
{
    Canvas canvas{QString()};
    canvas.widget->setDocument(tallPages(8000));
    canvas.widget->zoomTo(10.0);
    const qreal before = canvas.widget->zoom();
    canvas.widget->pageLast();
    for (int i = 0; i < 5; ++i) {
        canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), canvas.document().pages.size()));
        const size_t added = canvas.document().pages.size() - 1;
        canvas.stack().push(new ChangePageSettingsCommand(&canvas.widget->editor(),
                                                          static_cast<int>(added),
                                                          QSizeF(100, QInkDoc::Page::MaxSide),
                                                          Qt::white,
                                                          QInkDoc::PageBackground()));
    }
    QVERIFY(canvas.widget->zoom() < before);
    QVERIFY(canvas.widget->canvasRect().height() < QInkDoc::CanvasPlace::MaxSide);
    canvas.widget->pageLast();
    QCOMPARE(canvas.widget->currentPage(), size_t(8004));
}

void TestCommands::shiftPressedDuringADragIsSeen()
{
    // And let go again: the shape follows at the next move.
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.widget->setCurrentTool(Widget::Tool::RECT);
    const auto drag = [&](bool shiftAtTheEnd) {
        canvas.pen(QEvent::MouseButtonPress, {100, 100});
        canvas.pen(QEvent::MouseMove, {150, 200});
        QTest::keyPress(canvas.widget, Qt::Key_Shift, Qt::ShiftModifier);
        canvas.pen(QEvent::MouseMove, {160, 220});
        if (!shiftAtTheEnd) {
            QTest::keyRelease(canvas.widget, Qt::Key_Shift);
        }
        canvas.pen(QEvent::MouseMove, {170, 230});
        canvas.pen(QEvent::MouseButtonRelease, {170, 230});
        if (shiftAtTheEnd) {
            QTest::keyRelease(canvas.widget, Qt::Key_Shift);
        }
        return canvas.stroke(0, canvas.page().elements().size() - 1)->points.boundingRect().size();
    };
    QCOMPARE(drag(true), QSizeF(130, 130));
    QCOMPARE(drag(false), QSizeF(70, 130));

    // At once, not only as the pen lifts: the eraser takes the next stroke whole.
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    canvas.draw({{300, 300}, {400, 300}});
    const size_t count = canvas.page().elements().size();
    canvas.widget->setCurrentTool(Widget::Tool::ERASER);
    canvas.pen(QEvent::MouseButtonPress, {350, 250});
    QTest::keyPress(canvas.widget, Qt::Key_Shift, Qt::ShiftModifier);
    canvas.pen(QEvent::MouseMove, {350, 300});
    QTest::keyRelease(canvas.widget, Qt::Key_Shift);
    canvas.pen(QEvent::MouseButtonRelease, {350, 300});
    QCOMPARE(canvas.page().elements().size(), count - 1);
}

void TestCommands::eraserReachesAsFarAsItsCursor_data()
{
    QTest::addColumn<qreal>("zoom");
    for (const int percent : {25, 50, 100, 200, 400, 1000}) {
        QTest::addRow("%d%%", percent) << percent / 100.0;
    }
}

void TestCommands::eraserReachesAsFarAsItsCursor()
{
    // Its cursor is a square of 10 pixels at every zoom and display scale: a line within it is
    // erased, and one beyond it is not.
    QFETCH(qreal, zoom);
    Canvas canvas{QString()};
    canvas.widget->zoomTo(zoom);
    canvas.widget->setPenWidth(0.1); // next to nothing, for the middle of the line to count
    for (const auto &[tool, distance, erased] : {std::tuple{Widget::Tool::STROKE_ERASER, 4.0, true},
                                                 std::tuple{Widget::Tool::STROKE_ERASER, 6.5, false},
                                                 std::tuple{Widget::Tool::ERASER, 4.0, true},
                                                 std::tuple{Widget::Tool::ERASER, 6.5, false}}) {
        canvas.widget->setCurrentTool(Widget::Tool::PEN);
        canvas.draw({{20, 60}, {120, 60}});
        const int steps = canvas.stack().count();
        canvas.widget->setCurrentTool(tool);
        canvas.draw({{70, 60 + distance}});
        QCOMPARE(canvas.stack().count(), erased ? steps + 1 : steps);
        while (canvas.stack().canUndo()) {
            canvas.stack().undo();
        }
        QVERIFY(canvas.page().elements().empty());
    }
}

void TestCommands::eraserCutsAGapAsWideAsItsCursor_data()
{
    QTest::addColumn<qreal>("zoom");
    QTest::newRow("50%") << 0.5;
    QTest::newRow("100%") << 1.0;
    QTest::newRow("400%") << 4.0;
}

void TestCommands::eraserCutsAGapAsWideAsItsCursor()
{
    // Between the round ends of what is left, whatever the width of the pen.
    QFETCH(qreal, zoom);
    Canvas canvas{QString()};
    canvas.widget->zoomTo(zoom);
    for (const qreal width : {0.5, 4.0}) {
        canvas.widget->setPenWidth(width);
        canvas.widget->setCurrentTool(Widget::Tool::PEN);
        canvas.draw({{20, 60}, {120, 60}});
        canvas.widget->setCurrentTool(Widget::Tool::ERASER);
        canvas.draw({{70, 60}});
        QCOMPARE(canvas.page().elements().size(), size_t(2));
        const qreal left = canvas.stroke(0, 0)->points.boundingRect().right();
        const qreal right = canvas.stroke(0, 1)->points.boundingRect().left();
        const qreal gap = (right - left - width) * zoom;
        QVERIFY2(qAbs(gap - 10.0) < 0.01, qPrintable(QString::number(gap)));
        canvas.stack().undo();
        canvas.stack().undo();
        QVERIFY(canvas.page().elements().empty());
    }
}

void TestCommands::eraserKeepsTheWidthOfWhatItLeaves()
{
    // A segment is as wide as the mean of its ends' pressures: both parts of one that is cut stay
    // as wide as it was.
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.draw({{100, 100}, {300, 100}});
    QInkDoc::Stroke stroke = *canvas.stroke(0, 0);
    stroke.points = {QPointF(100, 100), QPointF(300, 100)};
    stroke.pressures = {0.2, 1.0};
    QInkDoc::Page &page = canvas.document().pages.edit(0);
    page.removeElementAt(0);
    page.appendElement(stroke.clone());

    canvas.widget->setCurrentTool(Widget::Tool::ERASER);
    canvas.draw({{200, 100}});
    QCOMPARE(canvas.page().elements().size(), size_t(2));
    for (size_t i = 0; i < 2; ++i) {
        const QInkDoc::Stroke *part = canvas.stroke(0, i);
        QCOMPARE(part->points.size(), 2);
        QCOMPARE(part->pressures.size(), 2);
        QCOMPARE((part->pressures.first() + part->pressures.last()) / 2.0, 0.6);
    }
}

void TestCommands::eraserTouchesTheInkOfAThickStroke()
{
    // Zoomed in, a thick stroke is far wider than the eraser: touching its edge is touching it.
    Canvas canvas{QString()};
    canvas.widget->zoomTo(4.0);
    canvas.widget->setPenWidth(10.0); // 40 pixels
    canvas.draw({{20, 100}, {220, 100}});
    canvas.widget->setCurrentTool(Widget::Tool::STROKE_ERASER);
    canvas.draw({{120, 130}}); // beside it
    QCOMPARE(canvas.page().elements().size(), size_t(1));
    canvas.draw({{120, 122}}); // over its edge
    QVERIFY(canvas.page().elements().empty());
}

void TestCommands::quickEraserMissesNothingOnItsWay()
{
    // A quick pen is seen every so many pixels: what lies between two of its positions is erased
    // too, by both erasers, and as one step.
    for (const Widget::Tool tool : {Widget::Tool::STROKE_ERASER, Widget::Tool::ERASER}) {
        Canvas canvas{QString()};
        canvas.widget->zoomTo(1.0);
        for (int x = 100; x <= 300; x += 20) {
            canvas.draw({{qreal(x), 100}, {qreal(x), 106}});
        }
        const int steps = canvas.stack().count();
        canvas.widget->setCurrentTool(tool);
        canvas.draw({{80, 103}, {200, 103}, {320, 103}});
        QVERIFY(canvas.page().elements().empty());
        QCOMPARE(canvas.stack().count(), steps + 1);
    }
}

void TestCommands::eraserDoesNotEraseTheWayAZoomMakes()
{
    // Zooming with the eraser down puts it over another point of the page, which it did not go to.
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.draw({{200, 150}, {200, 250}});
    canvas.widget->setCurrentTool(Widget::Tool::STROKE_ERASER);
    canvas.pen(QEvent::MouseButtonPress, {300, 200});
    canvas.widget->zoomTo(2.0); // at page position 150, 100
    canvas.pen(QEvent::MouseMove, {300, 400}); // 150, 200
    QCOMPARE(canvas.page().elements().size(), size_t(1));
    canvas.pen(QEvent::MouseMove, {420, 400}); // over the line
    canvas.pen(QEvent::MouseButtonRelease, {420, 400});
    QVERIFY(canvas.page().elements().empty());
}

void TestCommands::snapToGridSnapsToFiveMillimetres()
{
    // The corners lie on the lines of Graph paper, not in the middle between two.
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.widget->toggleSnapToGrid();
    constexpr qreal mm = 72.0 / 25.4;
    canvas.widget->setCurrentTool(Widget::Tool::LINE);
    canvas.draw({QPointF(37, 52) * mm, QPointF(63, 78) * mm});
    canvas.widget->setCurrentTool(Widget::Tool::RECT);
    canvas.draw({QPointF(42, 18) * mm, QPointF(97, 88) * mm});
    QCOMPARE(canvas.page().elements().size(), size_t(2));
    const auto near = [](QPointF a, QPointF b) {
        return QLineF(a, b).length() < 0.01;
    };
    QVERIFY(near(canvas.stroke(0, 0)->points.first(), QPointF(35, 50) * mm));
    QVERIFY(near(canvas.stroke(0, 0)->points.last(), QPointF(65, 80) * mm));
    const QRectF box = canvas.stroke(0, 1)->points.boundingRect();
    QVERIFY(near(box.topLeft(), QPointF(40, 20) * mm));
    QVERIFY(near(box.bottomRight(), QPointF(95, 90) * mm));
}

void TestCommands::selectionMovesByTheGrid()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.draw({{200, 200}, {300, 300}});
    canvas.widget->selectAll();
    canvas.widget->toggleSnapToGrid();
    constexpr qreal mm = 72.0 / 25.4;
    const QPointF from = QPointF(90, 90) * mm;
    canvas.draw({from, from + QPointF(12, 17) * mm});
    canvas.widget->letGoSelection();
    const QPointF moved = canvas.stroke(0, 0)->points.first() - QPointF(200, 200);
    QVERIFY2(QLineF(moved, QPointF(10, 15) * mm).length() < 0.01, qPrintable(QStringLiteral("%1, %2").arg(moved.x() / mm).arg(moved.y() / mm)));
}

void TestCommands::changePageSettings()
{
    Canvas canvas;
    const QByteArray before = snapshot(canvas.document());
    const QRect geometry = canvas.widget->canvasRect();

    canvas.stack().push(new ChangePageSettingsCommand(&canvas.widget->editor(), 0, QSizeF(842, 595), QInkDoc::lightblue, canvas.page(0).background()));
    QCOMPARE(canvas.page().width(), 842.0);
    QCOMPARE(canvas.page().height(), 595.0);
    QCOMPARE(canvas.page().backgroundColor(), QInkDoc::lightblue);
    QCOMPARE(canvas.widget->canvasRect().size(), canvas.widget->pageLayout().canvasSize());
    QVERIFY(canvas.widget->canvasRect() != geometry);

    canvas.stack().undo();
    QCOMPARE(snapshot(canvas.document()), before);
    QCOMPARE(canvas.widget->canvasRect(), geometry);
}

// The page size fields take sizes from 1 point to 14400 points (200 inches, the largest page a PDF
// can have), in both directions, written with a dot whatever the language.
void TestCommands::pageSettingsDialogChecksTheSize()
{
    PageSettingsDialog dialog(QSizeF(595, 842), Qt::white, QInkDoc::PageBackground());
    for (const char *name : {"width", "height"}) {
        auto field = dialog.findChild<QLineEdit *>(QString::fromLatin1(name));
        QVERIFY2(field && field->validator(), name);
        for (const auto &[text, acceptable] : {std::pair{"500", true}, {"0.5", false}, {"0", false}, {"14400", true}, {"14401", false}, {"595.5", true}}) {
            QString input = QString::fromLatin1(text);
            int pos = 0;
            QCOMPARE(field->validator()->validate(input, pos) == QValidator::Acceptable, acceptable);
        }
    }
    QVERIFY(!dialog.findChild<QCheckBox *>(QStringLiteral("scaleContent")));
}

void TestCommands::pageSettingsTakesOnlyASizeAPageCanHave()
{
    // OK is off, and the range told, while a field holds what the validator only lets be typed.
    PageSettingsDialog dialog(QSizeF(595, 842), Qt::white, QInkDoc::PageBackground());
    dialog.show();
    auto *ok = [&dialog]() -> QPushButton * {
        for (auto *button : dialog.findChildren<QPushButton *>()) {
            if (button->text() == QStringLiteral("OK")) {
                return button;
            }
        }
        return nullptr;
    }();
    QVERIFY(ok && ok->isEnabled());
    const auto *hint = dialog.findChild<QLabel *>(QStringLiteral("sizeHint"));
    for (const char *name : {"width", "height"}) {
        auto *field = dialog.findChild<QLineEdit *>(QString::fromLatin1(name));
        const QString before = field->text();
        for (const char *text : {"0.4", "0", "", "14401", "84200", "99999"}) {
            field->selectAll();
            QTest::keyClick(field, Qt::Key_Delete);
            QTest::keyClicks(field, QString::fromLatin1(text));
            QCOMPARE(field->text(), QString::fromLatin1(text));
            QVERIFY2(!ok->isEnabled(), text);
            QVERIFY(hint->isVisible());
            QTest::keyClick(field, Qt::Key_Return);
            QVERIFY(dialog.isVisible());
            // As it was, or as it was while "14401" was still "1440".
            QVERIFY(QRectF(1, 1, 14399, 14399).contains(QPointF(dialog.currentPageSize.width(), dialog.currentPageSize.height())));
        }
        field->setText(before);
        QVERIFY(ok->isEnabled());
        QVERIFY(!hint->isVisible());
    }
    // A standard size chosen puts a wrong one right.
    dialog.findChild<QLineEdit *>(QStringLiteral("width"))->setText(QStringLiteral("0"));
    for (auto *box : dialog.findChildren<QComboBox *>()) {
        if (const int a5 = box->findText(QPageSize(QPageSize::A5).name()); a5 >= 0) {
            box->setCurrentIndex(a5);
        }
    }
    QVERIFY(ok->isEnabled());
    QCOMPARE(dialog.currentPageSize, QSizeF(QPageSize(QPageSize::A5).sizePoints()));
}

void TestCommands::pageSettingsKeepsASizeItRounds()
{
    // An A4 page of another program is 595.27559 points wide, more than the field shows.
    const QSizeF exact(595.275590551, 841.88976378);
    PageSettingsDialog dialog(exact, Qt::white, QInkDoc::PageBackground());
    QCOMPARE(dialog.currentPageSize, exact);
    dialog.findChild<QLineEdit *>(QStringLiteral("width"))->setText(QStringLiteral("400"));
    QCOMPARE(dialog.currentPageSize.width(), 400.0);
}

void TestCommands::pageSettingsColoursTakeTheKeyboard()
{
    PageSettingsDialog dialog(QSizeF(595, 842), Qt::white, QInkDoc::PageBackground::fromXournal(u"graph", u""));
    dialog.show();
    QVERIFY(QTest::qWaitForWindowActive(&dialog));
    QSet<QString> reached;
    for (int i = 0; i < 20; ++i) {
        QTest::keyClick(&dialog, Qt::Key_Tab);
        reached << dialog.focusWidget()->objectName();
    }
    for (const char *name : {"backgroundColor", "lineColor"}) {
        QVERIFY2(reached.contains(QString::fromLatin1(name)), name);
        auto *button = dialog.findChild<ColorButton *>(QString::fromLatin1(name));
        QWidget *parent = nullptr;
        const auto answering = answerModals({[&parent](QWidget *modal) {
            auto *chooser = qobject_cast<QColorDialog *>(modal);
            QVERIFY(chooser);
            parent = chooser->parentWidget();
            chooser->setCurrentColor(Qt::red);
            chooser->accept();
        }});
        button->setFocus();
        QTest::keyClick(button, Qt::Key_Space);
        QCOMPARE(parent, &dialog);
        QCOMPARE(button->icon().pixmap(button->iconSize()).toImage().pixelColor(5, 5), QColor(Qt::red));
    }
    QCOMPARE(dialog.backgroundColor, QColor(Qt::red));
}

// "Apply to all pages" gives every page the size and background, paper included, as one undo
// step, which gives each page back its own.
void TestCommands::pageSettingsApplyToAllPages()
{
    MainWindow window;
    auto widget = window.findChild<Widget *>();
    widget->pageAddEnd();
    widget->pageAddEnd();
    QInkDoc::Document &document = widget->editor().document();
    QCOMPARE(document.pages.size(), size_t(3));
    const QInkDoc::PageBackground graph = QInkDoc::PageBackground::fromXournal(u"graph", u"r1=20");
    document.pages.edit(1).setBackground(graph);
    const int steps = widget->editor().undoStack().count();

    const auto answering = answerModals({[](QWidget *modal) {
        auto dialog = qobject_cast<PageSettingsDialog *>(modal);
        QVERIFY(dialog);
        dialog->findChild<QLineEdit *>(QStringLiteral("width"))->setText(QStringLiteral("400"));
        dialog->findChild<QLineEdit *>(QStringLiteral("height"))->setText(QStringLiteral("300"));
        dialog->findChild<QComboBox *>(QStringLiteral("paper"))->setCurrentIndex(6); // Dotted
        dialog->findChild<QCheckBox *>(QStringLiteral("applyToAll"))->setChecked(true);
        static_cast<QDialog *>(dialog)->accept();
    }});
    QAction *pageSettings = nullptr;
    for (QAction *action : window.findChildren<QAction *>()) {
        if (action->text() == u"Page Settings…") {
            pageSettings = action;
        }
    }
    QVERIFY(pageSettings);
    pageSettings->trigger();

    for (const QInkDoc::Page &page : document.pages) {
        QCOMPARE(QSizeF(page.width(), page.height()), QSizeF(400, 300));
        QCOMPARE(page.background().styleName(), QStringLiteral("dotted"));
    }
    QCOMPARE(widget->editor().undoStack().count(), steps + 1);
    widget->undo();
    for (const QInkDoc::Page &page : document.pages) {
        QCOMPARE(QSizeF(page.width(), page.height()), QSizeF(595, 842));
    }
    QCOMPARE(document.pages.at(0).background(), QInkDoc::PageBackground());
    QCOMPARE(document.pages.at(1).background(), graph);
    QCOMPARE(document.pages.at(2).background(), QInkDoc::PageBackground());
}

// Page Settings offers Xournal++'s papers, by its names, with the spacing and line colour of the
// one chosen.
void TestCommands::pageSettingsDialogOffersXournalsPapers()
{
    const QInkDoc::PageBackground border = QInkDoc::PageBackground::fromXournal(u"graph", u"m1=40,rm=1");
    PageSettingsDialog dialog(QSizeF(595, 842), Qt::white, border);
    auto paper = dialog.findChild<QComboBox *>(QStringLiteral("paper"));
    auto spacing = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("spacing"));
    auto lineColor = dialog.findChild<QWidget *>(QStringLiteral("lineColor"));
    QVERIFY(paper && spacing && lineColor);
    QCOMPARE(paper->count(), 11);
    for (int i = 0; i < paper->count(); ++i) {
        QCOMPARE(paper->itemText(i), QString::fromUtf8(QInkDoc::PageBackground::xournalEntries().at(i).name));
    }
    QCOMPARE(paper->currentText(), QStringLiteral("Graph with border"));
    QCOMPARE(dialog.background(), border); // untouched, the page keeps its paper
    QVERIFY(std::abs(spacing->value() - 5.0) < 0.05);
    QCOMPARE(spacing->minimum(), 2.0); // closer dots take too long to draw

    paper->setCurrentIndex(6); // Dotted
    spacing->setValue(8.0);
    QCOMPARE(dialog.background().styleName(), QStringLiteral("dotted"));
    QVERIFY(std::abs(dialog.background().spacing() - 8.0 * 72.0 / 25.4) < 1e-3);

    paper->setCurrentIndex(0); // Plain: no spacing, no line colour
    QVERIFY(!spacing->isEnabled());
    QVERIFY(!lineColor->isEnabled());
    paper->setCurrentIndex(4); // Staves: a line colour, no spacing
    QVERIFY(!spacing->isEnabled());
    QVERIFY(lineColor->isEnabled());
    paper->setCurrentIndex(1); // Ruled
    QVERIFY(spacing->isEnabled());
    QVERIFY(std::abs(spacing->value() - 24.0 * 25.4 / 72.0) < 0.05);

    // A page whose settings match no entry shows the entry of its style, and keeps its settings.
    PageSettingsDialog own(QSizeF(595, 842), Qt::white, QInkDoc::PageBackground::fromXournal(u"dotted", u"r1=20"));
    QCOMPARE(own.findChild<QComboBox *>(QStringLiteral("paper"))->currentText(), QStringLiteral("Dotted"));
    QCOMPARE(own.background().configString(), QStringLiteral("r1=20"));
}

// The line colour chosen is the one for pages of the background colour chosen: f1 on a light page,
// af1 on a dark one, as Xournal++ draws them.
void TestCommands::pageSettingsLineColourFollowsThePageColour()
{
    PageSettingsDialog dialog(QSizeF(595, 842), QColor(0x20, 0x20, 0x20), QInkDoc::PageBackground::fromXournal(u"graph", u""));
    dialog.setLineColor(QColor(0x11, 0x22, 0x33));
    QCOMPARE(dialog.background().configString(), QStringLiteral("af1=0xff112233"));
    QCOMPARE(dialog.background().lineColor(QColor(0x20, 0x20, 0x20)), QColor(0x11, 0x22, 0x33));
}

void TestCommands::pageSettingsKeepCanvasInPlace()
{
    // Changing only a page's background color, and undoing that, keeps the pages centered in the
    // view and the view where it was scrolled to.
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0); // pages are 595 wide, narrower than the 800 wide view
    canvas.widget->pageAddEnd();
    canvas.area.verticalScrollBar()->setValue(300);
    const QPoint centered = canvas.widget->canvasRect().topLeft();
    QVERIFY(centered.x() > 0);

    canvas.stack().push(new ChangePageSettingsCommand(&canvas.widget->editor(), 0, QSizeF(595, 842), QInkDoc::lightblue, canvas.page(0).background()));
    QCOMPARE(canvas.page(0).backgroundColor(), QInkDoc::lightblue);
    QCOMPARE(canvas.widget->canvasRect().topLeft(), centered);
    QCOMPARE(canvas.area.verticalScrollBar()->value(), 300);
    canvas.stack().undo();
    QCOMPARE(canvas.widget->canvasRect().topLeft(), centered);
    QCOMPARE(canvas.area.verticalScrollBar()->value(), 300);
}

namespace
{

QAction *actionNamed(const MainWindow &window, QStringView text)
{
    for (QAction *action : window.findChildren<QAction *>()) {
        if (action->text() == text) {
            return action;
        }
    }
    return nullptr;
}

// The middle of the canvas's view, on the canvas.
QPointF viewMiddle(const Widget &widget, const QAbstractScrollArea &area)
{
    return widget.fromView(QRectF(area.viewport()->rect()).center());
}

}

// View › Ruler shows the ruler at the middle of the view, level, in the page's millimetres, and
// hides it again.
void TestCommands::rulerShowsAtTheMiddleOfTheView()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto widget = window.findChild<Widget *>();
    QAction *ruler = actionNamed(window, u"&Ruler");
    QVERIFY(ruler && ruler->isCheckable());
    QVERIFY(!widget->rulerShown());

    ruler->trigger();
    QVERIFY(widget->rulerShown());
    QVERIFY(ruler->isChecked());
    QCOMPARE(widget->rulerPlace()->angle, 0.0);
    const QPointF middle = viewMiddle(*widget, *widget->scrollArea());
    QVERIFY(QLineF(widget->ruler().centre, middle).length() <= 1.0);
    QVERIFY(qFuzzyCompare(widget->ruler().pixelsPerMm, widget->zoom() * 72.0 / 25.4));

    ruler->trigger();
    QVERIFY(!widget->rulerShown());
    QVERIFY(!ruler->isChecked());
}

void TestCommands::rulerMeasuresThePage_data()
{
    QTest::addColumn<qreal>("zoom");
    QTest::newRow("0.5") << 0.5;
    QTest::newRow("1.5") << 1.5;
    QTest::newRow("4") << 4.0;
}

// The ruler's millimetres are the page's, zoomed with it: real ones at 100%.
void TestCommands::rulerMeasuresThePage()
{
    QFETCH(qreal, zoom);
    Canvas canvas;
    canvas.widget->setRulerShown(true);
    canvas.widget->zoomTo(zoom);
    QCOMPARE(canvas.widget->zoom(), zoom);
    QVERIFY(qFuzzyCompare(canvas.widget->ruler().pixelsPerMm, zoom * 72.0 / 25.4));
}

// The ruler lies on its page: a zoom keeps it on the same page point.
void TestCommands::rulerStaysOnItsPageWhenZoomed()
{
    Canvas canvas;
    canvas.widget->setRulerShown(true);
    const Widget::RulerPlace before = *canvas.widget->rulerPlace();
    canvas.widget->zoomTo(2.0);
    const Widget::RulerPlace after = *canvas.widget->rulerPlace();
    QCOMPARE(after.pageNum, before.pageNum);
    QCOMPARE(after.pagePos, before.pagePos);
    QVERIFY(QLineF(canvas.widget->ruler().centre, canvas.widget->pageLayout().toCanvas(after.pagePos, after.pageNum)).length() < 1e-6);
}

namespace
{

// The view as it shows: the pages, the desk around them and the ruler over both.
QImage viewImage(Canvas &canvas)
{
    return canvas.area.viewport()->grab().toImage();
}

QRgb pixelAt(const QImage &image, QPointF inView)
{
    return image.pixel((inView * image.devicePixelRatio()).toPoint());
}

}

void TestCommands::positionsInTheViewAndOnTheCanvas_data()
{
    QTest::addColumn<qreal>("width");
    QTest::addColumn<qreal>("zoom");
    QTest::newRow("narrower than the view") << 300.0 << 1.0;
    QTest::newRow("narrower, zoomed in") << 300.0 << 2.0;
    QTest::newRow("wider than the view") << 1500.0 << 1.0;
    QTest::newRow("wider, zoomed in") << 1500.0 << 2.0;
}

// A canvas position converted to the view is where the view shows it, and back again the same.
void TestCommands::positionsInTheViewAndOnTheCanvas()
{
    QFETCH(qreal, width);
    QFETCH(qreal, zoom);
    Canvas canvas{QString()};
    canvas.widget->editor().setPageSettings(0, QSizeF(width, 2000), QInkDoc::yellow, QInkDoc::PageBackground());
    QInkDoc::Stroke dot;
    dot.points = QPolygonF({QPointF(140, 400), QPointF(160, 400)});
    dot.pressures = {1.0, 1.0};
    dot.penWidth = 20;
    dot.color = QInkDoc::black;
    canvas.page(0).appendElement(dot.clone());
    canvas.widget->zoomTo(zoom);
    canvas.area.horizontalScrollBar()->setValue(37);
    canvas.area.verticalScrollBar()->setValue(301);
    canvas.widget->updateAllPageBuffers(true);

    const QPointF onCanvas = canvas.widget->pageLayout().toCanvas(QPointF(150, 400), 0);
    const QPointF inView = canvas.widget->toView(onCanvas);
    QCOMPARE(canvas.widget->fromView(inView), onCanvas);
    QCOMPARE(canvas.widget->fromGlobal(canvas.widget->toGlobal(onCanvas)), onCanvas);
    QCOMPARE(canvas.widget->toGlobal(onCanvas), canvas.area.viewport()->mapToGlobal(inView));
    QCOMPARE(QPointF(canvas.widget->canvasRect().topLeft()), canvas.widget->toView(QPointF(0, 0)));
    QCOMPARE(canvas.widget->canvasRect().size(), canvas.widget->pageLayout().canvasSize());

    QVERIFY(canvas.area.viewport()->rect().contains(inView.toPoint()));
    const QImage view = viewImage(canvas);
    QCOMPARE(QColor(pixelAt(view, inView)).lightness(), 0);
    QCOMPARE(QColor(pixelAt(view, inView + QPointF(0, 15) * zoom)), QInkDoc::yellow);
}

// However long the document, the canvas is a widget as large as the view.
void TestCommands::canvasIsAsLargeAsTheView()
{
    Canvas canvas{QString()};
    const QWidget *viewport = canvas.area.viewport();
    for (int i = 0; i < 30; ++i) {
        canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    }
    canvas.widget->zoomTo(3.0);
    QCOMPARE(canvas.widget->geometry(), viewport->rect());
    canvas.area.resize(700, 900);
    QCoreApplication::processEvents();
    QCOMPARE(canvas.widget->geometry(), viewport->rect());
    canvas.widget->zoomTo(0.1);
    canvas.area.verticalScrollBar()->setValue(50);
    QCoreApplication::processEvents();
    QCOMPARE(canvas.widget->geometry(), viewport->rect());
}

// The wheel or a finger moves the view while the pen is down: the stroke goes on where the pen is on
// the page now, without the pen having moved on the screen.
void TestCommands::strokeGoesOnWhereThePenIsAsTheViewScrolls()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.pen(QEvent::MouseButtonPress, {100, 100});
    canvas.pen(QEvent::MouseMove, {150, 110});
    const QPointF pen = canvas.widget->toView({150, 110});
    canvas.area.verticalScrollBar()->setValue(120);
    canvas.pen(QEvent::MouseMove, canvas.widget->fromView(pen));
    canvas.pen(QEvent::MouseButtonRelease, canvas.widget->fromView(pen));
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points.first(), QPointF(100, 100));
    QCOMPARE(canvas.stroke(0, 0)->points.last(), QPointF(150, 230));
}

// Scrolled to the document's end, a view made higher or lower shows its end still, with nothing
// below it.
void TestCommands::resizedAtTheEndStaysAtTheEnd()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    QScrollBar *bar = canvas.area.verticalScrollBar();
    const auto atTheEnd = [&] {
        QCoreApplication::processEvents();
        return bar->value() == bar->maximum() && canvas.widget->canvasRect().bottom() == canvas.area.viewport()->rect().bottom()
            && canvas.widget->currentPage() == 1;
    };
    bar->setValue(bar->maximum());
    QVERIFY(atTheEnd());
    canvas.area.resize(800, 800);
    QVERIFY(atTheEnd());
    canvas.area.resize(800, 500);
    bar->setValue(bar->maximum());
    QVERIFY(atTheEnd());
}

namespace
{

// Counts how often a widget comes and goes.
class ShownCounter : public QObject
{
public:
    int changes = 0;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        changes += event->type() == QEvent::Show || event->type() == QEvent::Hide ? 1 : 0;
        return QObject::eventFilter(watched, event);
    }
};

}

// Zooming across the size at which the document fits the view: each scroll bar comes or goes once,
// not back and forth, as one takes the room the other axis needs.
void TestCommands::scrollBarsComeAndGoAtOnce()
{
    Canvas canvas{QString()};
    QVERIFY(QTest::qWaitForWindowExposed(&canvas.area));
    canvas.widget->editor().setPageSettings(0, QSizeF(800, 600), Qt::white, QInkDoc::PageBackground()); // the view's shape
    ShownCounter vertical;
    ShownCounter horizontal;
    canvas.area.verticalScrollBar()->installEventFilter(&vertical);
    canvas.area.horizontalScrollBar()->installEventFilter(&horizontal);
    bool cameAndWent = false;
    for (int i = 0; i <= 120; ++i) {
        const qreal zoom = 0.97 + 0.001 * (i <= 60 ? i : 120 - i);
        vertical.changes = 0;
        horizontal.changes = 0;
        canvas.widget->zoomTo(zoom);
        QCoreApplication::processEvents();
        QVERIFY2(vertical.changes <= 1 && horizontal.changes <= 1, qPrintable(QString::number(zoom)));
        cameAndWent |= vertical.changes == 1;
        const QSize size = canvas.widget->pageLayout().canvasSize();
        const QSize view = canvas.area.viewport()->size();
        QCOMPARE(canvas.area.verticalScrollBar()->isVisible(), size.height() > view.height());
        QCOMPARE(canvas.area.horizontalScrollBar()->isVisible(), size.width() > view.width());
        QCOMPARE(canvas.area.verticalScrollBar()->maximum(), std::max(0, size.height() - view.height()));
    }
    QVERIFY(cameAndWent);
}

void TestCommands::clonedWindowShowsTheSamePlace_data()
{
    QTest::addColumn<qreal>("zoom");
    QTest::newRow("fitting the width, as a document opens") << 0.0;
    QTest::newRow("50 %") << 0.5;
    QTest::newRow("200 %") << 2.0;
}

void TestCommands::clonedWindowShowsTheSamePlace()
{
    QFETCH(qreal, zoom);
    Window w(60000, 60000);
    w.draw(100);
    for (int i = 0; i < 3; ++i) {
        w.widget->pageAddEnd();
    }
    if (zoom > 0.0) {
        w.widget->zoomTo(zoom);
    }
    auto *area = qobject_cast<QAbstractScrollArea *>(w.window.centralWidget());
    QVERIFY(area);
    area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum() / 3);
    area->horizontalScrollBar()->setValue(area->horizontalScrollBar()->maximum() / 2);
    const QList<QWidget *> before = QApplication::topLevelWidgets();
    QVERIFY(QMetaObject::invokeMethod(&w.window, "cloneWindow"));
    const QList<MainWindow *> clones = otherWindows(before);
    QCOMPARE(clones.size(), 1);
    const std::unique_ptr<MainWindow> clone(clones.first());
    QVERIFY(QTest::qWaitForWindowExposed(clone.get()));
    QCOMPARE(clone->size(), w.window.size());
    auto *itsArea = qobject_cast<QAbstractScrollArea *>(clone->centralWidget());
    auto *itsCanvas = clone->findChild<Widget *>();
    QCOMPARE(itsCanvas->zoom(), w.widget->zoom());
    QCOMPARE(itsArea->verticalScrollBar()->maximum(), area->verticalScrollBar()->maximum());
    QCOMPARE(itsArea->verticalScrollBar()->value(), area->verticalScrollBar()->value());
    QCOMPARE(itsArea->horizontalScrollBar()->value(), area->horizontalScrollBar()->value());
    QCOMPARE(itsCanvas->canvasRect(), w.widget->canvasRect());
}

// The editor of a text lies on its page: it moves with it as the view scrolls, out of it too, and
// the text goes where it was begun.
void TestCommands::textEditorFollowsTheScroll()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    canvas.pen(QEvent::MouseButtonPress, {200, 300});
    canvas.pen(QEvent::MouseButtonRelease, {200, 300});
    auto *edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    const auto inView = [&] {
        return edit->mapTo(canvas.area.viewport(), QPoint(0, 0));
    };
    const QPoint before = inView();
    canvas.area.verticalScrollBar()->setValue(100);
    QCOMPARE(inView(), before - QPoint(0, 100));
    edit->setPlainText(QStringLiteral("Hello, a longer text"));
    QCOMPARE(inView(), before - QPoint(0, 100));
    canvas.area.verticalScrollBar()->setValue(700);
    QCOMPARE(inView(), before - QPoint(0, 700));
    canvas.area.verticalScrollBar()->setValue(0);
    QCOMPARE(inView(), before);
    canvas.widget->finishEditing();
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    const auto *text = dynamic_cast<const QInkDoc::Text *>(canvas.page(0).elements().at(0).get());
    QVERIFY(text);
    QCOMPARE(text->m_transform.dx(), 200.0);
    QCOMPARE(text->m_transform.dy(), 300.0 - text->m_font.pointSizeF() / 2.0);
}

// A text wider than the room left on the page shows and takes the pen on the canvas only, not on the
// desk beside it.
void TestCommands::textEditorEndsWhereTheCanvasDoes()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    const QPointF nearTheEdge(canvas.widget->canvasRect().width() - 20, 300);
    canvas.pen(QEvent::MouseButtonPress, nearTheEdge);
    canvas.pen(QEvent::MouseButtonRelease, nearTheEdge);
    auto *edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    edit->setPlainText(QStringLiteral("A text that goes on past the page"));
    const QRect lies = canvas.widget->canvasRect();
    const QPoint onThePage(lies.right() - 5, edit->geometry().center().y());
    const QPoint onTheDesk(lies.right() + 15, onThePage.y());
    QVERIFY(edit->geometry().contains(onTheDesk));
    QCOMPARE(canvas.widget->childAt(onTheDesk), nullptr);
    QVERIFY(canvas.widget->childAt(onThePage));
    canvas.area.verticalScrollBar()->setValue(30);
    QCOMPARE(canvas.widget->childAt(onTheDesk - QPoint(0, 30)), nullptr);
    QVERIFY(canvas.widget->childAt(onThePage - QPoint(0, 30)));
}

// Left goes left, whichever way the window's language reads.
void TestCommands::arrowKeysScrollTheirWayInARightToLeftWindow()
{
    Window w(60000, 60000);
    w.window.setLayoutDirection(Qt::RightToLeft);
    w.widget->zoomTo(4.0);
    auto *area = w.widget->scrollArea();
    area->horizontalScrollBar()->setValue(300);
    QTest::keyClick(area, Qt::Key_Left);
    QCOMPARE(area->horizontalScrollBar()->value(), 280);
    QTest::keyClick(area, Qt::Key_Right);
    QTest::keyClick(area, Qt::Key_Right);
    QCOMPARE(area->horizontalScrollBar()->value(), 320);
    w.window.setLayoutDirection(Qt::LeftToRight);
    QTest::keyClick(area, Qt::Key_Left);
    QCOMPARE(area->horizontalScrollBar()->value(), 300);
}

void TestCommands::pagesLieOnADeskWithAShadow_data()
{
    // Breeze's window colours: the desk is darker than a light one, lighter than a dark one.
    QTest::addColumn<QColor>("window");
    QTest::addColumn<QColor>("desk");
    QTest::newRow("light") << QColor(0xef, 0xf0, 0xf1) << QColor(0xef, 0xf0, 0xf1).darker(112);
    QTest::newRow("dark") << QColor(0x20, 0x23, 0x26) << QColor(0x20, 0x23, 0x26).lighter(130);
}

// Around the pages and between them lies a desk set apart from the theme's window, and each page
// casts a small shadow on it, below more than beside.
void TestCommands::pagesLieOnADeskWithAShadow()
{
    QFETCH(QColor, window);
    QFETCH(QColor, desk);
    Canvas canvas{QString()};
    QPalette palette = canvas.area.palette();
    palette.setColor(QPalette::Window, window);
    canvas.area.setPalette(palette);
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    canvas.widget->zoomTo(0.5); // A4 pages 298 wide, 421 high, in an 800 wide view
    const QImage image = viewImage(canvas);
    const auto inView = [&canvas](QPointF onCanvas) {
        return canvas.widget->toView(onCanvas.toPoint());
    };
    const auto darkness = [](QRgb rgb) {
        return 255 * 3 - qRed(rgb) - qGreen(rgb) - qBlue(rgb);
    };

    QCOMPARE(pixelAt(image, QPointF(10, 100)), desk.rgb()); // beside the pages
    QCOMPARE(pixelAt(image, inView(QPointF(150, 200))), qRgb(255, 255, 255)); // the paper
    const QRgb deskRgb = desk.rgb();
    // Just below the first page, and just beside it: darker than the desk, below more.
    const QRgb below = pixelAt(image, inView(QPointF(150, 422)));
    const QRgb beside = pixelAt(image, inView(QPointF(299, 200)));
    QVERIFY(darkness(below) > darkness(deskRgb));
    QVERIFY(darkness(beside) > darkness(deskRgb));
    QVERIFY(darkness(below) >= darkness(beside));
    // Farther than the shadow reaches, the desk again.
    QCOMPARE(pixelAt(image, inView(QPointF(306, 200))), desk.rgb());
}

// Every frame of a scroll repaints the view: the desk and its shadows are not painted where a page
// covers them, nor the window's background under the canvas, which paints all of the view.
// See-through paper, which older files may hold, shows the desk.
void TestCommands::theDeskIsNotPaintedUnderPages()
{
    Canvas canvas{QString()};
    QVERIFY(canvas.widget->testAttribute(Qt::WA_OpaquePaintEvent));
    QVERIFY(canvas.area.viewport()->testAttribute(Qt::WA_OpaquePaintEvent));
    canvas.widget->zoomTo(0.5); // an A4 page 298 wide, 421 high, in an 800 wide view
    const QRect view = canvas.area.viewport()->rect();
    const QPoint page = canvas.widget->canvasRect().topLeft();
    const auto deskAt = [&](QPoint inView) {
        return canvas.widget->deskIn(view).bare.contains(inView);
    };
    QVERIFY(!deskAt(page + QPoint(150, 200)));
    QVERIFY(!deskAt(page + QPoint(3, 3)));
    // Up to the page's edges and just within them, which may lie between pixels at other scales.
    QVERIFY(deskAt(page + QPoint(-1, 200)));
    QVERIFY(deskAt(page + QPoint(0, 200)));
    QVERIFY(deskAt(page + QPoint(297, 200)));
    QVERIFY(deskAt(QPoint(10, 100)));
    // Under the pen, in the middle of a page, there is none to paint.
    QVERIFY(canvas.widget->deskIn(QRect(page + QPoint(100, 100), QSize(30, 30))).bare.isEmpty());

    canvas.stack().push(new ChangePageSettingsCommand(&canvas.widget->editor(),
                                                      0,
                                                      QSizeF(595, 842),
                                                      QColor(255, 255, 255, 128),
                                                      canvas.widget->editor().document().pages[0].background()));
    QVERIFY(deskAt(page + QPoint(150, 200)));
}

// What the view shows once a page shrinks or moves is what a full repaint would show: its old
// shadow, outside the canvas, is painted over too.
void TestCommands::shadowsLeaveNothingBehind()
{
    Canvas canvas{QString()};
    canvas.area.setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn); // the view keeps its size
    canvas.area.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    QWidget *viewport = canvas.area.viewport();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas.area));
    if (canvas.area.screen()->grabWindow(canvas.area.winId()).width() < qRound(canvas.area.width() * canvas.area.devicePixelRatio())) {
        // The offscreen platform grabs at one pixel per unit at any scale, so it does not hold
        // the pixels a stale shadow leaves; the canvas is placed alike at any scale.
        QSKIP("the platform's window grab is not at the display's scale");
    }
    // What the window holds (the offscreen platform's backing store), and what a full repaint
    // would show.
    const auto shownAndRepainted = [&canvas, viewport] {
        QCoreApplication::processEvents();
        QWidget *window = canvas.area.window();
        const QImage whole = canvas.area.screen()->grabWindow(window->winId()).toImage();
        const qreal scale = qreal(whole.width()) / window->width(); // pixels per unit, as grabbed
        const QRect inWindow(viewport->mapTo(window, QPoint(0, 0)), viewport->size());
        QImage shown = whole.copy(QRectF(QPointF(inWindow.topLeft()) * scale, QSizeF(inWindow.size()) * scale).toRect());
        QImage repainted = viewport->grab().toImage();
        shown.setDevicePixelRatio(repainted.devicePixelRatio());
        return std::pair{shown.convertToFormat(QImage::Format_RGB32), repainted.convertToFormat(QImage::Format_RGB32)};
    };
    canvas.widget->zoomTo(0.5);
    shownAndRepainted();
    canvas.widget->zoomTo(0.25); // narrower and shorter
    auto [shown, repainted] = shownAndRepainted();
    QCOMPARE(shown, repainted);
    canvas.widget->zoomTo(0.5);
    shownAndRepainted();
    canvas.area.verticalScrollBar()->setValue(200); // moved
    std::tie(shown, repainted) = shownAndRepainted();
    QCOMPARE(shown, repainted);
}

// Pages much wider and narrower than the first (A0 and small paper among A3 pages): a document
// shown fits its first page to the view, in its middle, and wider pages reach past it on both
// sides alike. Fit Width puts the view back there after scrolling sideways.
void TestCommands::viewCentredOnThePages()
{
    Canvas canvas{QString()};
    QInkDoc::Document document;
    document.pages.edit(0).setWidth(842);
    document.pages.edit(0).setHeight(1191);
    QInkDoc::Page wide;
    wide.setWidth(2384);
    wide.setHeight(3370);
    document.pages.push_back(wide);
    QInkDoc::Page narrow;
    narrow.setWidth(300);
    narrow.setHeight(300);
    document.pages.push_back(narrow);
    canvas.widget->setDocument(std::move(document));
    QCoreApplication::processEvents();
    QWidget *viewport = canvas.area.viewport();
    const auto firstPageInView = [&canvas] {
        const QRectF onCanvas(canvas.widget->pageLayout().pageLeft(0), 0, canvas.page(0).pixelWidth(canvas.widget->zoom()), 10);
        return QRectF(canvas.widget->toView(onCanvas.topLeft().toPoint()), onCanvas.size());
    };
    const auto centred = [&] {
        const QRectF page = firstPageInView();
        // As wide as the view, give or take a pixel, and in its middle.
        return qAbs(page.width() - viewport->width()) <= 2.0 && qAbs(page.center().x() - viewport->width() / 2.0) <= 1.0;
    };
    QVERIFY2(centred(),
             qPrintable(QStringLiteral("first page at %1 to %2, view %3").arg(firstPageInView().left()).arg(firstPageInView().right()).arg(viewport->width())));
    canvas.area.horizontalScrollBar()->setValue(0);
    canvas.widget->zoomFitWidth();
    QVERIFY(centred());
}

// The ruler is painted over the page, and nothing else changes.
void TestCommands::rulerIsPaintedOverThePage()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    const QPointF middle = QRectF(canvas.area.viewport()->rect()).center();
    // In its body, between the angle in the middle and the ticks of the bottom edge.
    const QPointF inBody = middle + QPointF(30.0, 7.0 * 72.0 / 25.4);
    const QPointF outside = middle + QPointF(0.0, 150.0);
    const QImage before = viewImage(canvas);

    canvas.widget->setRulerShown(true);
    const QImage after = viewImage(canvas);
    QVERIFY(pixelAt(before, inBody) != pixelAt(after, inBody));
    QCOMPARE(pixelAt(after, outside), pixelAt(before, outside));
}

// Millions of pixels down, past what a widget can be and what a float counts in whole pixels, the
// pen draws where it is, and the ruler lies where it shows.
void TestCommands::farDownALongDocument()
{
    Canvas canvas{QString()};
    canvas.widget->setDocument(tallPages(8000));
    canvas.widget->zoomTo(9.0); // 1,036,880,000 pixels
    QCOMPARE(canvas.widget->zoom(), 9.0);
    canvas.widget->pageLast();
    canvas.area.verticalScrollBar()->setValue(canvas.area.verticalScrollBar()->value() + 3001);
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    canvas.widget->setPenWidth(1.0);
    const double pageTop = 7999.0 * (QInkDoc::Page::MaxSide * 9.0 + 10.0);
    QCOMPARE(canvas.widget->pageLayout().pageTop(7999), pageTop);

    // By the scroll bar: the page's points under places in the view.
    const double above = canvas.area.verticalScrollBar()->value() - pageTop;
    const QPointF left = canvas.widget->toView(QPointF(0, 0));
    const auto onPage = [&](QPointF inView) {
        return QPointF(inView.x() - left.x(), inView.y() + above) / 9.0;
    };
    const QPointF from(300.25, 200.5);
    const QPointF to(420.75, 200.5);
    canvas.pen(QEvent::MouseButtonPress, canvas.widget->fromView(from));
    canvas.pen(QEvent::MouseMove, canvas.widget->fromView(to));
    canvas.pen(QEvent::MouseButtonRelease, canvas.widget->fromView(to));
    const auto stroke = canvas.stroke(7999, 0);
    QVERIFY(stroke);
    QVERIFY(QLineF(stroke->points.first(), onPage(from)).length() < 0.01);
    QVERIFY(QLineF(stroke->points.last(), onPage(to)).length() < 0.01);

    // Its ink is there and nowhere else, as drawn and once the page is drawn sharp.
    const auto inkAt = [&](QPointF inView) {
        const QRect around(canvas.widget->fromView(inView).toPoint(), QSize(1, 1));
        return pictureOf(*canvas.widget, around).pixelColor(0, 0).lightness() < 128;
    };
    for (const bool sharp : {false, true}) {
        if (sharp) {
            canvas.widget->updateAllPageBuffers(true);
            QTRY_COMPARE(canvas.widget->drawQueue().unfinished(), 0);
        }
        QVERIFY(inkAt({360, 200}));
        QVERIFY(!inkAt({360, 180}));
        QVERIFY(!inkAt({360, 220}));
        QVERIFY(!inkAt({280, 200}));
        QVERIFY(!inkAt({440, 200}));
    }

    // The ruler comes to the middle of the view, and shows there.
    const QPointF middle = QRectF(canvas.area.viewport()->rect()).center();
    // In its body, between the angle in the middle and the ticks of the bottom edge.
    const QPointF inBody = middle + QPointF(30.0, 7.0 * 72.0 / 25.4);
    const QImage without = viewImage(canvas);
    canvas.widget->setRulerShown(true);
    QVERIFY(QLineF(canvas.widget->toView(canvas.widget->ruler().centre), middle).length() <= 1.0);
    QVERIFY(pixelAt(viewImage(canvas), inBody) != pixelAt(without, inBody));
}

// The pages lie on a desk: the ruler shows whole over the desk beside the page too, not cut off
// where the page ends. Its outline, ticks and numbers show there; its see-through body may be the
// desk's own colour.
void TestCommands::rulerShowsOverTheDeskBesideThePage()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(0.5); // a page 298 pixels wide, in a view 800 wide
    QCoreApplication::processEvents();
    QVERIFY(canvas.widget->canvasRect().x() > 150);
    canvas.widget->setRulerShown(true);
    canvas.widget->setRulerPlace({0, QPointF(0.0, 200.0), 0.0}); // its middle on the page's left edge
    // Its left half, 105 mm long and 25 mm across at half size, all on the desk.
    const qreal mm = 0.5 * 72.0 / 25.4;
    const QPointF middle = canvas.widget->toView(canvas.widget->ruler().centre);
    const QRectF onDesk(middle + QPointF(-100.0 * mm, -12.5 * mm), middle + QPointF(-5.0 * mm, 12.5 * mm));
    QVERIFY(!onDesk.intersects(canvas.widget->canvasRect()));

    const QImage shown = viewImage(canvas);
    canvas.widget->setRulerShown(false);
    const QImage hidden = viewImage(canvas);
    int changed = 0;
    for (qreal y = onDesk.top(); y < onDesk.bottom(); y += 1.0) {
        for (qreal x = onDesk.left(); x < onDesk.right(); x += 1.0) {
            changed += pixelAt(shown, QPointF(x, y)) != pixelAt(hidden, QPointF(x, y)) ? 1 : 0;
        }
    }
    // Ticks every millimetre on both edges, and numbers: far more than an outline alone.
    QVERIFY2(changed > 200, qPrintable(QString::number(changed)));
}

// The ruler moves with its page as the view scrolls, and leaves nothing where it was.
void TestCommands::rulerScrollsWithItsPageLeavingNothingBehind()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.area.show();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas.area));
    const QPointF middle = QRectF(canvas.area.viewport()->rect()).center();
    const QPointF inBody = middle + QPointF(30.0, 7.0 * 72.0 / 25.4);
    const QImage page = viewImage(canvas);
    canvas.widget->setRulerShown(true);
    QVERIFY(pixelAt(viewImage(canvas), inBody) != pixelAt(page, inBody));

    canvas.area.verticalScrollBar()->setValue(canvas.area.verticalScrollBar()->value() + 200);
    QCoreApplication::processEvents();
    const QImage scrolled = viewImage(canvas);
    QCOMPARE(pixelAt(scrolled, inBody), pixelAt(page, inBody)); // white paper again
    QVERIFY(pixelAt(scrolled, inBody - QPointF(0, 200)) != pixelAt(page, inBody));
}

namespace
{

// The layer the ruler shows on: the viewport's other child, beside the canvas.
QWidget *rulerLayer(Canvas &canvas)
{
    const QList<QWidget *> children = canvas.area.viewport()->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
    for (QWidget *child : children) {
        if (child != canvas.widget) {
            return child;
        }
    }
    return nullptr;
}

// The ruler shows where it lies now: its layer is over it, in the view.
bool rulerShowsWhereItLies(Canvas &canvas)
{
    const QWidget *layer = rulerLayer(canvas);
    const QRect expected = canvas.widget->rulerRect().translated(canvas.widget->canvasRect().topLeft());
    if (!layer || !layer->isVisible() || layer->geometry() != expected) {
        qWarning() << "layer" << (layer ? layer->geometry() : QRect()) << "ruler" << expected;
        return false;
    }
    return true;
}

// Counts the moves and resizes of a widget.
class GeometryCounter : public QObject
{
public:
    int moves = 0;
    int resizes = 0;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        moves += event->type() == QEvent::Move ? 1 : 0;
        resizes += event->type() == QEvent::Resize ? 1 : 0;
        return QObject::eventFilter(watched, event);
    }
};

}

// Whatever moves the pages in the view, the ruler shows where it lies on its page: after a zoom,
// a page before it growing, and a page before it removed.
void TestCommands::rulerShowsWhereItLiesAfterTheViewChanges()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setRulerShown(true);
    canvas.widget->setRulerPlace({1, QPointF(300.0, 100.0), 20.0});
    QVERIFY(rulerShowsWhereItLies(canvas));

    canvas.widget->zoomTo(0.5);
    QCoreApplication::processEvents();
    QVERIFY(rulerShowsWhereItLies(canvas));

    // Taller only: the canvas grows and does not move.
    canvas.stack().push(new ChangePageSettingsCommand(&canvas.widget->editor(), 0, QSizeF(595, 1190), Qt::white, canvas.page(0).background()));
    QCoreApplication::processEvents();
    QVERIFY(rulerShowsWhereItLies(canvas));

    canvas.stack().push(new RemovePageCommand(&canvas.widget->editor(), 0));
    QCoreApplication::processEvents();
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(0));
    QVERIFY(rulerShowsWhereItLies(canvas));
}

// A zoom step moves the ruler once, not once for each thing it changes (the canvas's size, the
// scroll bars): it is painted once at its new place.
void TestCommands::rulerIsPlacedOncePerZoomStep()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.area.verticalScrollBar()->setValue(300);
    canvas.widget->setRulerShown(true);
    QWidget *layer = rulerLayer(canvas);
    QVERIFY(layer);
    GeometryCounter counter;
    layer->installEventFilter(&counter);

    canvas.widget->zoomTo(1.5); // anchored at the middle of the view: it scrolls as well
    QVERIFY(rulerShowsWhereItLies(canvas));
    QCOMPARE(counter.moves, 1);
    QCOMPARE(counter.resizes, 1);
}

// The ruler goes with its canvas: taken out of the view and deleted, it leaves nothing behind.
void TestCommands::rulerGoesWithTheCanvas()
{
    Canvas canvas{QString()};
    canvas.widget->setRulerShown(true);
    QWidget *viewport = canvas.area.viewport();
    delete canvas.widget;
    QVERIFY(viewport->findChildren<QWidget *>(Qt::FindDirectChildrenOnly).isEmpty());
    viewport->grab(); // nothing left to paint a ruler of a canvas gone
}

// The ruler stays on the page it lies on when pages are added before it or removed, and on the last
// page when its own goes.
void TestCommands::rulerFollowsPagesAddedAndRemoved()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 2));
    canvas.widget->setRulerShown(true);
    canvas.widget->setRulerPlace({1, QPointF(100, 200), 30.0});

    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 0));
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(2));
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 4));
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(2));
    canvas.stack().push(new RemovePageCommand(&canvas.widget->editor(), 0));
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(1));
    while (canvas.document().pages.size() > 1) {
        canvas.stack().push(new RemovePageCommand(&canvas.widget->editor(), canvas.document().pages.size() - 1));
    }
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(0));
    QCOMPARE(canvas.widget->rulerPlace()->pagePos, QPointF(100, 200));
    QCOMPARE(canvas.widget->rulerPlace()->angle, 30.0);
}

// Another document in the window puts the ruler away.
void TestCommands::newDocumentHidesTheRuler()
{
    MainWindow window;
    auto widget = window.findChild<Widget *>();
    QAction *ruler = actionNamed(window, u"&Ruler");
    QVERIFY(ruler);
    ruler->trigger();
    QVERIFY(widget->rulerShown());
    actionNamed(window, u"&New File")->trigger();
    QVERIFY(!widget->rulerShown());
    QVERIFY(!ruler->isChecked());
}

void TestCommands::pasteCutDelete()
{
    Canvas canvas{QString()};
    canvas.page().appendElement(strokeAt(10, 10));
    canvas.select(QRectF(0, 0, 100, 100));
    const QByteArray selected = snapshot(canvas.widget->editor().selection());

    // Cut moves the selection to the clipboard.
    canvas.widget->cut();
    QCOMPARE(canvas.widget->currentState(), State::IDLE);
    QVERIFY(canvas.widget->editor().selection().empty());
    QCOMPARE(snapshot(Widget::clipboard()), selected);
    canvas.stack().undo();
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QCOMPARE(snapshot(canvas.widget->editor().selection()), selected);

    // Delete drops the selection.
    canvas.stack().push(new DeleteCommand(&canvas.widget->editor()));
    QCOMPARE(canvas.widget->currentState(), State::IDLE);
    QVERIFY(canvas.widget->editor().selection().empty());
    canvas.stack().undo();
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QCOMPARE(snapshot(canvas.widget->editor().selection()), selected);

    // Paste replaces the current selection and selects the pasted elements.
    QInkDoc::Selection pasted;
    pasted.appendElement(strokeAt(200, 200));
    pasted.finalize();
    canvas.stack().push(new PasteCommand(&canvas.widget->editor(), pasted));
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QCOMPARE(snapshot(canvas.widget->editor().selection()), snapshot(pasted));
    canvas.stack().undo();
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QCOMPARE(snapshot(canvas.widget->editor().selection()), selected);
}

void TestCommands::undoAllRestoresDocument()
{
    // A mixed editing session, undone step by step and redone again.
    Canvas canvas(QStringLiteral("pen_button_menu.moj"));
    const QByteArray original = snapshot(canvas.document());

    canvas.stack().push(new AddElementCommand(&canvas.widget->editor(), 0, strokeAt(50, 700)));
    canvas.select(QRectF(0, 0, 300, 300));
    canvas.stack().push(new TransformSelectionCommand(&canvas.widget->editor(), 0, QTransform::fromTranslate(100, 50)));
    canvas.stack().push(new ChangeColorOfSelectionCommand(&canvas.widget->editor(), QInkDoc::green));
    canvas.stack().push(new ReleaseSelectionCommand(&canvas.widget->editor(), 0));
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    canvas.stack().push(new RemoveElementCommand(&canvas.widget->editor(), 0, 0));
    canvas.stack().push(new ChangePageSettingsCommand(&canvas.widget->editor(), 1, QSizeF(300, 200), QInkDoc::gray, canvas.page(1).background()));
    const QByteArray edited = snapshot(canvas.document());
    QVERIFY(edited != original);

    while (canvas.stack().canUndo()) {
        canvas.stack().undo();
    }
    QCOMPARE(snapshot(canvas.document()), original);
    QCOMPARE(canvas.widget->pageBuffers().size(), canvas.document().pages.size());

    while (canvas.stack().canRedo()) {
        canvas.stack().redo();
    }
    QCOMPARE(snapshot(canvas.document()), edited);
    QCOMPARE(canvas.widget->pageBuffers().size(), canvas.document().pages.size());
}

// Not an undo command, but this file has the real Widget: the text tool's editor shows the text in
// its own color on the page's background, whatever the desktop palette, so it stays legible.
void TestCommands::textEditorShowsTextColors()
{
    const QPalette original = QApplication::palette();
    QPalette dark = original;
    dark.setColor(QPalette::Base, QColor(30, 30, 30));
    dark.setColor(QPalette::Text, QColor(235, 235, 235));
    QApplication::setPalette(dark);

    Canvas canvas;
    canvas.page().setBackgroundColor(QColor(255, 250, 220));
    canvas.widget->setPenColor(QInkDoc::red);
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(120, 120)).toPoint());

    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    QVERIFY(edit->isVisible());
    edit->ensurePolished();
    const QColor text = edit->palette().color(QPalette::Text);
    const QColor base = edit->palette().color(QPalette::Base);
    QApplication::setPalette(original);
    QCOMPARE(text, QInkDoc::red);
    QCOMPARE(base, QColor(255, 250, 220));
}

// Not an undo command either: converting between canvas and page positions when the pages above
// have other heights than the page itself. The canvas stacks pages with a 10 pixel gap.
void TestCommands::pagePositionsWithMixedPageSizes()
{
    Canvas canvas{QString()};
    canvas.page(0).setHeight(400);
    QInkDoc::Page tall;
    tall.setHeight(1000);
    QInkDoc::Page shortPage;
    shortPage.setHeight(300);
    QInkDoc::Document document = canvas.document();
    document.pages.push_back(tall);
    document.pages.push_back(shortPage);
    canvas.widget->setDocument(document);
    canvas.widget->zoomTo(1.0);

    const QPointF onLastPage(30, 1460); // 400 + 10 + 1000 + 10 + 40
    QCOMPARE(canvas.widget->pageLayout().pageAt(onLastPage.y()), size_t(2));
    QCOMPARE(canvas.widget->pageLayout().toPage(onLastPage, 2), QPointF(30, 40));
    QCOMPARE(canvas.widget->pageLayout().toCanvas(QPointF(30, 40), 2), onLastPage);
}

// Not undo commands either: a pen stroke stays on the page it started on. When the pen leaves
// the page, the line ends exactly at the page edge and the pen draws nothing until it comes back.
void TestCommands::penStopsAtPageEdge_data()
{
    QTest::addColumn<QList<QPointF>>("path");
    QTest::addColumn<QPointF>("edge");
    QTest::newRow("down across the gap onto the next page") << QList<QPointF>({{100, 800}, {100, 830}, {100, 870}, {100, 900}}) << QPointF(100, 842);
    QTest::newRow("out of the side of the page") << QList<QPointF>({{500, 100}, {550, 100}, {650, 100}, {700, 150}}) << QPointF(595, 100);
}

void TestCommands::penStopsAtPageEdge()
{
    QFETCH(QList<QPointF>, path);
    QFETCH(QPointF, edge);

    Canvas canvas{QString()};
    canvas.twoPages();
    const int depth = canvas.stack().count();

    canvas.draw(path);
    QCOMPARE(canvas.widget->currentState(), State::IDLE);
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QVERIFY(canvas.page(1).elements().empty());
    const QPolygonF points = canvas.stroke(0, 0)->points;
    QCOMPARE(points.first(), path.first());
    QCOMPARE(points.last(), edge);
    for (const QPointF &point : points) {
        QVERIFY2(QRectF(0, 0, 595, 842).contains(point), qPrintable(QStringLiteral("point %1,%2 is off the page").arg(point.x()).arg(point.y())));
    }
    QCOMPARE(canvas.stack().count(), depth + 1);
}

void TestCommands::penResumesOnReturnToPage()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    const QByteArray before = snapshot(canvas.document());
    const int depth = canvas.stack().count();

    // Off the bottom of page 0, along the next page, and back up onto page 0.
    canvas.draw({{100, 800}, {100, 830}, {100, 870}, {200, 900}, {200, 830}, {200, 800}});
    QCOMPARE(canvas.page(0).elements().size(), size_t(2));
    QVERIFY(canvas.page(1).elements().empty());
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({{100, 800}, {100, 830}, {100, 842}}));
    QCOMPARE(canvas.stroke(0, 1)->points.first(), QPointF(200, 842));
    QCOMPARE(canvas.stroke(0, 1)->points.last(), QPointF(200, 800));

    // Both parts came from one pen stroke, so they are undone together.
    QCOMPARE(canvas.stack().count(), depth + 1);
    canvas.stack().undo();
    QCOMPARE(snapshot(canvas.document()), before);
}

// A pen put down off the pages (here in the 10 pixel gap below page 0, which ends at 842) draws
// on the first page it moves onto, starting at that page's edge, and then stays on that page.
void TestCommands::penDownOffPage_data()
{
    QTest::addColumn<QList<QPointF>>("path");
    QTest::addColumn<int>("pageNum");
    QTest::addColumn<QPolygonF>("points"); // on that page

    QTest::newRow("down onto the next page") << QList<QPointF>({{100, 846}, {100, 860}, {100, 900}}) << 1 << QPolygonF({{100, 0}, {100, 8}, {100, 48}});
    QTest::newRow("up onto the page above") << QList<QPointF>({{100, 846}, {100, 830}, {100, 800}}) << 0 << QPolygonF({{100, 842}, {100, 830}, {100, 800}});
    QTest::newRow("down, then back up past the gap") << QList<QPointF>({{100, 846}, {100, 900}, {100, 800}}) << 1 << QPolygonF({{100, 0}, {100, 48}, {100, 0}});
}

void TestCommands::penDownOffPage()
{
    QFETCH(QList<QPointF>, path);
    QFETCH(int, pageNum);
    QFETCH(QPolygonF, points);

    Canvas canvas{QString()};
    canvas.twoPages();
    // Show the bottom of page 0 and the top of page 1, where the pen is (only pages in view have
    // their buffers drawn).
    canvas.area.verticalScrollBar()->setValue(500);
    canvas.widget->updateAllPageBuffers(true);
    const int depth = canvas.stack().count();

    canvas.draw(path);
    QCOMPARE(canvas.page(pageNum).elements().size(), size_t(1));
    QVERIFY(canvas.page(1 - pageNum).elements().empty());
    const QPolygonF drawn = canvas.stroke(pageNum, 0)->points;
    QCOMPARE(drawn.first(), points.first());
    QCOMPARE(drawn.last(), points.last());
    QVERIFY(drawn.contains(points.at(1)));
    QCOMPARE(canvas.stack().count(), depth + 1);
}

// Ruler lines, circles and rectangles stay whole on their page (595 x 842): dragged past the
// edge, the ruler line ends where it meets the edge, the rectangle's corner stops at the edge,
// and the circle's radius stops where the circle touches the edge.
void TestCommands::shapesStayOnPage_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::addColumn<QPointF>("from");
    QTest::addColumn<QPointF>("to");
    QTest::addColumn<QPointF>("expected"); // a point the shape has

    QTest::newRow("line down across the gap") << Widget::Tool::LINE << QPointF(100, 700) << QPointF(100, 900) << QPointF(100, 842);
    QTest::newRow("line out of the corner") << Widget::Tool::LINE << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 795);
    QTest::newRow("arrow out of the corner") << Widget::Tool::ARROW << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 795);
    QTest::newRow("double arrow out of the corner") << Widget::Tool::DOUBLE_ARROW << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 795);
    QTest::newRow("rectangle out of the corner") << Widget::Tool::RECT << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 842);
    QTest::newRow("square out of the corner") << Widget::Tool::SQUARE << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 795);
    QTest::newRow("ellipse out of the corner") << Widget::Tool::ELLIPSE << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 771);
    QTest::newRow("circle past the bottom") << Widget::Tool::CIRCLE << QPointF(300, 800) << QPointF(300, 900) << QPointF(258, 800);
    QTest::newRow("triangle out of the corner") << Widget::Tool::TRIANGLE << QPointF(500, 700) << QPointF(700, 900) << QPointF(547.5, 700);
    QTest::newRow("right triangle out of the corner") << Widget::Tool::RIGHT_TRIANGLE << QPointF(500, 700) << QPointF(700, 900) << QPointF(500, 842);
    QTest::newRow("axes out of the corner") << Widget::Tool::AXES << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 700);
}

void TestCommands::everyShapeIsOneStrokeOfThePen_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::addColumn<Shape>("shape");
    QTest::newRow("line") << Widget::Tool::LINE << Shape::Line;
    QTest::newRow("arrow") << Widget::Tool::ARROW << Shape::Arrow;
    QTest::newRow("double arrow") << Widget::Tool::DOUBLE_ARROW << Shape::DoubleArrow;
    QTest::newRow("rectangle") << Widget::Tool::RECT << Shape::Rectangle;
    QTest::newRow("square") << Widget::Tool::SQUARE << Shape::Square;
    QTest::newRow("ellipse") << Widget::Tool::ELLIPSE << Shape::Ellipse;
    QTest::newRow("circle") << Widget::Tool::CIRCLE << Shape::Circle;
    QTest::newRow("triangle") << Widget::Tool::TRIANGLE << Shape::Triangle;
    QTest::newRow("right triangle") << Widget::Tool::RIGHT_TRIANGLE << Shape::RightTriangle;
    QTest::newRow("axes") << Widget::Tool::AXES << Shape::Axes;
}

void TestCommands::everyShapeIsOneStrokeOfThePen()
{
    // Each shape is one stroke in the pen's colour, width and line pattern, pressed fully all along.
    QFETCH(Widget::Tool, tool);
    QFETCH(Shape, shape);
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0); // canvas positions are page positions
    const QVector<qreal> dashed{4.0, 2.0};
    canvas.widget->setPenColor(Qt::red);
    canvas.widget->setPenWidth(3.0);
    canvas.widget->setPenPattern(dashed);
    canvas.widget->setCurrentTool(tool);
    // Every shape of this drag fits on the page, the circle around its start too.
    canvas.draw({QPointF(200, 200), QPointF(250, 225), QPointF(300, 250)});

    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    const Stroke *stroke = canvas.stroke(0, 0);
    QVERIFY(stroke);
    const QPolygonF expected = shapePoints(shape, QPointF(200, 200), QPointF(300, 250), 3.0, false);
    QCOMPARE(stroke->points.size(), expected.size());
    for (qsizetype i = 0; i < expected.size(); ++i) {
        QVERIFY2(QLineF(stroke->points.at(i), expected.at(i)).length() < 1e-6, qPrintable(QStringLiteral("point %1").arg(i)));
    }
    QCOMPARE(stroke->pressures.size(), expected.size());
    for (const qreal pressure : stroke->pressures) {
        QCOMPARE(pressure, 1.0);
    }
    QCOMPARE(stroke->color, QColor(Qt::red));
    QCOMPARE(stroke->penWidth, 3.0);
    QCOMPARE(stroke->pattern, dashed);
}

void TestCommands::shiftDrawsASquare()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0); // canvas positions are page positions
    canvas.widget->setCurrentTool(Widget::Tool::RECT);
    QTest::keyPress(canvas.widget, Qt::Key_Shift, Qt::ShiftModifier);
    const auto letGo = qScopeGuard([&canvas] {
        QTest::keyRelease(canvas.widget, Qt::Key_Shift);
    });
    QCOMPARE(qApp->queryKeyboardModifiers(), Qt::ShiftModifier);
    canvas.draw({QPointF(100, 100), QPointF(150, 125), QPointF(200, 150)});
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points, shapePoints(Shape::Square, QPointF(100, 100), QPointF(200, 150), canvas.stroke(0, 0)->penWidth, false));
}

void TestCommands::closedShapesTakeTheFill_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::addColumn<bool>("closed");
    QTest::newRow("line") << Widget::Tool::LINE << false;
    QTest::newRow("arrow") << Widget::Tool::ARROW << false;
    QTest::newRow("double arrow") << Widget::Tool::DOUBLE_ARROW << false;
    QTest::newRow("rectangle") << Widget::Tool::RECT << true;
    QTest::newRow("square") << Widget::Tool::SQUARE << true;
    QTest::newRow("ellipse") << Widget::Tool::ELLIPSE << true;
    QTest::newRow("circle") << Widget::Tool::CIRCLE << true;
    QTest::newRow("triangle") << Widget::Tool::TRIANGLE << true;
    QTest::newRow("right triangle") << Widget::Tool::RIGHT_TRIANGLE << true;
    QTest::newRow("axes") << Widget::Tool::AXES << false;
}

void TestCommands::closedShapesTakeTheFill()
{
    // The fill chosen fills the shapes that have an inside; lines, arrows and axes have none.
    QFETCH(Widget::Tool, tool);
    QFETCH(bool, closed);
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.widget->setCurrentTool(tool);
    canvas.widget->setShapeFill(128);
    canvas.draw({QPointF(200, 200), QPointF(250, 225), QPointF(300, 250)});
    canvas.widget->setShapeFill(-1);
    canvas.draw({QPointF(200, 400), QPointF(250, 425), QPointF(300, 450)});

    QCOMPARE(canvas.page(0).elements().size(), size_t(2));
    QCOMPARE(canvas.stroke(0, 0)->fill, closed ? 128 : -1);
    QCOMPARE(canvas.stroke(0, 1)->fill, -1);
}

void TestCommands::shapesStayOnPage()
{
    QFETCH(Widget::Tool, tool);
    QFETCH(QPointF, from);
    QFETCH(QPointF, to);
    QFETCH(QPointF, expected);

    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(tool);
    canvas.draw({from, (from + to) / 2, to});

    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QVERIFY(canvas.page(1).elements().empty());
    const QPolygonF points = canvas.stroke(0, 0)->points;
    bool hasExpected = false;
    for (const QPointF &point : points) {
        QVERIFY2(QRectF(0, 0, 595, 842).contains(point), qPrintable(QStringLiteral("point %1,%2 is off the page").arg(point.x()).arg(point.y())));
        hasExpected = hasExpected || QLineF(point, expected).length() < 0.01;
    }
    QVERIFY2(hasExpected, qPrintable(QStringLiteral("no point at %1,%2").arg(expected.x()).arg(expected.y())));
}

namespace
{

// A polygon tool on two pages at zoom 1, where canvas positions on page 0 are page positions.
struct PolygonCanvas : Canvas {
    PolygonCanvas()
        : Canvas(QString())
    {
        twoPages();
        widget->setCurrentTool(Widget::Tool::POLYGON);
    }

    void tap(QPointF pos)
    {
        pen(QEvent::MouseButtonPress, pos);
        pen(QEvent::MouseButtonRelease, pos);
    }
};

}

void TestCommands::polygonClosesOnTheFirstCorner()
{
    PolygonCanvas canvas;
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.tap({200, 200});
    QVERIFY(canvas.page(0).elements().empty());
    canvas.tap({103, 102}); // near the first corner
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({QPointF(100, 100), QPointF(200, 100), QPointF(200, 200), QPointF(100, 100)}));
    QCOMPARE(canvas.stroke(0, 0)->pressures, QVector<qreal>(4, 1.0));
    canvas.stack().undo();
    QVERIFY(canvas.page(0).elements().empty());
    // The next tap starts a new polygon.
    canvas.tap({300, 300});
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QVERIFY(canvas.page(0).elements().empty());
}

void TestCommands::polygonTakesTheFillOnlyClosed()
{
    PolygonCanvas canvas;
    canvas.widget->setShapeFill(255);
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.tap({200, 200});
    canvas.tap({103, 102}); // closes it
    canvas.tap({300, 300});
    canvas.tap({400, 300});
    canvas.widget->setCurrentTool(Widget::Tool::PEN); // keeps it open
    QCOMPARE(canvas.page(0).elements().size(), size_t(2));
    QCOMPARE(canvas.stroke(0, 0)->fill, 255);
    QCOMPARE(canvas.stroke(0, 1)->fill, -1);
}

void TestCommands::polygonLeftOpenIsKeptWhenTheToolChanges()
{
    PolygonCanvas canvas;
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.tap({200, 200});
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({QPointF(100, 100), QPointF(200, 100), QPointF(200, 200)}));
}

void TestCommands::polygonLeftOpenIsKeptWhenEditingFinishes()
{
    // As before the document is saved, replaced or the window closed.
    PolygonCanvas canvas;
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.widget->finishEditing();
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({QPointF(100, 100), QPointF(200, 100)}));
}

void TestCommands::polygonOfOneCornerLeavesNothing()
{
    PolygonCanvas canvas;
    canvas.tap({100, 100});
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QVERIFY(canvas.page(0).elements().empty());
}

void TestCommands::polygonNeedsThreeCornersToClose()
{
    // Near the first corner with only two, a tap would draw back over the same line: it adds nothing.
    PolygonCanvas canvas;
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.tap({102, 101});
    QVERIFY(canvas.page(0).elements().empty());
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({QPointF(100, 100), QPointF(200, 100)}));
}

void TestCommands::polygonShowsBetweenTaps()
{
    PolygonCanvas canvas;
    canvas.tap({100, 300});
    canvas.tap({300, 300});
    const CanvasPicture image = pictureOfAll(*canvas.widget);
    const qreal scale = image.devicePixelRatio();
    const QColor page = canvas.page(0).backgroundColor();
    QVERIFY(image.pixelColor((QPointF(200, 300) * scale).toPoint()) != page); // the first edge
    QCOMPARE(image.pixelColor((QPointF(200, 320) * scale).toPoint()), page); // beside it
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    // Ended, it is a stroke on the page, shown as the others are.
    QVERIFY(pictureOfAll(*canvas.widget).pixelColor((QPointF(200, 300) * scale).toPoint()) != page);
}

void TestCommands::polygonOnAnotherPageStartsAgain()
{
    // A polygon stays on its page: a tap on another ends it, open, and starts a new one there.
    PolygonCanvas canvas;
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.tap({100, 900}); // page 1
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({QPointF(100, 100), QPointF(200, 100)}));
    canvas.tap({200, 900});
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QCOMPARE(canvas.page(1).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(1, 0)->points, QPolygonF({QPointF(100, 48), QPointF(200, 48)}));
}

void TestCommands::polygonPendingIsUndoneWhole()
{
    // Undo while corners wait ends the polygon first and undoes it whole: the page it is on stays,
    // and nothing waits on a page undo could take away.
    PolygonCanvas canvas;
    canvas.tap({100, 900}); // page 1, which the last command on the stack added
    canvas.tap({200, 900});
    canvas.widget->undo();
    QCOMPARE(canvas.document().pages.size(), size_t(2));
    QVERIFY(canvas.page(1).elements().empty());
    canvas.widget->undo(); // now page 1 goes
    QCOMPARE(canvas.document().pages.size(), size_t(1));
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    // Redo, while corners wait, ends them too.
    canvas.widget->setCurrentTool(Widget::Tool::POLYGON);
    canvas.stack().undo();
    canvas.tap({300, 300});
    canvas.tap({400, 300});
    canvas.widget->redo();
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({QPointF(300, 300), QPointF(400, 300)}));
}

void TestCommands::squareShapesStaySquareAtThePageEdge_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::addColumn<bool>("shift");
    QTest::newRow("square") << Widget::Tool::SQUARE << false;
    QTest::newRow("rectangle with shift") << Widget::Tool::RECT << true;
    QTest::newRow("ellipse with shift") << Widget::Tool::ELLIPSE << true;
}

void TestCommands::squareShapesStaySquareAtThePageEdge()
{
    // Dragged past the page's corner, a square stays square and a circle round, as large as the
    // page has room for: 95 across from x 500 to the edge at 595.
    QFETCH(Widget::Tool, tool);
    QFETCH(bool, shift);
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(tool);
    if (shift) {
        QTest::keyPress(canvas.widget, Qt::Key_Shift, Qt::ShiftModifier);
    }
    const auto letGo = qScopeGuard([&canvas, shift] {
        if (shift) {
            QTest::keyRelease(canvas.widget, Qt::Key_Shift);
        }
    });
    canvas.draw({QPointF(500, 700), QPointF(600, 800), QPointF(700, 900)});
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    const QRectF box = canvas.stroke(0, 0)->points.boundingRect();
    QVERIFY2(qAbs(box.width() - 95.0) < 1e-6 && qAbs(box.height() - 95.0) < 1e-6, qPrintable(QStringLiteral("%1 x %2").arg(box.width()).arg(box.height())));
    QVERIFY(QRectF(0, 0, 595, 842).contains(box));
}

void TestCommands::otherPagesStayVisibleWhileDrawing()
{
    // While the pen is down, a repaint of the canvas (here: grabbing all of it) shows every
    // page, not only the one being drawn on. The view shows the bottom of page 0 and the top
    // of page 1 (only visible pages have their buffers drawn).
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.page(1).setBackgroundColor(QInkDoc::yellow);
    canvas.area.verticalScrollBar()->setValue(500);
    canvas.widget->updateAllPageBuffers(true);

    canvas.pen(QEvent::MouseButtonPress, {100, 800});
    canvas.pen(QEvent::MouseMove, {100, 830});
    canvas.pen(QEvent::MouseMove, {100, 900});
    QCOMPARE(canvas.widget->currentState(), State::DRAWING);
    const CanvasPicture image = pictureOfAll(*canvas.widget);
    canvas.pen(QEvent::MouseButtonRelease, {100, 900});

    const qreal scale = image.devicePixelRatio(); // the image has device pixels
    QCOMPARE(image.pixelColor((QPointF(100, 900) * scale).toPoint()), QInkDoc::yellow); // under the pen
    QCOMPARE(image.pixelColor((QPointF(300, 1050) * scale).toPoint()), QInkDoc::yellow); // away from the pen
}

void TestCommands::dragTheSelection()
{
    // The pen moves the selection by its middle, stretches it by an edge and turns it by its
    // rotate handle, whatever the tool; each drag ends with the selection still shown.
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.draw({{100, 200}, {150, 200}, {200, 200}});
    canvas.select(QRectF(90, 190, 120, 20));
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QInkDoc::Selection &selection = canvas.widget->editor().selection();
    const auto line = [&]() {
        return dynamic_cast<const Stroke *>(selection.elements().at(0).get())->points.boundingRect();
    };
    const auto drag = [&](QPointF from, QPointF to) {
        canvas.pen(QEvent::MouseButtonPress, from);
        canvas.pen(QEvent::MouseMove, (from + to) / 2);
        canvas.pen(QEvent::MouseMove, to);
        canvas.pen(QEvent::MouseButtonRelease, to);
    };
    using GrabZone = QInkDoc::Selection::GrabZone;

    // By the middle, 50 right and 30 down.
    QRectF box = selection.boundingRect();
    QCOMPARE(selection.grabZone(box.center(), 1.0), GrabZone::Move);
    drag(box.center(), box.center() + QPointF(50, 30));
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QCOMPARE(line(), QRectF(150, 230, 100, 0));

    // Each is an undo step.
    canvas.widget->undo();
    QCOMPARE(line(), QRectF(100, 200, 100, 0));
    canvas.widget->redo();
    // Away and back to where it began, or its handles only tapped: nothing to undo.
    const int steps = canvas.stack().count();
    box = selection.boundingRect();
    canvas.pen(QEvent::MouseButtonPress, box.center());
    canvas.pen(QEvent::MouseMove, box.center() + QPointF(40, 40));
    canvas.pen(QEvent::MouseMove, box.center());
    canvas.pen(QEvent::MouseButtonRelease, box.center());
    QCOMPARE(line(), QRectF(150, 230, 100, 0));
    for (const QPointF at : {box.center(), QPointF(box.right() + 5, box.center().y()), QPointF(box.center().x(), box.top() - 30)}) {
        canvas.pen(QEvent::MouseButtonPress, at);
        canvas.pen(QEvent::MouseButtonRelease, at);
        QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    }
    QCOMPARE(line(), QRectF(150, 230, 100, 0));
    QCOMPARE(canvas.stack().count(), steps);

    // By the right edge, 100 further right: the selection's box, and the line in it, stretch from
    // the box's left side.
    box = selection.boundingRect();
    const qreal stretch = (box.width() + 100) / box.width();
    const QPointF rightEdge(box.right() + 5, box.center().y());
    QCOMPARE(selection.grabZone(rightEdge, 1.0), GrabZone::Right);
    drag(rightEdge, rightEdge + QPointF(100, 0));
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QCOMPARE(line().left(), box.left() + (150 - box.left()) * stretch);
    QCOMPARE(line().width(), 100 * stretch);

    // By the rotate handle above the middle, a quarter turn: the line stands upright.
    box = selection.boundingRect();
    const QPointF handle(box.center().x(), box.top() - 30);
    QCOMPARE(selection.grabZone(handle, 1.0), GrabZone::Rotate);
    drag(handle, box.center() + QPointF(100, 0));
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QVERIFY(canvas.widget->statusText().isEmpty());
    QVERIFY2(line().width() < 1 && qAbs(line().height() - 100 * stretch) < 1, qPrintable(QStringLiteral("%1 x %2").arg(line().width()).arg(line().height())));
}

void TestCommands::turnedSelectionKeepsItsBox()
{
    // A quarter turn by the rotate handle turns the selection's box with it: the handle stays
    // beside the line, where the pen left it, and the box's end stretches the line along itself.
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.draw({{100, 200}, {150, 200}, {200, 200}});
    canvas.select(QRectF(90, 190, 120, 20));
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QInkDoc::Selection &selection = canvas.widget->editor().selection();
    const auto line = [&]() {
        return dynamic_cast<const Stroke *>(selection.elements().at(0).get())->points.boundingRect();
    };
    const auto drag = [&](QPointF from, QPointF to) {
        canvas.pen(QEvent::MouseButtonPress, from);
        canvas.pen(QEvent::MouseMove, (from + to) / 2);
        canvas.pen(QEvent::MouseMove, to);
        canvas.pen(QEvent::MouseButtonRelease, to);
    };
    using GrabZone = QInkDoc::Selection::GrabZone;

    const QRectF box = selection.boundingRect();
    const QPointF center = box.center();
    drag(QPointF(center.x(), box.top() - 30), center + QPointF(100, 0));
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QCOMPARE(selection.boxAngle(), 90.0);
    const QSizeF size = selection.boxRect().size();
    QCOMPARE(size, box.size());
    QCOMPARE(selection.grabZone(center + QPointF(size.height() / 2 + 30, 0), 1.0), GrabZone::Rotate);
    // Where the handle was is inside the upright box now.
    QCOMPARE(selection.grabZone(QPointF(center.x(), box.top() - 30), 1.0), GrabZone::Move);

    // The box's right end is at the bottom now: 50 down stretches the line downwards.
    const QRectF upright = line();
    const QPointF end = center + QPointF(0, size.width() / 2 + 5);
    QCOMPARE(selection.grabZone(end, 1.0), GrabZone::Right);
    drag(end, end + QPointF(0, 50));
    QCOMPARE(selection.boxAngle(), 90.0);
    // Stretched from the box's other end, the top, as an upright box is from its left side.
    const qreal stretch = (size.width() + 50) / size.width();
    const qreal boxTop = center.y() - size.width() / 2;
    QVERIFY2(line().width() < 1, qPrintable(QString::number(line().width())));
    QVERIFY2(qAbs(line().top() - (boxTop + (upright.top() - boxTop) * stretch)) < 0.5, qPrintable(QString::number(line().top())));
    QVERIFY2(qAbs(line().height() - upright.height() * stretch) < 0.5, qPrintable(QString::number(line().height())));
}

void TestCommands::textGoesOnThePageItWasStartedOn()
{
    // Text stays on the page it was started on when the tap that ends editing is on another page.
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    canvas.pen(QEvent::MouseButtonPress, {100, 700});
    canvas.pen(QEvent::MouseButtonRelease, {100, 700});
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    edit->setPlainText(QStringLiteral("Hello"));

    canvas.pen(QEvent::MouseButtonPress, {100, 900}); // on page 1
    canvas.pen(QEvent::MouseButtonRelease, {100, 900});
    QVERIFY(!edit->isVisible());
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QVERIFY(canvas.page(1).elements().empty());
}

void TestCommands::textIsOneUndoStep()
{
    // Writing new text, and editing text, are one undo step each.
    QTest::failOnWarning(QRegularExpression(QStringLiteral("endMacro")));
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    const auto tap = [&](QPointF pos) {
        canvas.pen(QEvent::MouseButtonPress, pos);
        canvas.pen(QEvent::MouseButtonRelease, pos);
    };
    const auto text = [&]() {
        return dynamic_cast<const QInkDoc::Text *>(canvas.page(0).elements().at(0).get())->m_text;
    };

    const int depth = canvas.stack().count();
    tap({100, 100});
    edit->setPlainText(QStringLiteral("Hello"));
    tap({400, 400});
    QCOMPARE(canvas.stack().count(), depth + 1);
    QCOMPARE(text(), QStringLiteral("Hello"));

    tap({105, 100}); // on the text
    QVERIFY(edit->isVisible());
    QCOMPARE(edit->toPlainText(), QStringLiteral("Hello"));
    edit->setPlainText(QStringLiteral("Hello again"));
    tap({400, 400});
    QCOMPARE(canvas.stack().count(), depth + 2);
    QCOMPARE(text(), QStringLiteral("Hello again"));

    canvas.stack().undo();
    QCOMPARE(text(), QStringLiteral("Hello"));
    canvas.stack().undo();
    QVERIFY(canvas.page(0).elements().empty());
}

// Adding or removing pages while text is being written first puts the text on its page, so that it
// does not end up on a page that moved or is gone.
void TestCommands::pageChangesEndTextEditing_data()
{
    QTest::addColumn<QString>("change");
    QTest::addColumn<size_t>("pages");
    QTest::addColumn<size_t>("textPage");

    QTest::newRow("remove the page") << QStringLiteral("remove") << size_t(1) << size_t(1);
    QTest::newRow("add a page before") << QStringLiteral("before") << size_t(3) << size_t(2);
    QTest::newRow("add a page at the beginning") << QStringLiteral("beginning") << size_t(3) << size_t(2);
    QTest::newRow("add a page after") << QStringLiteral("after") << size_t(3) << size_t(1);
}

void TestCommands::pageChangesEndTextEditing()
{
    QFETCH(QString, change);
    QFETCH(size_t, pages);
    QFETCH(size_t, textPage);

    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->pageLast();
    QCOMPARE(canvas.widget->currentPage(), size_t(1));
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    const QPointF onPage1(100, canvas.widget->pageLayout().pageTop(1) + 100);
    canvas.pen(QEvent::MouseButtonPress, onPage1);
    canvas.pen(QEvent::MouseButtonRelease, onPage1);
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    edit->setPlainText(QStringLiteral("Hello"));

    if (change == u"remove") {
        canvas.widget->pageRemove();
    } else if (change == u"before") {
        canvas.widget->pageAddBefore();
    } else if (change == u"beginning") {
        canvas.widget->pageAddBeginning();
    } else {
        canvas.widget->pageAddAfter();
    }

    QVERIFY(!edit->isVisible());
    QCOMPARE(canvas.widget->currentState(), State::IDLE);
    QVERIFY(canvas.widget->inputEnabled());
    QCOMPARE(canvas.document().pages.size(), pages);
    if (change == u"remove") {
        canvas.stack().undo(); // the page comes back with the text
    }
    QCOMPARE(canvas.page(textPage).elements().size(), size_t(1));

    // The next tap works as usual.
    canvas.pen(QEvent::MouseButtonPress, {100, 100});
    canvas.pen(QEvent::MouseButtonRelease, {100, 100});
    QVERIFY(edit->isVisible());
}

// Removing the page of the selection first puts the selection back on it.
void TestCommands::removingThePageOfTheSelection()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->pageLast();
    canvas.page(1).appendElement(strokeAt(100, 100));
    QInkDoc::Selection selection;
    selection.setPageNum(1);
    selection.setSelectionPolygon(QPolygonF(QRectF(0, 0, 500, 500)));
    canvas.stack().push(new CreateSelectionCommand(&canvas.widget->editor(), 1, selection));
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);

    canvas.widget->pageRemove();
    QCOMPARE(canvas.widget->currentState(), State::IDLE);
    QCOMPARE(canvas.document().pages.size(), size_t(1));
    canvas.pen(QEvent::MouseButtonPress, {100, 100});
    canvas.pen(QEvent::MouseButtonRelease, {100, 100});

    canvas.stack().undo(); // the stroke just drawn
    canvas.stack().undo(); // the page comes back, with the stroke that was selected on it
    QCOMPARE(canvas.document().pages.size(), size_t(2));
    QCOMPARE(canvas.page(1).elements().size(), size_t(1));
}

// Saving while a text is being changed saves the text as it is.
void TestCommands::savingEndsTextEditing()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("text.qink"));
    {
        QInkDoc::Document document;
        QInkDoc::Text text;
        text.m_text = QStringLiteral("Hello");
        text.m_font.setPointSizeF(12);
        text.m_transform = QTransform::fromTranslate(100, 100);
        document.pages.edit(0).appendElement(text.clone());
        QVERIFY(document.saveQInk(fileName));
    }

    MainWindow window;
    QVERIFY(window.loadFile(fileName));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto widget = window.findChild<Widget *>();
    window.setTool(Widget::Tool::TEXT);
    const QPointF onText = widget->pageLayout().toCanvas(widget->editor().document().pages[0].elements().at(0)->boundingRect().center(), 0);
    for (QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,
                          onWidget(*widget, onText),
                          widget->toGlobal(onText),
                          Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                          Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    }
    auto edit = widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    edit->setPlainText(QStringLiteral("Hello again"));

    QVERIFY(window.saveFile());
    window.waitForSaves();
    QVERIFY(!edit->isVisible());
    QInkDoc::Document saved;
    QVERIFY(saved.loadQInk(fileName));
    QCOMPARE(saved.pages[0].elements().size(), size_t(1));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(saved.pages[0].elements().at(0).get())->m_text, QStringLiteral("Hello again"));
}

void TestCommands::backgroundOpenReadsOffTheMainThread()
{
    QWidget window;
    window.show();
    QThread *readOn = nullptr;
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QVERIFY(opening.run({}, [&readOn](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &) {
        readOn = QThread::currentThread();
        return true;
    }));
    QVERIFY(readOn);
    QVERIFY(readOn != qApp->thread());
    QVERIFY(!opening.run({}, [](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &) {
        return false;
    }));
}

// A file there is no memory for is given up, and nothing else: the next one is read.
void TestCommands::backgroundOpenWithoutMemoryGivesUp()
{
    QWidget window;
    window.show();
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QVERIFY(!opening.run({}, [](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &) -> bool {
        throw std::bad_alloc();
    }));
    QVERIFY(opening.outOfMemory());
    QVERIFY(!opening.cancelled());
    QVERIFY(opening.run({}, [](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &) {
        return true;
    }));
    QVERIFY(!opening.outOfMemory());
}

// The password is asked on the main thread, where windows are, and reaches the reading thread.
void TestCommands::backgroundOpenAsksOnTheMainThread()
{
    QWidget window;
    window.show();
    QThread *askedOn = nullptr;
    const QInkDoc::Pdf::PasswordPrompt prompt = [&askedOn](const QString &, bool) -> std::optional<QByteArray> {
        askedOn = QThread::currentThread();
        return QByteArray("secret");
    };
    std::optional<QByteArray> given;
    BackgroundOpen opening(&window, QStringLiteral("locked.pdf"));
    QVERIFY(opening.run(prompt, [&given](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &ask) {
        given = ask(QStringLiteral("locked.pdf"), false);
        return true;
    }));
    QCOMPARE(askedOn, qApp->thread());
    QCOMPARE(given, std::optional<QByteArray>(QByteArray("secret")));
}

void TestCommands::backgroundOpenCancels()
{
    QWidget window;
    window.show();
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QTimer::singleShot(50, &window, [&opening] {
        opening.cancel();
    });
    QVERIFY(!opening.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        while (!progress.cancelled()) {
            QThread::msleep(5);
        }
        return false;
    }));
    QVERIFY(opening.cancelled());
}

// Cancel pressed as an export ends, too late to stop it: the files are written, and the export
// says so, not that it was cancelled.
void TestCommands::backgroundExportFinishedCountsOverCancel()
{
    QWidget window;
    window.show();
    BackgroundOpen exporting(&window, QStringLiteral("out.pdf"), BackgroundOpen::Purpose::Export);
    QTimer::singleShot(50, &window, [&exporting] {
        exporting.cancel();
    });
    QVERIFY(exporting.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        while (!progress.cancelled()) {
            QThread::msleep(5);
        }
        return true; // past the last point it could stop at
    }));
    QVERIFY(!exporting.cancelled());

    // Opening a file is different: cancelled, nothing is opened, whatever was read.
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QTimer::singleShot(50, &window, [&opening] {
        opening.cancel();
    });
    opening.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        while (!progress.cancelled()) {
            QThread::msleep(5);
        }
        return true;
    });
    QVERIFY(opening.cancelled());
}

// A file read slowly shows its progress, named, within the window; one read at once never does.
namespace
{

// When progress dialogs show and hide, from the moment it is made; not the one that says that a
// cancelled reading is stopping.
class ProgressWatch : public QObject
{
public:
    ProgressWatch()
    {
        clock.start();
        qApp->installEventFilter(this);
    }
    ~ProgressWatch() override
    {
        qApp->removeEventFilter(this);
    }
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if ((event->type() == QEvent::Show || event->type() == QEvent::Hide) && qobject_cast<QProgressDialog *>(watched)
            && watched->objectName() != u"stopping") {
            events.append({event->type(), clock.elapsed()});
        }
        return false;
    }
    // How long the dialog showed the first time; -1 if it never did, or never hid.
    qint64 firstShownFor() const
    {
        for (qsizetype i = 0; i + 1 < events.size(); ++i) {
            if (events[i].first == QEvent::Show && events[i + 1].first == QEvent::Hide) {
                return events[i + 1].second - events[i].second;
            }
        }
        return -1;
    }
    QElapsedTimer clock;
    QList<std::pair<QEvent::Type, qint64>> events;
};

}

// A password is asked over the progress dialog: shown first, so that the prompt opens above it.
void TestCommands::backgroundOpenShowsProgressBeforeAskingAPassword()
{
    QWidget window;
    window.show();
    bool progressShown = false;
    const QInkDoc::Pdf::PasswordPrompt prompt = [&](const QString &, bool) -> std::optional<QByteArray> {
        for (QProgressDialog *dialog : window.findChildren<QProgressDialog *>()) {
            progressShown = progressShown || dialog->isVisible();
        }
        return QByteArray("secret");
    };
    BackgroundOpen opening(&window, QStringLiteral("locked.pdf"));
    QVERIFY(opening.run(prompt, [](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &ask) {
        return ask(QStringLiteral("locked.pdf"), false).has_value();
    }));
    QVERIFY(progressShown);
}

// Once shown, the dialog stays long enough to be read, not a flash.
void TestCommands::backgroundOpenShowsProgressLongEnoughToRead()
{
    QWidget window;
    window.show();
    ProgressWatch watch;
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QVERIFY(opening.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        for (int step = 1; step <= 15; ++step) {
            QThread::msleep(40);
            progress.report(step / 15.0);
        }
        return true;
    }));
    const qint64 shownFor = watch.firstShownFor();
    if (!watch.events.isEmpty()) { // a slow machine may not have shown it at all
        QVERIFY2(shownFor >= 250, qPrintable(QString::number(shownFor)));
    }
}

// After Cancel the dialog does not come back while the reading comes to its stop.
void TestCommands::backgroundOpenStaysHiddenAfterCancel()
{
    QWidget window;
    window.show();
    ProgressWatch watch;
    std::optional<qint64> cancelledAt;
    QTimer::singleShot(800, &window, [&] {
        for (QProgressDialog *dialog : window.findChildren<QProgressDialog *>()) {
            if (auto *cancel = dialog->findChild<QPushButton *>(); cancel && dialog->isVisible()) {
                cancelledAt = watch.clock.elapsed();
                cancel->click();
            }
        }
    });
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QVERIFY(!opening.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        // Reports on for a while after Cancel, as a reader does until its next check.
        for (int step = 1; step <= 50; ++step) {
            QThread::msleep(30);
            progress.report(step / 50.0);
        }
        return !progress.cancelled();
    }));
    QVERIFY(cancelledAt);
    for (const auto &[type, at] : watch.events) {
        QVERIFY2(!(type == QEvent::Show && at > *cancelledAt), qPrintable(QString::number(at)));
    }
}

void TestCommands::backgroundOpenShowsProgressOnlyWhenSlow()
{
    QWidget window;
    window.show();
    const auto visibleDialog = [&window]() -> QProgressDialog * {
        for (QProgressDialog *dialog : window.findChildren<QProgressDialog *>()) {
            if (dialog->isVisible()) {
                return dialog;
            }
        }
        return nullptr;
    };
    bool seen = false;
    QString label;
    QTimer probe;
    probe.setInterval(10);
    QObject::connect(&probe, &QTimer::timeout, &window, [&] {
        if (QProgressDialog *dialog = visibleDialog()) {
            seen = true;
            label = dialog->labelText();
        }
    });
    probe.start();

    BackgroundOpen quick(&window, QStringLiteral("quick.qink"));
    QVERIFY(quick.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        progress.report(1.0);
        return true;
    }));
    QTest::qWait(BackgroundOpen::ShowAfterMilliseconds + 200); // nothing shows later either
    QVERIFY(!seen);

    BackgroundOpen slow(&window, QStringLiteral("slow.qink"));
    QVERIFY(slow.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        for (int step = 1; step <= 20; ++step) {
            QThread::msleep(40);
            progress.report(step / 20.0);
        }
        return true;
    }));
    QVERIFY(seen);
    QVERIFY2(label.contains(QStringLiteral("slow.qink")), qPrintable(label));
    QVERIFY(!visibleDialog()); // gone once read
}

// A picture dropped while text is being written is not taken, as a paste is not.
void TestCommands::dropWaitsForTextEditing()
{
    Canvas canvas{QString()};
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    canvas.pen(QEvent::MouseButtonPress, {100, 100});
    canvas.pen(QEvent::MouseButtonRelease, {100, 100});
    QCOMPARE(canvas.widget->currentState(), State::TEXTING);

    QImage picture(20, 20, QImage::Format_RGB32);
    picture.fill(Qt::red);
    QMimeData mimeData;
    mimeData.setImageData(picture);
    const auto enter = dragEnter(onWidget(*canvas.widget, QPointF(300, 300)), &mimeData);
    QApplication::sendEvent(canvas.widget, enter.get());
    QVERIFY(!enter->isAccepted());
    QDropEvent drop(onWidget(*canvas.widget, QPointF(300, 300)), Qt::CopyAction, &mimeData, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(canvas.widget, &drop);
    QCOMPARE(canvas.widget->currentState(), State::TEXTING);
    QVERIFY(!canvas.widget->editor().isSelectionShown());
}

// A photo its camera stored sideways (EXIF orientation 6) is dropped as the upright picture it
// is: where and as large as a picture stored upright.
void TestCommands::droppedPhotoLiesUpright()
{
    QTemporaryDir folder;
    QImage sideways(80, 40, QImage::Format_RGB32);
    sideways.fill(Qt::red);
    QFile photo(folder.filePath(QStringLiteral("photo.jpg")));
    QVERIFY(photo.open(QIODevice::WriteOnly));
    photo.write(jpegWithOrientation(sideways, 6));
    photo.close();
    QImage upright(40, 80, QImage::Format_RGB32);
    upright.fill(Qt::red);
    const QString uprightFile = folder.filePath(QStringLiteral("upright.png"));
    QVERIFY(upright.save(uprightFile));

    const auto dropped = [](const QString &file) {
        Canvas canvas{QString()};
        canvas.widget->zoomTo(1.0);
        QMimeData mimeData;
        mimeData.setUrls({QUrl::fromLocalFile(file)});
        const auto enter = dragEnter(onWidget(*canvas.widget, QPointF(300, 300)), &mimeData);
        QApplication::sendEvent(canvas.widget, enter.get());
        QDropEvent drop(onWidget(*canvas.widget, QPointF(300, 300)), Qt::CopyAction, &mimeData, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(canvas.widget, &drop);
        return canvas.widget->editor().selection().boundingRect();
    };
    const QRectF fromPhoto = dropped(photo.fileName());
    QVERIFY(fromPhoto.isValid());
    QCOMPARE(fromPhoto, dropped(uprightFile));
}

// A file that is no picture, whatever it is called, changes nothing: what was selected stays so,
// there is no undo step, and the user is told which file it was.
void TestCommands::droppedPictureSnapsToTheGrid()
{
    // Its corner lies on the grid, on the point nearest to where it lies without snapping: with its
    // middle where it was dropped.
    const auto dropped = [](bool snap) {
        Canvas canvas{QString()};
        canvas.widget->zoomTo(1.0);
        if (snap) {
            canvas.widget->toggleSnapToGrid();
        }
        QImage picture(80, 40, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QMimeData mimeData;
        mimeData.setImageData(picture);
        const auto enter = dragEnter(onWidget(*canvas.widget, QPointF(303, 208)), &mimeData);
        QApplication::sendEvent(canvas.widget, enter.get());
        QDropEvent drop(onWidget(*canvas.widget, QPointF(303, 208)), Qt::CopyAction, &mimeData, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(canvas.widget, &drop);
        const QInkDoc::Selection &selection = canvas.widget->editor().selection();
        return selection.empty() ? QRectF() : selection.elements().front()->boundingRect();
    };
    const QRectF free = dropped(false);
    const QRectF snapped = dropped(true);
    QCOMPARE(free.size(), QSizeF(40, 20));
    QCOMPARE(snapped.size(), free.size());
    QVERIFY(QLineF(free.center(), QPointF(303, 208)).length() < 1.0);

    constexpr qreal Grid = 5.0 * 72.0 / 25.4;
    const QPointF nearest(std::round(free.left() / Grid) * Grid, std::round(free.top() / Grid) * Grid);
    QVERIFY2(QLineF(snapped.topLeft(), nearest).length() < 0.01,
             qPrintable(QStringLiteral("%1, %2 grid cells").arg(snapped.left() / Grid).arg(snapped.top() / Grid)));
}

void TestCommands::dropOfNoPictureChangesNothing()
{
    QTemporaryDir folder;
    const QString name = folder.filePath(QStringLiteral("holiday.png"));
    QFile file(name);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("not a picture");
    file.close();
    Window w;
    w.widget->zoomTo(1.0);
    w.draw(100);
    w.widget->selectAll();
    QVERIFY(w.widget->editor().isSelectionShown());
    const int steps = w.widget->editor().undoStack().count();

    QMimeData mimeData;
    mimeData.setUrls({QUrl::fromLocalFile(name)});
    QDropEvent drop(onWidget(*w.widget, QPointF(300, 300)), Qt::CopyAction, &mimeData, Qt::LeftButton, Qt::NoModifier);
    drop.ignore();
    const auto enter = dragEnter(onWidget(*w.widget, QPointF(300, 300)), &mimeData);
    QApplication::sendEvent(w.widget, enter.get()); // a drop goes to where the drag is
    QString told;
    const auto answering = answerModals({[&told](QWidget *modal) {
        auto *box = qobject_cast<QMessageBox *>(modal);
        QVERIFY2(box, modal->metaObject()->className());
        told = box->text();
        box->button(QMessageBox::Ok)->click();
    }});
    QApplication::sendEvent(w.widget, &drop);
    QVERIFY(told.isEmpty()); // not while the drop goes on
    QTRY_VERIFY(told.contains(QStringLiteral("holiday.png")));
    QVERIFY(!drop.isAccepted());
    QCOMPARE(w.widget->editor().undoStack().count(), steps);
    QVERIFY(w.widget->editor().isSelectionShown());
    QCOMPARE(w.widget->editor().selection().elements().size(), size_t(1));
}

void TestCommands::tooLargePictureIsMadeSmallerAndSaysSo()
{
    QTemporaryDir folder;
    QImage large(70000, 10, QImage::Format_RGB32);
    large.fill(Qt::red);
    const QString name = folder.filePath(QStringLiteral("large.png"));
    QVERIFY(large.save(name));
    for (const bool pasted : {true, false}) {
        Window w;
        QString told;
        const auto answering = answerModals({[&told](QWidget *modal) {
            auto *box = qobject_cast<QMessageBox *>(modal);
            QVERIFY2(box, modal->metaObject()->className());
            told = box->text();
            box->button(QMessageBox::Ok)->click();
        }});
        if (pasted) {
            QGuiApplication::clipboard()->setImage(large);
            w.widget->pasteImage();
        } else {
            QMimeData mimeData;
            mimeData.setUrls({QUrl::fromLocalFile(name)});
            const auto enter = dragEnter(onWidget(*w.widget, QPointF(300, 300)), &mimeData);
            QApplication::sendEvent(w.widget, enter.get());
            QDropEvent drop(onWidget(*w.widget, QPointF(300, 300)), Qt::CopyAction, &mimeData, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(w.widget, &drop);
        }
        QTRY_VERIFY(!told.isEmpty());
        const QLocale locale;
        QVERIFY2(told.contains(locale.toString(70000)) && told.contains(locale.toString(65500)), qPrintable(told));
        const auto elements = w.widget->editor().selection().elements();
        QCOMPARE(elements.size(), size_t(1));
        QCOMPARE(dynamic_cast<const QInkDoc::Image *>(elements.at(0).get())->m_image.size(), QSize(65500, 9));
        w.widget->editor().undoStack().setClean(); // nothing to ask when the window goes
    }
    QGuiApplication::clipboard()->clear();
}

// A window cloned while text is being written shows the document without the text editor, ready
// to be drawn on.
void TestCommands::cloneOfWindowWritingText()
{
    Canvas first{QString()};
    first.widget->setCurrentTool(Widget::Tool::TEXT);
    first.pen(QEvent::MouseButtonPress, {100, 100});
    first.pen(QEvent::MouseButtonRelease, {100, 100});
    QCOMPARE(first.widget->currentState(), State::TEXTING);

    Canvas second{QString()};
    second.widget->cloneFrom(*first.widget);
    QCOMPARE(second.widget->currentState(), State::IDLE);
    QCOMPARE(first.widget->currentState(), State::TEXTING);
}

// Every edit of an unchanged document makes it modified, so that closing the window asks to save
// it, and undoing the edit makes it unmodified again.
void TestCommands::editsMarkTheDocumentModified_data()
{
    QTest::addColumn<QString>("edit");
    for (const char *edit : {"draw", "delete", "cut", "to the back", "color", "width", "pattern", "font", "rotate", "move", "add page", "paste"}) {
        QTest::newRow(edit) << QString::fromLatin1(edit);
    }
}

void TestCommands::editsMarkTheDocumentModified()
{
    QFETCH(QString, edit);

    Canvas canvas;
    QInkDoc::Editor &editor = canvas.widget->editor();
    QVERIFY(!editor.isModified());
    const int clean = canvas.stack().index();
    const auto select = [&] {
        canvas.select(QRectF(0, 0, 600, 800));
        QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    };

    if (edit == u"draw") {
        canvas.widget->zoomTo(1.0);
        canvas.draw({{100, 100}, {200, 150}});
    } else if (edit == u"delete") {
        select();
        canvas.widget->deleteSlot();
    } else if (edit == u"cut") {
        select();
        canvas.widget->cut();
    } else if (edit == u"to the back") {
        select();
        canvas.widget->toTheBack();
    } else if (edit == u"color") {
        select();
        canvas.widget->setPenColor(QInkDoc::red);
    } else if (edit == u"width") {
        select();
        canvas.widget->setPenWidth(5.67);
    } else if (edit == u"pattern") {
        select();
        canvas.widget->setPenPattern(QInkDoc::dashLinePattern);
    } else if (edit == u"font") {
        select();
        QFont font;
        font.setPointSizeF(30);
        canvas.widget->setPenFont(font);
    } else if (edit == u"rotate") {
        select();
        canvas.widget->rotateSelection(30);
    } else if (edit == u"move") {
        select();
        canvas.stack().push(new TransformSelectionCommand(&editor, 0, QTransform::fromTranslate(10, 10)));
    } else if (edit == u"add page") {
        canvas.widget->pageAddEnd();
    } else {
        Widget::clipboard() = QInkDoc::Editor::textSelection(QStringLiteral("pasted"));
        canvas.widget->paste();
    }
    canvas.widget->letGoSelection();
    QVERIFY(editor.isModified());

    while (canvas.stack().index() > clean) {
        canvas.stack().undo();
    }
    QVERIFY(!editor.isModified());
}

// After saving, undoing a change makes the document differ from its file, and redoing it makes it
// the same again.
void TestCommands::undoingToTheSavedStateIsUnmodified()
{
    Canvas canvas{QString()};
    QInkDoc::Editor &editor = canvas.widget->editor();
    canvas.widget->zoomTo(1.0);
    canvas.draw({{100, 100}, {200, 150}});
    QVERIFY(editor.isModified());
    editor.setSaved();
    QVERIFY(!editor.isModified());
    canvas.stack().undo();
    QVERIFY(editor.isModified());
    canvas.stack().redo();
    QVERIFY(!editor.isModified());

    // An imported document is modified until it is saved as a QInk document, with or without undo
    // steps.
    QInkDoc::Document imported;
    imported.setDocumentChanged(true);
    canvas.widget->setDocument(imported);
    QVERIFY(editor.isModified());
}

// The window's title marks unsaved changes as they are made, saved and undone.
void TestCommands::windowShowsUnsavedChanges()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("note.qink"));
    QVERIFY(QFile::copy(dataFile(QStringLiteral("MrWriter.moj")), fileName));

    MainWindow window;
    QVERIFY(window.loadFile(fileName));
    auto widget = window.findChild<Widget *>();
    QVERIFY(!window.isWindowModified());

    QInkDoc::Selection selection;
    selection.setSelectionPolygon(QPolygonF(QRectF(0, 0, 600, 800)));
    widget->editor().undoStack().push(new CreateSelectionCommand(&widget->editor(), 0, selection));
    widget->deleteSlot();
    QVERIFY(window.isWindowModified());

    // The status bar says so too, saved or not.
    const auto saved = [&window] {
        return window.statusBar()->findChild<QLabel *>(QStringLiteral("savedStatus"))->text();
    };
    QCOMPARE(saved(), QStringLiteral("Unsaved"));
    QVERIFY(window.saveFile());
    window.waitForSaves();
    QVERIFY(!window.isWindowModified());
    QCOMPARE(saved(), QStringLiteral("Saved"));
    widget->undo();
    QVERIFY(window.isWindowModified());
    QCOMPARE(saved(), QStringLiteral("Unsaved"));
}

void TestCommands::shapePreviewFollowsThePen()
{
    // While the ruler is dragged, its line is drawn up to the pen, at any display scale (ctest
    // runs these tests at 125% too). At 125% it used to end at 80% of the way, at 200% halfway.
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(Widget::Tool::LINE);
    canvas.pen(QEvent::MouseButtonPress, {100, 400});
    canvas.pen(QEvent::MouseMove, {300, 400});
    canvas.pen(QEvent::MouseMove, {500, 400});
    QCOMPARE(canvas.widget->currentState(), State::SHAPING);
    const CanvasPicture image = pictureOfAll(*canvas.widget);
    canvas.pen(QEvent::MouseButtonRelease, {500, 400});

    const qreal scale = image.devicePixelRatio(); // the image has device pixels
    const QColor page = canvas.page().backgroundColor();
    QVERIFY(image.pixelColor((QPointF(490, 400) * scale).toPoint()) != page); // the line, near the pen
    QCOMPARE(image.pixelColor((QPointF(300, 410) * scale).toPoint()), page); // off the line
}

void TestCommands::filledShapePreviewLeavesNoFillBehind()
{
    // A filled rectangle dragged large, then small: where the large one's inside was, the page
    // shows again; the small one is filled.
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(Widget::Tool::RECT);
    canvas.widget->setShapeFill(255);
    canvas.pen(QEvent::MouseButtonPress, {100, 300});
    canvas.pen(QEvent::MouseMove, {300, 450});
    canvas.pen(QEvent::MouseMove, {500, 600});
    canvas.pen(QEvent::MouseMove, {200, 400});
    const CanvasPicture image = pictureOfAll(*canvas.widget);
    canvas.pen(QEvent::MouseButtonRelease, {200, 400});

    const qreal scale = image.devicePixelRatio();
    const QColor page = canvas.page().backgroundColor();
    QVERIFY(image.pixelColor((QPointF(150, 350) * scale).toPoint()) != page); // inside the small one
    QCOMPARE(image.pixelColor((QPointF(350, 500) * scale).toPoint()), page); // where only the large one was
}

void TestCommands::drawingIsSmoothWhileItIsDrawn_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::newRow("pen") << Widget::Tool::PEN;
    QTest::newRow("line") << Widget::Tool::LINE;
    // Not the rectangle: its edges run along the pixels, and at some display scales end between
    // two of them, with nothing to smooth.
    QTest::newRow("circle") << Widget::Tool::CIRCLE;
}

// A stroke or shape is drawn smooth while the pen is still down, as it is once it is lifted: its
// slanted edges have pixels between the ink and the page, on every system.
void TestCommands::drawingIsSmoothWhileItIsDrawn()
{
    QFETCH(Widget::Tool, tool);
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setPenColor(Qt::black);
    canvas.widget->setPenWidth(3.0);
    canvas.widget->setCurrentTool(tool);
    canvas.pen(QEvent::MouseButtonPress, {100, 300});
    canvas.pen(QEvent::MouseMove, {200, 340});
    canvas.pen(QEvent::MouseMove, {300, 380});
    const CanvasPicture image = pictureOfAll(*canvas.widget);
    canvas.pen(QEvent::MouseButtonRelease, {300, 380});

    const qreal scale = image.devicePixelRatio();
    const QRect drawn = QRectF(QPointF(90, 290) * scale, QPointF(310, 390) * scale).toRect();
    int ink = 0;
    int between = 0;
    for (int y = drawn.top(); y <= drawn.bottom(); ++y) {
        for (int x = drawn.left(); x <= drawn.right(); ++x) {
            const int grey = qGray(image.pixel(x, y));
            ink += grey < 16 ? 1 : 0;
            between += grey >= 16 && grey < 240 ? 1 : 0;
        }
    }
    QVERIFY(ink > 0);
    QVERIFY2(between > ink / 4, qPrintable(QStringLiteral("%1 ink pixels, %2 between").arg(ink).arg(between)));
}

void TestCommands::pagesFillTheirPlace()
{
    // Each page's buffer covers the page's whole place on the canvas, at any display scale (ctest
    // runs these tests at 125% too). At 125%, buffers of 595 by 842 pixels used to cover only 476
    // by 674 points of an A4 page, cutting off its right and bottom.
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.page(0).setBackgroundColor(QInkDoc::yellow);
    canvas.area.verticalScrollBar()->setValue(275); // from above y 300 to below the page's end
    canvas.widget->updateAllPageBuffers(true);

    const CanvasPicture image = pictureOfAll(*canvas.widget);
    const qreal scale = image.devicePixelRatio();
    QCOMPARE(image.pixelColor((QPointF(593, 300) * scale).toPoint()), QInkDoc::yellow); // right edge
    QCOMPARE(image.pixelColor((QPointF(300, 840) * scale).toPoint()), QInkDoc::yellow); // bottom edge
}

// Not an undo command either: the quick menu (right click, or the pen's side button) is a popup of
// its window, with its Pen button where the pen is, so that Wayland compositors can place it.
void TestCommands::quickMenuIsPopupAtPen_data()
{
    // The menu's size depends on the style: on Windows its buttons need more room than the menu's
    // designed size, so it grows when shown. A style sheet with wide buttons does that everywhere.
    QTest::addColumn<QString>("styleSheet");
    QTest::newRow("default style") << QString();
    QTest::newRow("buttons wider than designed") << QStringLiteral("QToolButton { padding-left: 20px; padding-right: 20px; }");
}

void TestCommands::quickMenuIsPopupAtPen()
{
    QFETCH(QString, styleSheet);
    qApp->setStyleSheet(styleSheet);
    const auto resetStyle = qScopeGuard([] {
        qApp->setStyleSheet(QString());
    });

    MainWindow window;
    window.resize(1000, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto canvas = window.findChild<Widget *>();
    QVERIFY(canvas);

    const QPoint pen(300, 350); // far enough from the screen's edges for the whole menu
    QTest::mousePress(canvas, Qt::RightButton, {}, onWidget(*canvas, pen).toPoint());
    auto menu = window.findChild<QuickMenu *>();
    QVERIFY(menu);
    QVERIFY(menu->isVisible());
    QCOMPARE(menu->windowType(), Qt::Popup);
    QCOMPARE(menu->parentWidget(), &window);
    // The Pen button under the pen, whatever other buttons the menu has. A button of odd width or
    // height has its center on a half pixel.
    auto penButton = menu->findChild<QToolButton *>(QStringLiteral("penButton"));
    QVERIFY(penButton);
    const QPointF offset = QPointF(penButton->mapToGlobal(QPoint(0, 0))) + QRectF(penButton->rect()).center() - QPointF(canvas->toGlobal(pen).toPoint());
    QVERIFY2(qAbs(offset.x()) <= 0.5 && qAbs(offset.y()) <= 0.5, qPrintable(QStringLiteral("Pen button is %1,%2 off the pen").arg(offset.x()).arg(offset.y())));
    QVERIFY(!canvas->inputEnabled());

    // Closing it (here with Esc) gives the canvas its input back.
    QTest::keyClick(menu, Qt::Key_Escape);
    QTRY_VERIFY(!window.findChild<QuickMenu *>());
    QVERIFY(canvas->inputEnabled());
}

void TestCommands::quickMenuIsWholeOnTheScreen_data()
{
    QTest::addColumn<bool>("right");
    QTest::addColumn<bool>("bottom");
    QTest::newRow("top left") << false << false;
    QTest::newRow("top right") << true << false;
    QTest::newRow("bottom left") << false << true;
    QTest::newRow("bottom right") << true << true;
}

// Opened at a corner of the screen, the menu is moved onto it, as far as it must be.
void TestCommands::quickMenuIsWholeOnTheScreen()
{
    QFETCH(bool, right);
    QFETCH(bool, bottom);
    MainWindow window;
    window.setWindowFlag(Qt::FramelessWindowHint);
    const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
    window.setGeometry(screen);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *canvas = window.findChild<Widget *>();
    // A press there needs no canvas under it: the menu is asked for at the point.
    const QPoint corner(right ? screen.right() - 5 : screen.left() + 5, bottom ? screen.bottom() - 5 : screen.top() + 5);
    emit canvas->quickmenu(canvas->fromGlobal(corner));
    auto *menu = window.findChild<QuickMenu *>();
    QVERIFY(menu && menu->isVisible());
    const QRect shown = menu->frameGeometry();
    QVERIFY2(screen.contains(shown), qPrintable(QStringLiteral("%1,%2 %3x%4").arg(shown.x()).arg(shown.y()).arg(shown.width()).arg(shown.height())));
    // At the edge, but for the frame the offscreen platform keeps on the screen.
    QVERIFY(right ? screen.right() - shown.right() <= 4 : shown.left() - screen.left() <= 4);
    QVERIFY(bottom ? screen.bottom() - shown.bottom() <= 4 : shown.top() - screen.top() <= 4);
    QTest::keyClick(menu, Qt::Key_Escape);
}

void TestCommands::aboutNamesWhoseWorkItIs()
{
    Window w;
    QString text;
    const auto answers = answerModals({[&text](QWidget *modal) {
        auto *box = qobject_cast<QMessageBox *>(modal);
        QVERIFY(box);
        text = box->text();
        box->button(QMessageBox::Ok)->click();
    }});
    actionNamed(w.window, u"&About")->trigger();
    QTextDocument shown;
    shown.setHtml(text);
    text = shown.toPlainText();
    for (const QString &part : {QStringLiteral("QInk " DISPLAY_VERSION),
                                QStringLiteral("Majd Abu Diab"),
                                QStringLiteral("Thomas Leitz"),
                                QStringLiteral("GNU General Public License"),
                                QStringLiteral("Qt ") + QString::fromLatin1(qVersion()) + QStringLiteral(" (LGPL"),
                                QStringLiteral("qpdf"),
                                QStringLiteral("libzip"),
                                QStringLiteral("Breeze")}) {
        QVERIFY2(text.contains(part), qPrintable(part + QStringLiteral(" in ") + text));
    }
    QVERIFY2(text.contains(QRegularExpression(QStringLiteral("poppler \\d+\\.\\d+"))), qPrintable(text));
}

// A window can go away while its quick menu is open.
void TestCommands::windowClosesWithQuickMenuOpen()
{
    auto window = new MainWindow;
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *canvas = window->findChild<Widget *>();
    QTest::mousePress(canvas, Qt::RightButton, {}, onWidget(*canvas, QPoint(200, 150)).toPoint());
    QVERIFY(window->findChild<QuickMenu *>());
    delete window;
}

// Not undo commands: how a Widget is set up. It puts itself into the scroll area it is made for.
void TestCommands::widgetLivesInItsScrollArea()
{
    Canvas canvas;
    QCOMPARE(canvas.widget->parentWidget(), canvas.area.viewport());
    QCOMPARE(canvas.widget->scrollArea(), &canvas.area);
}

// Elements copied in one window can be pasted in another.
void TestCommands::clipboardIsSharedBetweenWindows()
{
    Canvas first{QString()};
    first.page().appendElement(strokeAt(10, 10));
    first.select(QRectF(0, 0, 100, 100));
    const QByteArray selected = snapshot(first.widget->editor().selection());
    first.widget->copy();

    Canvas second{QString()};
    QCOMPARE(snapshot(Widget::clipboard()), selected);
}

// A cloned window shows a copy of the document, without its name, at the same zoom and with the
// same selection.
void TestCommands::cloneShowsTheSameDocument()
{
    Canvas first;
    first.document().setFileName(QStringLiteral("notes.qink"));
    first.widget->zoomTo(1.5);
    first.select(QRectF(0, 0, 600, 800));
    QVERIFY(first.widget->editor().isSelectionShown());
    first.widget->setCurrentState(Widget::State::SELECTED);

    Canvas second{QString()};
    second.widget->cloneFrom(*first.widget);

    QCOMPARE(second.document().pages.size(), first.document().pages.size());
    QCOMPARE(second.page().elements().size(), first.page().elements().size());
    QVERIFY(second.document().docName().isEmpty());
    QCOMPARE(first.document().docName(), QStringLiteral("notes"));
    QCOMPARE(second.widget->zoom(), 1.5);
    QCOMPARE(second.widget->pageBuffers().size(), first.widget->pageBuffers().size());
    QCOMPARE(snapshot(second.widget->editor().selection()), snapshot(first.widget->editor().selection()));
    QVERIFY(second.widget->editor().isSelectionShown());
    QCOMPARE(second.widget->currentState(), Widget::State::SELECTED);
}

void TestCommands::cloneWithContentIsUnsaved()
{
    // A clone is an untitled copy, saved nowhere: with anything on its pages, closing it asks first.
    Canvas empty{QString()};
    Canvas emptyClone{QString()};
    emptyClone.widget->cloneFrom(*empty.widget);
    QVERIFY(!emptyClone.widget->editor().isModified());

    Canvas first;
    QVERIFY(!first.page().elements().empty());
    QVERIFY(!first.widget->editor().isModified());
    Canvas second{QString()};
    second.widget->cloneFrom(*first.widget);
    QVERIFY(second.widget->editor().isModified());
    QVERIFY(!first.widget->editor().isModified());
}

// The page buffers without a canvas: pages in view are rendered at the zoom and display scale,
// the others keep an empty buffer.
void TestCommands::rendererKeepsBuffersForPagesInView()
{
    QInkDoc::Document document;
    document.pages.push_back(QInkDoc::Page());
    document.pages.push_back(QInkDoc::Page());
    PageRenderer renderer(document);
    const PageRenderer::Settings settings{1.5, 2.0};

    renderer.requestPages(settings, 1, 1, 1, 1);
    QCOMPARE(renderer.buffers().size(), size_t(3));
    QVERIFY(renderer.buffers().at(0).isNull());
    QCOMPARE(renderer.buffers().at(1).size(), QSize(1785, 2526)); // 595 x 842 x 1.5 x 2
    QCOMPARE(renderer.buffers().at(1).devicePixelRatio(), 2.0);
    QVERIFY(renderer.buffers().at(2).isNull());

    renderer.insertPage(0);
    QCOMPARE(renderer.buffers().size(), size_t(4));
    QVERIFY(renderer.buffers().at(0).isNull());
    renderer.removePage(0);
    QCOMPARE(renderer.buffers().at(1).size(), QSize(1785, 2526));
    QCOMPARE(renderer.emptyOverlay(1).size(), QSize(1785, 2526));
}

void TestCommands::rendererRedrawsDirtyRegions()
{
    QInkDoc::Document document;
    PageRenderer renderer(document);
    const PageRenderer::Settings settings{1.0, 1.0};
    renderer.requestPages(settings, 0, 0, 0, 0);
    QCOMPARE(renderer.buffers().at(0).toImage().pixelColor(105, 102), QColor(Qt::white));

    document.pages.edit(0).appendElement(strokeAt(100, 100)); // marks its dirty rect
    QVERIFY(!document.pages[0].dirtyRect().isNull());
    renderer.renderDirty(settings);
    QVERIFY(document.pages[0].dirtyRect().isNull());
    QVERIFY(renderer.buffers().at(0).toImage().pixelColor(105, 102) != QColor(Qt::white));
}

void TestCommands::regionsDrawnAgainLeaveNoSeams_data()
{
    QTest::addColumn<QString>("style");
    QTest::addColumn<qreal>("devicePixelRatio");
    for (const char *style : {"ruled", "lined", "staves", "graph", "dotted", "isograph"}) {
        for (const qreal ratio : {1.0, 1.25}) {
            QTest::addRow("%s at %g", style, ratio) << QString::fromLatin1(style) << ratio;
        }
    }
}

// Regions drawn again, as where the pen lifts or the eraser passes, look as the page drawn whole:
// no lighter notch in a line where a region ends.
void TestCommands::regionsDrawnAgainLeaveNoSeams()
{
    QFETCH(QString, style);
    QFETCH(qreal, devicePixelRatio);
    QInkDoc::Document document;
    document.pages.edit(0).setBackground(QInkDoc::PageBackground::fromXournal(style, u""));
    PageRenderer renderer(document);
    const PageRenderer::Settings settings{1.5, devicePixelRatio};
    renderer.requestPages(settings, 0, 0, 0, 0);
    const QImage whole = renderer.buffers().at(0).toImage();

    for (int i = 0; i < 40; ++i) {
        // Odd sizes and places, across lines.
        const QRectF region(37.3 + 23.7 * i, 61.9 + 29.1 * i, 13.37 + 2.1 * (i % 7), 17.71 + 1.3 * (i % 5));
        renderer.renderRegion(0, region, settings);
    }
    const QImage patched = renderer.buffers().at(0).toImage();
    int worst = 0;
    for (int y = 0; y < whole.height(); ++y) {
        for (int x = 0; x < whole.width(); ++x) {
            const QColor a = whole.pixelColor(x, y);
            const QColor b = patched.pixelColor(x, y);
            worst = std::max({worst, std::abs(a.red() - b.red()), std::abs(a.green() - b.green()), std::abs(a.blue() - b.blue())});
        }
    }
    QVERIFY2(worst <= 8, qPrintable(QStringLiteral("a pixel %1 off").arg(worst)));
}

void TestCommands::rendererLeavesPagesOutOfViewAlone()
{
    // An edit on a page out of view (which has no buffer) is not rendered then, and not painted
    // into the empty buffer; the page is rendered whole, with the edit, when it comes into view.
    QTest::failOnWarning(QRegularExpression(QStringLiteral("QPainter")));
    QInkDoc::Document document;
    document.pages.push_back(document.pages.at(0));
    PageRenderer renderer(document);
    const PageRenderer::Settings settings{1.0, 1.0};
    renderer.requestPages(settings, 0, 0, 0, 0);
    QVERIFY(renderer.buffers().at(1).isNull());

    document.pages.edit(1).appendElement(strokeAt(100, 100));
    renderer.renderDirty(settings);
    QVERIFY(renderer.buffers().at(1).isNull());
    QVERIFY(document.pages[1].dirtyRect().isNull());

    renderer.requestPages(settings, 1, 1, 1, 1);
    QVERIFY(renderer.buffers().at(1).toImage().pixelColor(105, 102) != QColor(Qt::white));
}

// A window closes under any QApplication, not only QInk's TabletApplication.
void TestCommands::windowCloses()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.close());
    QVERIFY(!window.isVisible());
}

// A window with steps to undo goes away cleanly: its undo stack, cleared as it is destroyed, does
// not tell the half-destroyed window that its index changed.
void TestCommands::windowClosesWithUndoHistory()
{
    auto window = new MainWindow;
    window->findChild<Widget *>()->pageAddEnd();
    QCOMPARE(window->findChild<Widget *>()->editor().undoStack().count(), 1);
    delete window;
}

// Toolbars moved by the user are where they were left when the next window opens.
void TestCommands::toolbarsKeepTheirPlace()
{
    const auto moveToolsToolBar = [](Qt::ToolBarArea area) {
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.addToolBar(area, window.findChild<QToolBar *>(QStringLiteral("toolsToolBar")));
        QVERIFY(window.close());
    };
    const auto toolsToolBarArea = []() {
        MainWindow window;
        return window.toolBarArea(window.findChild<QToolBar *>(QStringLiteral("toolsToolBar")));
    };

    moveToolsToolBar(Qt::LeftToolBarArea);
    QCOMPARE(toolsToolBarArea(), Qt::LeftToolBarArea);
    moveToolsToolBar(Qt::TopToolBarArea); // leaves the test settings as they were
    QCOMPARE(toolsToolBarArea(), Qt::TopToolBarArea);
}

void TestCommands::toolbarActionFollowsTheToolbars()
{
    // Hidden with T, they are hidden in the next window too, and one T brings them back.
    const QString name = QStringLiteral("&Toolbar");
    {
        Window w;
        QAction *show = actionNamed(w.window, name);
        QVERIFY(show && show->isChecked());
        show->trigger();
        QVERIFY(w.window.close());
    }
    Window w;
    auto *file = w.window.findChild<QToolBar *>(QStringLiteral("fileToolBar"));
    auto *tools = w.window.findChild<QToolBar *>(QStringLiteral("toolsToolBar"));
    QAction *show = actionNamed(w.window, name);
    QVERIFY(!file->isVisible());
    QVERIFY(!show->isChecked());
    show->trigger();
    QVERIFY(file->isVisible() && tools->isVisible());
    QVERIFY(show->isChecked());

    // Hidden one by one, by the toolbars' own menu: checked while any shows.
    const QList<QToolBar *> all = w.window.findChildren<QToolBar *>();
    for (QToolBar *toolBar : all) {
        QVERIFY(show->isChecked());
        toolBar->toggleViewAction()->trigger();
    }
    QVERIFY(!show->isChecked());
    show->trigger();
    for (QToolBar *toolBar : all) {
        QVERIFY(toolBar->isVisible());
    }
    w.window.showMinimized();
    QVERIFY(show->isChecked());
    w.window.showNormal();
    QVERIFY(w.window.close()); // leaves the test settings as they were
}

void TestCommands::penCursorChosenIsKept()
{
    const QString dot = QStringLiteral("Dot Cursor");
    const auto leave = qScopeGuard([]() {
        AppSettings().remove(QStringLiteral("cursorIcon"));
    });
    Window a;
    Window b;
    actionNamed(a.window, dot)->trigger();
    for (const Window *w : {&a, &b}) { // a choice of every window, as pressure is
        QCOMPARE(w->widget->penCursor(), Widget::Cursor::DOT);
        QVERIFY(actionNamed(w->window, dot)->isChecked());
    }
    // Brought back after it was minimized.
    a.window.showMinimized();
    a.window.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&a.window));
    QCOMPARE(a.widget->penCursor(), Widget::Cursor::DOT);
    // And in a window made later, while none has closed yet.
    Window c;
    QCOMPARE(c.widget->penCursor(), Widget::Cursor::DOT);
    QVERIFY(actionNamed(c.window, dot)->isChecked());
}

void TestCommands::initTestCase()
{
    // Keeps settings away from the user's real configuration.
    QStandardPaths::setTestModeEnabled(true);
    // Recovery copies of the windows made here go into a folder of this run's own.
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    // Pages drawn at once when asked for, as these tests look at them straight after: drawing
    // them on worker threads is tested in tst_drawing.
    PageDrawQueue::setThreaded(false);
}

// Not undo commands: opening a file (from the command line, or the system's file-open request)
// picks the reader by the file's extension: QInk's for .qink and for .moj, which QInk files were
// called while QInk was MrWriter, and the Xournal and Xournal++ readers for .xoj and .xopp.
void TestCommands::windowOpensFilesByExtension_data()
{
    QTest::addColumn<QString>("extension");
    QTest::addColumn<bool>("opens");
    QTest::newRow("qink") << QStringLiteral("qink") << true;
    QTest::newRow("QINK") << QStringLiteral("QINK") << true;
    QTest::newRow("moj") << QStringLiteral("moj") << true;
    QTest::newRow("xoj") << QStringLiteral("xoj") << true;
    QTest::newRow("xopp") << QStringLiteral("xopp") << true;
    QTest::newRow("XOPP") << QStringLiteral("XOPP") << true;
    QTest::newRow("unknown") << QStringLiteral("txt") << false;
}

void TestCommands::windowOpensFilesByExtension()
{
    QFETCH(QString, extension);
    QFETCH(bool, opens);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("note.") + extension);
    if (extension.compare(QStringLiteral("xopp"), Qt::CaseInsensitive) == 0) {
        QInkDoc::Document document;
        QVERIFY(document.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));
        QInkDoc::XoppLosses losses;
        QVERIFY(QInkDoc::saveXopp(document, fileName, losses));
    } else {
        const bool xournal = extension.compare(QStringLiteral("xoj"), Qt::CaseInsensitive) == 0;
        QVERIFY(QFile::copy(dataFile(xournal ? QStringLiteral("strokes.xoj") : QStringLiteral("MrWriter.moj")), fileName));
    }

    MainWindow window;
    QCOMPARE(window.loadFile(fileName), opens);
    if (opens) {
        QVERIFY(!window.findChild<Widget *>()->editor().document().pages.empty());
    }
}

// A file opened before the window is shown, as from the command line, is shown whole.
void TestCommands::windowShowsTheFileItOpened()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("three.qink"));
    QInkDoc::Document threePages;
    threePages.pages.assign(3, QInkDoc::Page());
    QVERIFY(threePages.saveQInk(fileName));

    MainWindow window;
    QVERIFY(window.loadFile(fileName));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto widget = window.findChild<Widget *>();
    QCOMPARE(widget->editor().document().pages.size(), size_t(3));
    QCOMPARE(widget->pageBuffers().size(), size_t(3));
    QCOMPARE(widget->editor().document().docName(), QStringLiteral("three"));
}

// A file that cannot be opened leaves the window's document as it was, and the window shows it.
void TestCommands::windowKeepsItsDocumentWhenOpeningFails()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("broken.qink"));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("this is not a QInk document");
    file.close();

    MainWindow window;
    QVERIFY(!window.loadFile(fileName));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCOMPARE(window.findChild<Widget *>()->editor().document().pages.size(), size_t(1));
}

namespace
{

// Presses OK in the next box, keeping what it said.
struct Told {
    QString text;
    Qt::TextFormat format = Qt::AutoText;
    QPointer<QWidget> parent;
    std::function<void(QWidget *)> answer()
    {
        return [this](QWidget *modal) {
            auto *box = qobject_cast<QMessageBox *>(modal);
            QVERIFY(box);
            text = box->text();
            format = box->textFormat();
            parent = box->parentWidget();
            box->button(QMessageBox::Ok)->click();
        };
    }
};

void writeBytes(const QString &fileName, const QByteArray &bytes)
{
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(bytes);
}

}

void TestCommands::openFailureNamesTheFileAndWhy_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("why");
    QTest::newRow("damaged") << "broken.qink" << "damaged";
    QTest::newRow("missing") << "missing.qink" << "no such file";
    QTest::newRow("folder") << "folder.qink" << "folder";
    QTest::newRow("another kind") << "notes.txt" << ".pdf";
}

void TestCommands::openFailureNamesTheFileAndWhy()
{
    emptyRecoveryFolder();
    QFETCH(QString, name);
    QFETCH(QString, why);
    QTemporaryDir dir;
    writeBytes(dir.filePath(QStringLiteral("broken.qink")), "this is not a QInk document");
    writeBytes(dir.filePath(QStringLiteral("notes.txt")), "notes");
    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("folder.qink")));
    const QList<QWidget *> before = QApplication::topLevelWidgets();
    Told told;
    {
        const auto answering = answerModals({told.answer()});
        MainWindow::openFromSystem(dir.filePath(name));
    }
    QVERIFY2(told.text.contains(QDir::toNativeSeparators(dir.filePath(name))), qPrintable(told.text));
    QVERIFY2(told.text.section(u'\n', 1).contains(why), qPrintable(told.text));
    QVERIFY(otherWindows(before).isEmpty()); // the window made for it is gone
}

// File > Open and the import say it alike, in a box of their window.
void TestCommands::fileThatDoesNotOpenIsToldInTheWindow()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    for (const QString &name : {QStringLiteral("broken.qink"), QStringLiteral("broken.xopp")}) {
        const QString fileName = dir.filePath(name);
        writeBytes(fileName, "this is no document");
        Told told;
        const auto answering = answerModals({chooseFile(fileName), told.answer()});
        if (name.endsWith(QStringLiteral(".qink"))) {
            openFile(w.window);
        } else {
            for (QAction *action : w.window.findChildren<QAction *>()) {
                if (action->text() == QStringLiteral("Import Xournal++ or Xournal File…")) {
                    action->trigger();
                }
            }
        }
        QVERIFY2(told.text.contains(name), qPrintable(told.text));
        QCOMPARE(told.parent.data(), &w.window);
    }
}

void TestCommands::filesGivenAtStartEachGetAWindow()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const auto file = [&dir](const QString &name) {
        return dir.filePath(name);
    };
    QVERIFY(documentWith(1).saveQInk(file(QStringLiteral("one.qink"))));
    QVERIFY(documentWith(2).saveQInk(file(QStringLiteral("two.qink"))));
    const QList<QWidget *> before = QApplication::topLevelWidgets();
    Window first;
    Told told;
    {
        const auto answering = answerModals({told.answer()});
        // The first cannot be opened: the window stays free for the next. One given twice is
        // opened once.
        MainWindow::openFiles(
            &first.window,
            {file(QStringLiteral("missing.qink")), file(QStringLiteral("one.qink")), file(QStringLiteral("two.qink")), file(QStringLiteral("one.qink"))});
    }
    QVERIFY2(told.text.contains(QStringLiteral("missing.qink")), qPrintable(told.text));
    QCOMPARE(told.parent.data(), &first.window);
    QCOMPARE(first.widget->editor().document().docName(), QStringLiteral("one"));
    QList<MainWindow *> others = otherWindows(before);
    others.removeAll(&first.window);
    QCOMPARE(others.size(), 1);
    const std::unique_ptr<MainWindow> second(others.first());
    QCOMPARE(second->findChild<Widget *>()->editor().document().docName(), QStringLiteral("two"));
    QVERIFY(second->close());
}

// A name that looks like HTML is shown as it is, and what follows it stays on its own line.
void TestCommands::namesInDialogsArePlainText()
{
    emptyRecoveryFolder();
    Window w;
    const QString name = QStringLiteral("<b>notes <img src=x>.pdf");
    Told told;
    {
        const auto answering = answerModals({told.answer()});
        QVERIFY(!w.window.exportPdfTo(QStringLiteral("/no-such-folder/") + name));
    }
    QVERIFY(told.text.contains(name));
    QCOMPARE(told.format, Qt::PlainText);

    // Questions, the progress and the password too.
    QList<Qt::TextFormat> formats;
    const auto labelFormats = [&formats, &name](const QWidget *dialog) {
        for (const QLabel *label : dialog->findChildren<QLabel *>()) {
            if (label->text().contains(name)) {
                formats << label->textFormat();
            }
        }
    };
    BackgroundOpen opening(&w.window, name);
    const auto answering = answerModals({[&labelFormats, &w](QWidget *modal) {
        labelFormats(modal);
        labelFormats(w.window.findChild<QProgressDialog *>());
        auto *dialog = qobject_cast<QInputDialog *>(modal);
        QVERIFY(dialog);
        QCOMPARE(dialog->textEchoMode(), QLineEdit::Password);
        dialog->setTextValue(QStringLiteral("secret"));
        dialog->accept();
    }});
    std::optional<QByteArray> password;
    QVERIFY(opening.run(askPdfPassword(&w.window), [&](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &ask) {
        password = ask(name, false);
        return true;
    }));
    QCOMPARE(password, std::optional<QByteArray>("secret"));
    QCOMPARE(formats, QList<Qt::TextFormat>({Qt::PlainText, Qt::PlainText}));
}

void TestCommands::titleShowsAFileNameWithThePlaceholder()
{
    // [*] is where Qt puts the modified mark; one in the name is the name's.
    Window w;
    w.widget->editor().document().setFileName(QStringLiteral("/notes/a[*]b.qink"));
    w.window.setTitle();
    QTRY_VERIFY2(w.window.windowHandle()->title().contains(QStringLiteral("a[*]b")), qPrintable(w.window.windowHandle()->title()));
    QVERIFY(!w.window.windowHandle()->title().contains(QStringLiteral("b[*]")));
}

void TestCommands::titleMarkFollowsTextBeingTyped()
{
    emptyRecoveryFolder();
    Window w;
    QVERIFY(!w.window.isWindowModified());
    w.window.setTool(Widget::Tool::TEXT);
    QTest::mouseClick(w.widget, Qt::LeftButton, {}, onWidget(*w.widget, QPoint(120, 120)).toPoint());
    auto *edit = w.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    QTest::keyClicks(edit, QStringLiteral("notes"));
    QVERIFY(w.window.isWindowModified());
    // Taken away again, there is nothing to save.
    edit->clear();
    w.widget->finishEditing();
    QVERIFY(!w.window.isWindowModified());
}

// A file opened as .moj is not overwritten, nor is a .qink file beside it: the first save asks for
// a name, proposing the document's own.
void TestCommands::savingAMojFileAsksForAQInkName()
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

// What a Xournal++ import or export could not keep is told in one message, a line for each kind.
void TestCommands::xoppLossMessageListsEveryLoss()
{
    using QInkDoc::XoppLoss;
    QVERIFY(MainWindow::xoppLossMessage({}).isEmpty());

    const QList<XoppLoss> all = {XoppLoss::PdfBackground,
                                 XoppLoss::ImageBackground,
                                 XoppLoss::MergedLayers,
                                 XoppLoss::Audio,
                                 XoppLoss::LatexPicture,
                                 XoppLoss::LatexLeftOut,
                                 XoppLoss::ImageLeftOut,
                                 XoppLoss::UprightText,
                                 XoppLoss::PdfAsPicture,
                                 XoppLoss::ControlCharacters,
                                 XoppLoss::PdfUnreadable,
                                 XoppLoss::PdfNotTaken,
                                 XoppLoss::ImageMadeSmaller,
                                 XoppLoss::TextStyle,
                                 XoppLoss::SeeThroughColor,
                                 XoppLoss::Repaired};
    QSet<QString> lines;
    for (XoppLoss loss : all) {
        const QString message = MainWindow::xoppLossMessage({loss});
        QVERIFY(!message.isEmpty());
        lines.insert(message);
    }
    QCOMPARE(lines.size(), all.size()); // each kind is told apart
    const QString both = MainWindow::xoppLossMessage({XoppLoss::PdfBackground, XoppLoss::Audio});
    QVERIFY(both.contains(MainWindow::xoppLossMessage({XoppLoss::PdfBackground})));
    QVERIFY(both.contains(MainWindow::xoppLossMessage({XoppLoss::Audio})));
}

// A page moved takes its drawn buffer with it.
void TestCommands::movedPageKeepsItsBuffer()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 2));
    canvas.draw({QPointF(100, 100), QPointF(300, 300)});
    canvas.widget->zoomTo(0.2); // all three pages in view, so all have buffers
    canvas.widget->updateAllPageBuffers(true);
    QVERIFY(!canvas.widget->pageBuffers().at(2).isNull());
    const QImage drawn = canvas.widget->pageBuffers().at(0).toImage();
    canvas.widget->movePage(0, 2);
    QCOMPARE(canvas.document().pages.at(2).elements().size(), size_t(1));
    QCOMPARE(canvas.widget->pageBuffers().at(2).toImage(), drawn);
    QCOMPARE(canvas.stack().undoText(), QStringLiteral("Move Page"));
}

void TestCommands::rulerStaysOnItsMovedPage()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 2));
    canvas.widget->setRulerShown(true);
    canvas.widget->setRulerPlace({1, QPointF(100, 200), 30.0});
    canvas.widget->movePage(1, 0); // its page moves
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(0));
    canvas.widget->movePage(2, 0); // another page moves before it
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(1));
    canvas.widget->movePage(0, 2); // a page before it moves after it
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(0));
    canvas.widget->movePage(1, 2); // pages after it change places
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(0));
    QCOMPARE(canvas.widget->rulerPlace()->pagePos, QPointF(100, 200));
}

void TestCommands::pageActionsByNumberFinishEditingAndUndo()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    canvas.draw({QPointF(100, 100), QPointF(300, 300)});
    canvas.select(QRectF(90, 90, 220, 220));
    QVERIFY(canvas.widget->editor().isSelectionShown());

    canvas.widget->duplicatePage(0);
    QVERIFY(!canvas.widget->editor().isSelectionShown());
    QCOMPARE(canvas.document().pages.size(), size_t(2));
    QCOMPARE(canvas.document().pages.at(1).elements().size(), size_t(1));
    QCOMPARE(canvas.stack().undoText(), QStringLiteral("Insert Page"));
    canvas.stack().undo();
    QCOMPARE(canvas.document().pages.size(), size_t(1));

    const int steps = canvas.stack().count();
    canvas.widget->removePageAt(0); // the only page stays
    canvas.widget->movePage(0, 0);
    canvas.widget->movePage(0, 5); // no such place
    QCOMPARE(canvas.document().pages.size(), size_t(1));
    QCOMPARE(canvas.stack().count(), steps);

    canvas.widget->insertPageAt(1);
    canvas.widget->insertPageAt(0);
    QCOMPARE(canvas.document().pages.size(), size_t(3));
    QCOMPARE(canvas.document().pages.at(1).elements().size(), size_t(1));
    canvas.widget->removePageAt(1);
    QCOMPARE(canvas.document().pages.size(), size_t(2));
    QCOMPARE(canvas.stack().undoText(), QStringLiteral("Remove Page"));
}

void TestCommands::copiedPagePastesWhole()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    canvas.draw({QPointF(100, 100), QPointF(300, 300)});
    canvas.stack().push(
        new ChangePageSettingsCommand(&canvas.widget->editor(), 0, QSizeF(500, 700), Qt::yellow, QInkDoc::PageBackground::fromXournal(u"graph", u"")));
    QGuiApplication::clipboard()->clear();
    QVERIFY(!Widget::clipboardHasPage());
    canvas.widget->copyPage(0);
    QVERIFY(Widget::clipboardHasPage());
    canvas.widget->pastePage(1);
    QCOMPARE(canvas.document().pages.size(), size_t(2));
    QCOMPARE(pageSummary(canvas.page(1)), pageSummary(canvas.page(0)));
    QCOMPARE(canvas.stack().undoText(), QStringLiteral("Insert Page"));
    canvas.stack().undo();
    QCOMPARE(canvas.document().pages.size(), size_t(1));
}

// Another QInk process puts the page on the system clipboard: this one pastes it.
void TestCommands::pageFromAnotherQInkPastes()
{
    Canvas canvas{QString()};
    QInkDoc::Document other;
    other.pages.edit(0).setWidth(321);
    other.pages.edit(0).setBackground(QInkDoc::PageBackground::fromXournal(u"dotted", u""));
    auto *data = new QMimeData;
    data->setData(QString::fromLatin1(QInkDoc::Clipboard::PageMime), other.toQInkXml());
    QGuiApplication::clipboard()->setMimeData(data);
    QVERIFY(Widget::clipboardHasPage());
    canvas.widget->pastePage(0);
    QCOMPARE(canvas.document().pages.size(), size_t(2));
    QCOMPARE(pageSummary(canvas.page(0)), pageSummary(other.pages.at(0)));

    // Something else on the clipboard: nothing to paste.
    QGuiApplication::clipboard()->setText(QStringLiteral("text"));
    QVERIFY(!Widget::clipboardHasPage());
    canvas.widget->pastePage(0);
    QCOMPARE(canvas.document().pages.size(), size_t(2));
}

namespace
{

// A main window shown with its side panel open on a document of pages of the given heights.
struct PanelWindow {
    MainWindow window;
    Widget *canvas;
    SidePanel *panel;
    PageList *list;

    explicit PanelWindow(const QList<qreal> &heights)
        : canvas(window.findChild<Widget *>())
        , panel(window.findChild<SidePanel *>())
        , list(window.findChild<PageList *>())
    {
        QInkDoc::Document document;
        document.pages.clear();
        for (qreal height : heights) {
            QInkDoc::Page page;
            page.setHeight(height);
            document.pages.push_back(page);
        }
        canvas->setDocument(document);
        window.resize(1000, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        panel->show();
        QTRY_VERIFY(list->isVisible());
    }

    // The list's part in sight, in the list.
    QRect sight() const
    {
        return list->visibleRegion().boundingRect();
    }
};

QList<qreal> a4Pages(int count)
{
    return QList<qreal>(count, 842.0);
}

}

// In a narrow window (a 2-in-1 turned upright) the open panel sits beside the pages, never over
// them: what lies under it is out of the view.
void TestCommands::sidePanelNeverCoversThePages()
{
    MainWindow window;
    window.resize(1200, 900);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *panel = window.findChild<SidePanel *>();
    actionNamed(window, u"Side &Panel")->trigger();
    QTRY_VERIFY(panel->isVisible());
    for (const int width : {1200, 800, 600, 500, 400, 300}) {
        window.resize(width, 900);
        QTRY_COMPARE(window.width(), std::max(width, window.minimumSizeHint().width()));
        QWidget *viewport = window.findChild<Widget *>()->parentWidget(); // the pages' view
        const QRect viewRect(viewport->mapTo(&window, QPoint()), viewport->size());
        const QRect panelRect(panel->mapTo(&window, QPoint()), panel->size());
        QVERIFY2(!viewRect.intersects(panelRect), qPrintable(QStringLiteral("width %1").arg(width)));
    }
}

void TestCommands::sidePanelHiddenAndToggled()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *panel = window.findChild<SidePanel *>();
    QVERIFY(panel);
    QVERIFY(!panel->isVisible());
    QAction *toggle = actionNamed(window, u"Side &Panel");
    QVERIFY(toggle);
    QVERIFY(!toggle->isChecked());
    QCOMPARE(toggle->shortcut(), QKeySequence(Qt::Key_F9));
    // The first button of the top toolbar.
    auto *fileToolBar = window.findChild<QToolBar *>(QStringLiteral("fileToolBar"));
    QCOMPARE(fileToolBar->actions().first(), toggle);
    QCOMPARE(window.dockWidgetArea(panel), Qt::LeftDockWidgetArea);

    toggle->trigger();
    QTRY_VERIFY(panel->isVisible());
    QVERIFY(toggle->isChecked());
    QCOMPARE(panel->tabs()->tabText(0), QStringLiteral("Pages"));
    toggle->trigger();
    QTRY_VERIFY(!panel->isVisible());
    QVERIFY(!toggle->isChecked());
}

void TestCommands::pageListShowsEveryPageInOrder()
{
    PanelWindow w({842, 400, 1200});
    for (size_t i = 0; i < 3; ++i) {
        const QRectF rect = w.list->thumbnailRect(i);
        const QInkDoc::Page &page = w.canvas->editor().document().pages.at(i);
        QVERIFY2(qAbs(rect.height() - rect.width() * page.height() / page.width()) < 1, qPrintable(QString::number(i)));
        QVERIFY(rect.left() >= PageList::Margin && rect.right() <= w.list->width() - PageList::Margin + 1);
        if (i > 0) {
            QVERIFY(rect.top() > w.list->thumbnailRect(i - 1).bottom());
        }
    }
    QCOMPARE(w.list->pageAt(w.list->thumbnailRect(1).center()), std::optional<size_t>(1));
}

void TestCommands::pageListFollowsTheView()
{
    PanelWindow w(a4Pages(10));
    w.canvas->scrollDocumentToPageNum(7);
    QTRY_COMPARE(w.list->currentPage(), size_t(7));
    QTRY_VERIFY(w.sight().contains(w.list->thumbnailRect(7).toAlignedRect()));
    // Framed in the highlight colour.
    const QImage image = w.list->grab().toImage();
    const QRectF rect = w.list->thumbnailRect(7);
    const qreal dpr = image.devicePixelRatio();
    const QColor frame = image.pixelColor(QPointF((rect.left() - 1) * dpr, rect.center().y() * dpr).toPoint());
    QCOMPARE(frame, w.list->palette().highlight().color());
    const QRectF other = w.list->thumbnailRect(6);
    QVERIFY(image.pixelColor(QPointF((other.left() - 1) * dpr, other.center().y() * dpr).toPoint()) != w.list->palette().highlight().color());
}

void TestCommands::thumbnailsDrawnOnlyInSightAndWhenIdle()
{
    PanelWindow w(a4Pages(1000));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    QTRY_COMPARE(w.list->currentPage(), size_t(0));
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    QVERIFY(!w.list->isThumbnailCurrent(999));
    QVERIFY(!w.list->isThumbnailCurrent(30));

    // A change while the pen is down on the canvas waits for it to lift.
    w.canvas->setCurrentTool(Widget::Tool::PEN);
    const QPointF onPage(100, 100);
    QMouseEvent press(QEvent::MouseButtonPress, onWidget(*w.canvas, onPage), w.canvas->toGlobal(onPage), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &press);
    QVERIFY(w.canvas->gestureUnderway());
    QInkDoc::Stroke stroke;
    stroke.points = QPolygonF({QPointF(300, 300), QPointF(400, 400)});
    stroke.pressures = {1.0, 1.0};
    stroke.penWidth = 2;
    w.canvas->editor().undoStack().push(new AddElementCommand(&w.canvas->editor(), 0, stroke.clone()));
    QVERIFY(!w.list->isThumbnailCurrent(0));
    QTest::qWait(PageList::RefreshDelay * 2);
    QVERIFY(!w.list->isThumbnailCurrent(0));
    QMouseEvent release(QEvent::MouseButtonRelease, onWidget(*w.canvas, onPage), w.canvas->toGlobal(onPage), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &release);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
}

namespace
{

// A touch of one finger on the canvas's view, at a position in the view.
void touchView(QWidget *view, QPointingDevice *screen, QEvent::Type type, QPointF pos)
{
    const QEventPoint::State state = type == QEvent::TouchBegin ? QEventPoint::State::Pressed
        : type == QEvent::TouchEnd                              ? QEventPoint::State::Released
                                                                : QEventPoint::State::Updated;
    const QPointF global = view->mapToGlobal(pos);
    QTouchEvent event(type, screen, Qt::NoModifier, {QEventPoint(0, state, global, global)});
    QApplication::sendEvent(view, &event);
}

QScrollBar *listBar(PageList *list)
{
    return qobject_cast<QScrollArea *>(list->parentWidget()->parentWidget())->verticalScrollBar();
}

AddElementCommand *strokeOn(Widget *canvas, size_t pageNum)
{
    QInkDoc::Stroke stroke;
    stroke.points = QPolygonF({QPointF(100, 100), QPointF(500, 700)});
    stroke.pressures = {1.0, 1.0};
    stroke.penWidth = 20;
    stroke.color = Qt::black;
    return new AddElementCommand(&canvas->editor(), pageNum, stroke.clone());
}

}

void TestCommands::thumbnailsWaitWhileFingersPanTheCanvas()
{
    PanelWindow w(a4Pages(100));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    QWidget *view = w.canvas->scrollArea()->viewport();
    QPointingDevice *screen = QTest::createTouchDevice();
    touchView(view, screen, QEvent::TouchBegin, QPointF(300, 300));
    touchView(view, screen, QEvent::TouchUpdate, QPointF(300, 290));
    listBar(w.list)->setValue(listBar(w.list)->maximum());
    QTest::qWait(PageList::RefreshDelay * 2);
    QVERIFY(!w.list->isThumbnailCurrent(99));
    touchView(view, screen, QEvent::TouchEnd, QPointF(300, 290));
    QTRY_VERIFY(w.list->isThumbnailCurrent(99));
}

void TestCommands::thumbnailsWaitWhileWritingText()
{
    PanelWindow w(a4Pages(3));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    w.canvas->setCurrentTool(Widget::Tool::TEXT);
    QTest::mouseClick(w.canvas, Qt::LeftButton, {}, onWidget(*w.canvas, QPoint(120, 120)).toPoint());
    QCOMPARE(w.canvas->currentState(), Widget::State::TEXTING);
    w.canvas->editor().undoStack().push(strokeOn(w.canvas, 0));
    QTest::qWait(PageList::RefreshDelay * 2);
    QVERIFY(!w.list->isThumbnailCurrent(0));
    w.canvas->finishEditing();
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
}

// No timer starts for a change while the pen is down: the list waits for the canvas to settle.
void TestCommands::changeWhileBusyStartsNoTimer()
{
    PanelWindow w(a4Pages(3));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    w.canvas->setCurrentTool(Widget::Tool::PEN);
    const QPointF onPage(100, 100);
    QMouseEvent press(QEvent::MouseButtonPress, onWidget(*w.canvas, onPage), w.canvas->toGlobal(onPage), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &press);
    w.canvas->editor().undoStack().push(strokeOn(w.canvas, 0));
    QVERIFY(!w.list->refreshScheduled());
    QMouseEvent release(QEvent::MouseButtonRelease, onWidget(*w.canvas, onPage), w.canvas->toGlobal(onPage), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &release);
    QVERIFY(w.list->refreshScheduled());
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
}

void TestCommands::shownSelectionStaysInItsThumbnail()
{
    PanelWindow w(a4Pages(2));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    w.canvas->editor().undoStack().push(strokeOn(w.canvas, 0));
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    // Dark pixels in the page's thumbnail: the stroke.
    const auto inked = [&w] {
        const QImage image = w.list->grab().toImage();
        const qreal ratio = image.devicePixelRatio();
        const QRect rect =
            QRectF(QRectF(w.list->thumbnailRect(0)).topLeft() * ratio, QRectF(w.list->thumbnailRect(0)).size() * ratio).toRect().adjusted(3, 3, -3, -3);
        for (int y = rect.top(); y <= rect.bottom(); ++y) {
            for (int x = rect.left(); x <= rect.right(); ++x) {
                if (image.pixelColor(x, y).lightness() < 100) {
                    return true;
                }
            }
        }
        return false;
    };
    QVERIFY(inked());
    w.canvas->selectAll();
    QVERIFY(w.canvas->editor().isSelectionShown());
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    QVERIFY(inked());
    // Moved, it is drawn again where it is now.
    w.canvas->editor().undoStack().push(new TransformSelectionCommand(&w.canvas->editor(), 0, QTransform::fromTranslate(20, 0)));
    QVERIFY(!w.list->isThumbnailCurrent(0));
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
}

void TestCommands::thumbnailsFarOutOfSightAreDropped()
{
    PanelWindow w(a4Pages(200));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    listBar(w.list)->setValue(listBar(w.list)->maximum());
    QTRY_VERIFY(w.list->isThumbnailCurrent(199));
    QVERIFY(!w.list->hasThumbnail(0));
}

// A stroke begun before the thumbnails were due, as the next letter is: they wait for it too.
void TestCommands::thumbnailsWaitForAStrokeBegunBeforeTheyWereDue()
{
    PanelWindow w(a4Pages(3));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    w.canvas->setCurrentTool(Widget::Tool::PEN);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0) && !w.list->refreshScheduled());
    const auto pen = [&w](QEvent::Type type, QPointF pos) {
        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, onWidget(*w.canvas, pos), w.canvas->toGlobal(pos), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(w.canvas, &event);
    };
    pen(QEvent::MouseButtonPress, {100, 100});
    pen(QEvent::MouseMove, {200, 120});
    pen(QEvent::MouseButtonRelease, {200, 120});
    QVERIFY(w.list->refreshScheduled());
    pen(QEvent::MouseButtonPress, {100, 200});
    QTest::qWait(PageList::RefreshDelay * 2);
    QVERIFY(!w.list->refreshScheduled()); // it came due
    QVERIFY(!w.list->isThumbnailCurrent(0));
    pen(QEvent::MouseButtonRelease, {100, 200});
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
}

void TestCommands::otherPixelRatioDrawsThumbnailsAgain()
{
    PanelWindow w(a4Pages(3));
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    QTRY_VERIFY(!w.list->refreshScheduled());
    QEvent change(QEvent::DevicePixelRatioChange);
    QApplication::sendEvent(w.list, &change);
    QVERIFY(w.list->refreshScheduled());
}

void TestCommands::tappingAThumbnailJumps()
{
    PanelWindow w(a4Pages(10));
    const QPointF pos = w.list->thumbnailRect(5).center();
    QMouseEvent press(QEvent::MouseButtonPress, pos, w.list->mapToGlobal(pos), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w.list, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, w.list->mapToGlobal(pos), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w.list, &release);
    QTRY_COMPARE(w.canvas->currentPage(), size_t(5));
}

void TestCommands::copyPutsQInkElementsOnTheClipboard()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    canvas.draw({QPointF(100, 100), QPointF(300, 300)});
    canvas.select(QRectF(90, 90, 220, 220));
    QGuiApplication::clipboard()->clear();
    canvas.widget->copy();
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    QVERIFY(data->hasFormat(QString::fromLatin1(QInkDoc::Clipboard::ElementsMime)));
    QVERIFY(data->hasImage());
    QCOMPARE(QInkDoc::Clipboard::elements(*data)->elements().size(), size_t(1));

    // Cut too.
    QGuiApplication::clipboard()->clear();
    canvas.widget->cut();
    QVERIFY(QGuiApplication::clipboard()->mimeData()->hasFormat(QString::fromLatin1(QInkDoc::Clipboard::ElementsMime)));
}

// Another QInk process copied strokes: this one pastes them as strokes, not as a picture.
void TestCommands::pasteTakesElementsFromAnotherQInk()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    Widget::clipboard() = QInkDoc::Selection(); // nothing copied in this QInk
    QInkDoc::Stroke stroke;
    stroke.points = QPolygonF({QPointF(10, 10), QPointF(60, 50)});
    stroke.pressures = {1.0, 1.0};
    stroke.penWidth = 2;
    QInkDoc::Selection other;
    other.appendElement(stroke.clone());
    other.appendElement(stroke.clone());
    QGuiApplication::clipboard()->setMimeData(QInkDoc::Clipboard::elementsData(other, QImage()));
    const int steps = canvas.stack().count();
    canvas.widget->paste();
    QVERIFY(canvas.widget->editor().isSelectionShown());
    QCOMPARE(canvas.widget->editor().selection().elements().size(), size_t(2));
    QVERIFY(dynamic_cast<const QInkDoc::Stroke *>(canvas.widget->editor().selection().elements().front().get()));
    QCOMPARE(canvas.stack().count(), steps + 1);
}

namespace
{

// A selection of one stroke of the given colour, 50 by 40.
QInkDoc::Selection savedStroke(QColor color)
{
    QInkDoc::Stroke stroke;
    stroke.points = QPolygonF({QPointF(0, 0), QPointF(50, 40)});
    stroke.pressures = {1.0, 1.0};
    stroke.penWidth = 2;
    stroke.color = color;
    QInkDoc::Selection selection;
    selection.appendElement(stroke.clone());
    selection.finalize();
    return selection;
}

// A main window with its own store of saved drawings, its side panel open on the Saved tab.
struct SavedWindow {
    QTemporaryDir dir;
    SnippetStore store{dir.path()};
    MainWindow window{store};
    Widget *canvas;
    SavedList *list;

    SavedWindow()
        : canvas(window.findChild<Widget *>())
        , list(window.findChild<SavedList *>())
    {
        window.resize(1000, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *panel = window.findChild<SidePanel *>();
        panel->show();
        panel->tabs()->setCurrentIndex(1);
        QTRY_VERIFY(list->isVisible());
    }

    QMenu *menu() const
    {
        for (QMenu *menu : window.findChildren<QMenu *>()) {
            if (menu->isVisible() && menu->objectName() == QStringLiteral("savedMenu")) {
                return menu;
            }
        }
        return nullptr;
    }

    void openMenu(qsizetype index)
    {
        const QPointF pos = list->itemRect(index).center();
        QMouseEvent press(QEvent::MouseButtonPress, pos, list->mapToGlobal(pos), Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(list, &press);
        QTRY_VERIFY(menu());
    }

    void choose(const QString &text)
    {
        QMenu *shown = menu();
        QVERIFY(shown);
        for (QAction *action : shown->actions()) {
            if (action->text() == text) {
                shown->close();
                action->trigger();
                return;
            }
        }
        QFAIL(qPrintable(text));
    }
};

}

void TestCommands::savedTabShowsItemsNewestFirst()
{
    SavedWindow w;
    QCOMPARE(w.window.findChild<SidePanel *>()->tabs()->tabText(1), QStringLiteral("Saved"));
    const QString a = *w.store.add(savedStroke(Qt::red));
    const QString b = *w.store.add(savedStroke(Qt::blue));
    QTRY_COMPARE(w.list->itemAt(w.list->itemRect(0).center()), b);
    QCOMPARE(w.list->itemAt(w.list->itemRect(1).center()), a);
    // A grid: two items side by side where the list is wide enough.
    if (w.list->width() >= 2 * SavedList::Cell + 2 * SavedList::Margin) {
        QCOMPARE(w.list->itemRect(1).top(), w.list->itemRect(0).top());
    }
    const QString c = *w.store.add(savedStroke(Qt::green));
    QTRY_COMPARE(w.list->itemAt(w.list->itemRect(0).center()), c);
    QVERIFY(w.list->itemAt(QPointF(-5, -5)).isEmpty());
}

void TestCommands::savedItemCopiedPastes()
{
    SavedWindow w;
    w.store.add(savedStroke(Qt::red));
    QTRY_VERIFY(!w.list->itemAt(w.list->itemRect(0).center()).isEmpty());
    w.openMenu(0);
    QStringList texts;
    for (QAction *action : w.menu()->actions()) {
        texts << action->text();
    }
    QCOMPARE(texts, QStringList({"Copy", "Delete…"}));
    w.choose("Copy");
    QVERIFY(QGuiApplication::clipboard()->mimeData()->hasFormat(QString::fromLatin1(QInkDoc::Clipboard::ElementsMime)));
    QVERIFY(QGuiApplication::clipboard()->mimeData()->hasImage());
    w.canvas->paste();
    QVERIFY(w.canvas->editor().isSelectionShown());
    QCOMPARE(w.canvas->editor().selection().elements().size(), size_t(1));
    QCOMPARE(static_cast<const QInkDoc::Stroke *>(w.canvas->editor().selection().elements().front().get())->color, QColor(Qt::red));
}

void TestCommands::savedItemDeletedAfterAsking()
{
    SavedWindow w;
    w.store.add(savedStroke(Qt::red));
    QTRY_VERIFY(!w.list->itemAt(w.list->itemRect(0).center()).isEmpty());
    const auto answer = [](QMessageBox::StandardButton button) {
        return answerModals({[button](QWidget *modal) {
            auto *box = qobject_cast<QMessageBox *>(modal);
            QVERIFY(box);
            QVERIFY(box->text().contains(QStringLiteral("cannot be undone")));
            clickButton(button)(modal);
        }});
    };
    w.openMenu(0);
    auto answering = answer(QMessageBox::No);
    w.choose("Delete…");
    QCOMPARE(w.store.snippets().size(), 1);
    w.openMenu(0);
    answering = answer(QMessageBox::Yes);
    w.choose("Delete…");
    QCOMPARE(w.store.snippets().size(), 0);
}

void TestCommands::saveToSidePanelKeepsAndShows()
{
    QTemporaryDir dir;
    SnippetStore store(dir.path());
    MainWindow window(store);
    window.resize(1000, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *panel = window.findChild<SidePanel *>();
    panel->hide();
    panel->tabs()->setCurrentIndex(0);
    auto *canvas = window.findChild<Widget *>();
    auto *action = window.findChild<QAction *>(QStringLiteral("saveToSidePanelAction"));
    QVERIFY(action);
    QVERIFY(!action->isEnabled());

    QInkDoc::Selection elements = savedStroke(Qt::red);
    QInkDoc::Text text;
    text.m_text = QStringLiteral("Hi");
    text.m_color = QInkDoc::black;
    text.m_font = QFont(QStringLiteral("Sans Serif"), 12);
    text.m_transform = QTransform::fromTranslate(60, 0);
    elements.appendElement(text.clone());
    QImage picture(20, 10, QImage::Format_ARGB32);
    picture.fill(Qt::blue);
    elements.appendElement(QInkDoc::Editor::imageSelection(picture).elements().front()->clone());
    elements.finalize();
    canvas->editor().paste(elements, 0, QPointF(50, 50));
    QTRY_VERIFY(action->isEnabled());
    const QRectF box = canvas->editor().selection().boundingRect();

    action->trigger();
    QCOMPARE(store.snippets().size(), 1);
    QCOMPARE(store.snippets().front().elements.elements().size(), size_t(3));
    QTRY_VERIFY(panel->isVisible());
    QCOMPARE(panel->tabs()->currentIndex(), 1);
    // The selection stays where it is.
    QVERIFY(canvas->editor().isSelectionShown());
    QCOMPARE(canvas->editor().selection().boundingRect(), box);

    canvas->editor().releaseSelection();
    QTRY_VERIFY(!action->isEnabled());
}

// A floating dock would be a window of its own, which Wayland places where it likes.
void TestCommands::sidePanelNeverFloats()
{
    MainWindow window;
    auto *panel = window.findChild<SidePanel *>();
    QVERIFY(!panel->features().testFlag(QDockWidget::DockWidgetFloatable));
    QVERIFY(panel->features().testFlag(QDockWidget::DockWidgetMovable));
    QVERIFY(panel->features().testFlag(QDockWidget::DockWidgetClosable));
}

void TestCommands::savedThumbnailsWaitWhileTheCanvasIsBusy()
{
    SavedWindow w;
    w.canvas->setCurrentTool(Widget::Tool::PEN);
    const QPointF onPage(100, 100);
    QMouseEvent press(QEvent::MouseButtonPress, onWidget(*w.canvas, onPage), w.canvas->toGlobal(onPage), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &press);
    QVERIFY(w.canvas->busy());
    const QString id = *w.store.add(savedStroke(Qt::red));
    QTest::qWait(100);
    QVERIFY(!w.list->isThumbnailDrawn(id));
    QMouseEvent release(QEvent::MouseButtonRelease, onWidget(*w.canvas, onPage), w.canvas->toGlobal(onPage), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &release);
    QTRY_VERIFY(w.list->isThumbnailDrawn(id));
}

void TestCommands::savedItemDroppedWhileWritingTextLands()
{
    SavedWindow w;
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    w.canvas->setCurrentTool(Widget::Tool::TEXT);
    QTest::mouseClick(w.canvas, Qt::LeftButton, {}, onWidget(*w.canvas, QPoint(120, 120)).toPoint());
    QCOMPARE(w.canvas->currentState(), Widget::State::TEXTING);
    w.canvas->pasteSelectionAt(savedStroke(Qt::red), QPointF(300, 300));
    QVERIFY(w.canvas->editor().isSelectionShown());
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
}

void TestCommands::failedKeepIsSaidInTheStatusBar()
{
    QTemporaryDir dir;
    QFile file(dir.path() + QStringLiteral("/file"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    SnippetStore store(file.fileName()); // a file, not a folder: nothing can be kept
    MainWindow window(store);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *canvas = window.findChild<Widget *>();
    canvas->editor().paste(savedStroke(Qt::red), 0, QPointF(50, 50));
    QTRY_COMPARE(canvas->currentState(), Widget::State::SELECTED);
    window.findChild<QAction *>(QStringLiteral("saveToSidePanelAction"))->trigger();
    QCOMPARE(window.statusBar()->currentMessage(), QStringLiteral("Could not save the drawing"));
    QCOMPARE(store.snippets().size(), 0);
}

// Edit › Paste in a QInk that copied nothing pastes what another QInk copied.
void TestCommands::pasteActionTakesElementsFromAnotherQInk()
{
    QTemporaryDir dir;
    SnippetStore store(dir.path());
    MainWindow window(store);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *canvas = window.findChild<Widget *>();
    Widget::clipboard() = QInkDoc::Selection();
    QGuiApplication::clipboard()->clear();
    QAction *paste = nullptr;
    for (QAction *action : window.findChildren<QAction *>()) {
        if (action->text() == QStringLiteral("&Paste")) {
            paste = action;
        }
    }
    QVERIFY(paste);
    QTRY_VERIFY(!paste->isEnabled());
    QGuiApplication::clipboard()->setMimeData(QInkDoc::Clipboard::elementsData(savedStroke(Qt::red), QImage()));
    QTRY_VERIFY(paste->isEnabled());
    paste->trigger();
    QVERIFY(canvas->editor().isSelectionShown());
    QCOMPARE(canvas->editor().selection().elements().size(), size_t(1));
}

// A copied page is on the clipboard: Paste has no elements to paste, not an older copy.
void TestCommands::copiedPageIsNoElementsToPaste()
{
    Canvas canvas{QString()};
    canvas.page().appendElement(strokeAt(10, 10));
    canvas.select(QRectF(0, 0, 100, 100));
    canvas.widget->copy();
    QVERIFY(!Widget::clipboard().empty());
    canvas.widget->copyPage(0);
    QVERIFY(Widget::clipboard().empty());
}

void TestCommands::cutWithoutASelectionLeavesTheClipboard()
{
    Canvas canvas{QString()};
    canvas.page().appendElement(strokeAt(10, 10));
    canvas.select(QRectF(0, 0, 100, 100));
    canvas.widget->copy();
    canvas.widget->editor().releaseSelection();
    QGuiApplication::clipboard()->setText(QStringLiteral("other"));
    canvas.widget->cut();
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("other"));
}

// A recovery copy is made of the document as it is being edited, with nothing ended or let go of.
void TestCommands::snapshotHasTheSelection()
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
void TestCommands::snapshotSharesThePages()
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

void TestCommands::snapshotHasTextBeingTyped()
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

void TestCommands::snapshotOfExistingTextBeingEdited()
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

void TestCommands::snapshotLeavesUnmodifiedDocumentUnmodified()
{
    Canvas canvas;
    QVERIFY(!canvas.widget->editor().isModified());
    const QByteArray before = snapshot(canvas.document());
    QInkDoc::Document copy = canvas.widget->snapshot();
    QCOMPARE(snapshot(copy), before);
    QVERIFY(!canvas.widget->editor().isModified());
}

// A copy of unsaved work is kept a moment after each change.
void TestCommands::drawingWritesACopyAfterIdle()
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

void TestCommands::noCopyForUnchangedDocument()
{
    const QString folder = emptyRecoveryFolder();
    Window w;
    w.window.autosave().writeNow();
    QTest::qWait(200);
    w.window.autosave().finish();
    QVERIFY(recoveryCopies(folder).isEmpty());
}

void TestCommands::noWriteDuringAGesture()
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

void TestCommands::ceilingWritesDuringLongWork()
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

void TestCommands::typingIsProtected()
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

void TestCommands::saveRemovesTheCopy()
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

void TestCommands::undoToSavedRemovesTheCopy()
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

void TestCommands::cancelInTheSaveQuestionKeepsEverything_data()
{
    QTest::addColumn<QByteArray>("action");
    QTest::newRow("closing") << QByteArray("close");
    QTest::newRow("new") << QByteArray("newFile");
    QTest::newRow("open") << QByteArray("openFile");
}

// Cancel in "Do you want to save your changes?" leaves the window, its document and its copy of the
// unsaved work as they are.
void TestCommands::cancelInTheSaveQuestionKeepsEverything()
{
    QFETCH(QByteArray, action);
    const QString folder = emptyRecoveryFolder();
    Window w(60000, 60000);
    w.draw(100);
    bool asked = false;
    const auto answering = answerModals({[&](QWidget *modal) {
        asked = true;
        QTRY_VERIFY(w.window.autosave().isProtected());
        clickButton(QMessageBox::Cancel)(modal);
    }});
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
void TestCommands::windowGoneUnclosedKeepsItsWork()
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

// The system may have no clipboard data at all, not just empty data.
void TestCommands::pasteWithNothingOnTheClipboard()
{
    QGuiApplication::clipboard()->clear();
    QVERIFY(!QGuiApplication::clipboard()->mimeData());
    Window w;
    w.widget->pasteImage();
    w.widget->pasteText();
    QVERIFY(w.widget->editor().document().pages.at(0).elements().empty());
    QCOMPARE(w.widget->currentState(), Widget::State::IDLE);
}

void TestCommands::pasteActionsTellWhatTheyPaste()
{
    MainWindow window;
    QStringList tips;
    for (const QAction *action : window.findChildren<QAction *>()) {
        if (action->text() == QLatin1String("Paste &Image") || action->text() == QLatin1String("Paste &Text")) {
            tips.append(action->statusTip());
        }
    }
    QCOMPARE(tips, QStringList({QStringLiteral("Paste Image"), QStringLiteral("Paste Text")}));
}

// Each status tip of the window's actions goes through the translator.
void TestCommands::statusTipsAreTranslated()
{
    class Marking : public QTranslator
    {
    public:
        QString translate(const char *, const char *text, const char *, int) const override
        {
            return QLatin1Char('~') + QString::fromUtf8(text);
        }
        bool isEmpty() const override
        {
            return false;
        }
    } marking;
    QVERIFY(QCoreApplication::installTranslator(&marking));
    MainWindow window;
    QCoreApplication::removeTranslator(&marking);
    QStringList untranslated;
    for (const QAction *action : window.actions()) {
        if (!action->statusTip().isEmpty() && !action->statusTip().startsWith(QLatin1Char('~'))) {
            untranslated.append(action->statusTip());
        }
    }
    QCOMPARE(untranslated, QStringList());
}

// A window as the user has it writes a copy 3 seconds after a change, and at least every 45: the
// other tests set shorter delays, and would not see these grow.
void TestCommands::copiesAreWrittenSecondsAfterAChange()
{
    MainWindow window;
    QCOMPARE(window.autosave().idleDelay(), 3000);
    QCOMPARE(window.autosave().ceilingDelay(), 45000);
}

// An answer that returns without closing its dialog, as when a check in it fails, still lets the
// dialog's exec() return: the test fails, and those after it run.
void TestCommands::dialogItsAnswerLeavesOpenIsClosed()
{
    const auto answering = answerModals({[](QWidget *) {
        QEXPECT_FAIL("", "said by answerModals", Continue);
    }});
    QMessageBox box(QMessageBox::Question, QString(), QStringLiteral("?"), QMessageBox::Yes | QMessageBox::No);
    box.exec();
    QVERIFY(!box.isVisible());
}

void TestCommands::discardKeepsTheCopyInDiscarded()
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
void TestCommands::discardKeepsARestoredCopyNotYetReplaced()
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
void TestCommands::aCopyOpenedFromItsFolderIsUntitled()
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
void TestCommands::restoringOverAnotherRestoredCopyKeepsBoth()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("kept.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    const QInkDoc::Recovery::Leftover left = leftover(folder, QStringLiteral("kept"), fileName, 4);
    Window w(60000, 60000);
    w.draw(100);
    w.window.autosave().writeNow();
    w.window.autosave().finish();
    const auto answering = answerModals({clickButton(QMessageBox::Discard), chooseFile(fileName), clickButton(QMessageBox::Yes)});
    openFile(w.window);
    w.window.autosave().finish();
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(4));
    QCOMPARE(elementsInCopy(folder + QStringLiteral("/discarded")), size_t(1)); // what was drawn
    QTRY_VERIFY(!QFile::exists(left.copyPath)); // the window's own copy has it
    QCOMPARE(elementsInCopy(folder), size_t(4));
}

void TestCommands::newDocumentIsProtected()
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

void TestCommands::failedWriteShowsOnce()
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
void TestCommands::failedCopyWarningWaitsForThePen()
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
void TestCommands::failedSaveIsKeptAgain()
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
void TestCommands::saveAgainWhileTheFirstIsWritten()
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
void TestCommands::restoredCopyOfUnchangedFileKeepsItsPath()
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
void TestCommands::restoredCopyOfChangedFileHasNoPath()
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

void TestCommands::restoredNewDocumentIsUntitled()
{
    const QString folder = emptyRecoveryFolder();
    const QInkDoc::Recovery::Leftover left = leftover(folder, QString(), QString(), 2);
    Window w;
    QVERIFY(w.window.restore(left));
    QVERIFY(w.widget->editor().document().docName().isEmpty());
    QVERIFY(w.widget->editor().isModified());
    QCOMPARE(w.widget->editor().document().pages.at(0).elements().size(), size_t(2));
}

void TestCommands::leftoverRemovedOnceRestoredCopyIsWritten()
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

void TestCommands::openingAFileWithACopyOffersIt()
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

void TestCommands::declinedCopyGoesToDiscarded()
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

void TestCommands::dialogListsLeftoversNewestFirst()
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

void TestCommands::dialogDiscardMovesToDiscarded()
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

void TestCommands::offerRecoveryRestoresIntoTheFirstWindow()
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
void TestCommands::typingAcrossIdleIsProtected()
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

void TestCommands::pastedControlCharactersDoNotStopSaving_data()
{
    QTest::addColumn<bool>("intoTheTextBox");
    QTest::newRow("into the text box") << true;
    QTest::newRow("Paste Text") << false;
}

// A line break copied from a slide is a vertical tab, which the file cannot hold: the document is
// saved, and copied for recovery, all the same, with a line break in its place.
void TestCommands::pastedControlCharactersDoNotStopSaving()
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
void TestCommands::pastingOnlyControlCharactersAddsNothing()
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
void TestCommands::leftoverRestoredOnOpenIsNotOfferedAgain()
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
void TestCommands::unreadableCopyOnOpenIsKept()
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

void TestCommands::unreadableCopyAtStartIsTold()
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
void TestCommands::leftoverRemovedWhenRestoredDocumentIsSavedAtOnce()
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
void TestCommands::noWriteWhileErasing()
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

// Discard, then the file dialog cancelled: the document stays, and so does its copy.
void TestCommands::discardThenCancelKeepsTheCopy()
{
    const QString folder = emptyRecoveryFolder();
    Window w(60000, 60000);
    w.draw(100);
    const auto answering = answerModals({clickButton(QMessageBox::Discard), [](QWidget *modal) {
                                             if (auto dialog = qobject_cast<QDialog *>(modal)) {
                                                 dialog->reject();
                                             }
                                         }});
    QVERIFY(QMetaObject::invokeMethod(&w.window, "openFile"));
    QVERIFY(w.widget->editor().isModified());
    w.window.autosave().writeNow();
    QCOMPARE(w.elementsInCopy(folder), size_t(1));
    QVERIFY(QDir(folder + QStringLiteral("/discarded")).entryList(QDir::Files).isEmpty());
}

// Closing the offer, rather than answering it, keeps the copy for later.
void TestCommands::closingTheOfferKeepsTheCopy()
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

void TestCommands::saveWritesTheFileThatWasNamed_data()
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
void TestCommands::saveWritesTheFileThatWasNamed()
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
void TestCommands::addingTheSuffixAsksBeforeReplacing()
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

void TestCommands::anUpperCaseSuffixIsKept()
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

void TestCommands::saveAsksWhenTheFileChanged_data()
{
    QTest::addColumn<QMessageBox::StandardButton>("answer");
    QTest::newRow("overwrite") << QMessageBox::Yes;
    QTest::newRow("save as") << QMessageBox::No;
    QTest::newRow("cancel") << QMessageBox::Cancel;
}

// Another program, or another computer through a synced folder, changed the file since it was
// opened: saving over it is the user's choice.
void TestCommands::saveAsksWhenTheFileChanged()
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
void TestCommands::saveDoesNotAskWithoutAReason()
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
void TestCommands::theOtherWindowsSaveIsNotReplacedSilently()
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

// A file a window shows already is not opened a second time: its window comes to the front.
void TestCommands::anOpenFileRaisesItsWindow()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("open.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    Window a;
    QVERIFY(a.window.loadFile(fileName));
    Window b;
    QCOMPARE(MainWindow::windowShowing(fileName), &a.window);
    QCOMPARE(MainWindow::windowShowing(dir.filePath(QStringLiteral("./open.qink"))), &a.window);
    QVERIFY(!MainWindow::windowShowing(dir.filePath(QStringLiteral("other.qink"))));

    const QList<QWidget *> before = QApplication::topLevelWidgets();
    a.window.showMinimized();
    MainWindow::openFromSystem(fileName);
    QVERIFY(!a.window.isMinimized());
    QTRY_VERIFY(a.window.isActiveWindow());
    QVERIFY(otherWindows(before).isEmpty());

    // From another window's File > Open: that window keeps what it shows.
    b.window.activateWindow();
    QTRY_VERIFY(b.window.isActiveWindow());
    {
        const auto choosing = answerModals({chooseFile(fileName)});
        openFile(b.window);
    }
    QTRY_VERIFY(a.window.isActiveWindow());
    QVERIFY(b.widget->editor().document().docName().isEmpty());

    a.window.close();
    QVERIFY(!MainWindow::windowShowing(fileName));
}

// An imported document has no file of its own, nor has the copy of it a crash left: Save asks for a
// name, and never writes the .qink file named as the one imported.
void TestCommands::aRestoredImportHasNoFile()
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
void TestCommands::mojFileIsOfferedItsCopy()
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

void TestCommands::writerStopsWhenTheWindowCloses()
{
    emptyRecoveryFolder();
    Window w;
    QVERIFY(w.window.autosave().isRunning());
    QVERIFY(w.window.close());
    QVERIFY(!w.window.autosave().isRunning());
}

void TestCommands::focusLossWritesACopy()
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

void TestCommands::leavingInMidStrokeWritesACopy()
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

void TestCommands::hidingWritesTheStrokeUnderWay()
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

void TestCommands::windowDeletedInMidStroke()
{
    // The canvas, hidden as its window goes, must not tell a window that is half gone.
    auto w = std::make_unique<Window>(60000, 60000);
    w->pen(QEvent::MouseButtonPress, {100, 300});
    w->pen(QEvent::MouseMove, {200, 300});
    QSignalSpy pushed(&w->widget->editor().undoStack(), &QUndoStack::indexChanged);
    w.reset();
    QCOMPARE(pushed.count(), 1);
}

void TestCommands::saveAsNamesTheNewFile()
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

namespace
{
}

// Save is written on the writer's thread: until the file is written the document is unsaved, its
// copy kept; then it is saved and the copy goes.
void TestCommands::backgroundSaveMarksSavedOnceWritten()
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
void TestCommands::changesDuringSaveStayUnsaved()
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

void TestCommands::failedBackgroundSaveStaysUnsaved()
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
void TestCommands::saveOfADocumentGoneTouchesNothing()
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
void TestCommands::saveShowsSavingUntilWritten()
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

void TestCommands::newerFileOpensWithTheWarning_data()
{
    QTest::addColumn<int>("docVersion");
    QTest::addColumn<int>("pages");
    QTest::addColumn<bool>("warned");
    QTest::newRow("this version") << DOC_VERSION << 1 << false;
    QTest::newRow("a newer version") << DOC_VERSION + 1 << 1 << true;
    QTest::newRow("a newer version, many pages") << DOC_VERSION + 1 << 40 << true;
}

// A file of a newer QInk opens with a warning, once: this version may not show all of it.
void TestCommands::newerFileOpensWithTheWarning()
{
    QFETCH(int, docVersion);
    QFETCH(int, pages);
    QFETCH(bool, warned);
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("later.qink"));
    QByteArray xml = "<QInk docversion=\"" + QByteArray::number(docVersion) + "\">";
    for (int i = 0; i < pages; ++i) {
        xml += "<page width=\"200\" height=\"300\"><layer/></page>";
    }
    xml += "</QInk>";
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(xml), xml.size());
    file.close();

    Window w;
    QStringList texts; // not the titles: macOS shows none, and says so by an empty one
    const std::function<void(QWidget *)> note = [&texts](QWidget *modal) {
        if (auto box = qobject_cast<QMessageBox *>(modal)) {
            texts.append(box->text());
            box->button(QMessageBox::Ok)->click();
        }
    };
    const auto answering = answerModals({note, note});
    QVERIFY(w.window.loadFile(fileName));
    QCOMPARE(texts.size(), warned ? 1 : 0);
    if (warned) {
        QVERIFY2(texts.first().contains(QStringLiteral("newer version of QInk")), qPrintable(texts.first()));
    }
}

// Save would leave out of the file what this version passed over: it asks for another name, and
// Cancel leaves everything as it is. Once saved, the file is this version's own.
void TestCommands::newerFileIsNotSavedOver()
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
void TestCommands::restoredCopyOfANewerFileIsNotSavedOver()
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
void TestCommands::fileForANewerVersionSaysSo()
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

void TestCommands::unreadablePicturesAreSaid_data()
{
    QTest::addColumn<bool>("damaged");
    QTest::newRow("a picture this version cannot show") << false;
    QTest::newRow("a picture damaged in the file") << true;
}

// Placeholders are in their places, and the user is told why and on which pages. The file keeps the
// data, or, if that is damaged, is not saved over.
void TestCommands::unreadablePicturesAreSaid()
{
    QFETCH(bool, damaged);
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    const QByteArray picture = "surely not a picture";
    QByteArray content = *QInkDoc::Container::build({{QStringLiteral("document.xml"),
                                                      "<QInk docversion=\"8\"><page width=\"200\" height=\"300\"/><page width=\"200\" height=\"300\"><layer>"
                                                      "<image src=\"images/a.png\" matrix=\"1 0 0 0 1 0 0 0 1\"/></layer></page></QInk>",
                                                      true},
                                                     {QStringLiteral("images/a.png"), picture, false}});
    if (damaged) {
        content.replace(picture, "SURELY not a picture");
    }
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
    QVERIFY2(told.contains(QStringLiteral("these pages cannot be shown: 2.")), qPrintable(told));
    QCOMPARE(told.contains(QStringLiteral("another name")), damaged);
    w.draw(100);
    if (damaged) {
        const auto cancelling = answerModals({[](QWidget *modal) {
            QVERIFY2(qobject_cast<QFileDialog *>(modal), modal->metaObject()->className());
            static_cast<QDialog *>(static_cast<QFileDialog *>(modal))->reject();
        }});
        QVERIFY(!w.window.saveFile());
        QCOMPARE(bytesOf(fileName), content);
    } else {
        const auto nothingAsked = answerModals({});
        QVERIFY(w.window.saveFile(MainWindow::SaveWait::Yes));
        QVERIFY(bytesOf(fileName).contains(picture));
    }
}

// A file with a number of no use in it opens put right, which is said, and Save asks for another name.
void TestCommands::repairedFileIsSaidAndNotSavedOver()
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

void TestCommands::repairedImportIsSaid()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.xopp"));
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("<xournal><page width=\"200\" height=\"300000\"><background type=\"solid\" color=\"white\" style=\"plain\"/><layer/></page></xournal>");
    }
    Window w;
    QString told;
    const auto answering = answerModals({[&told](QWidget *modal) {
        auto *box = qobject_cast<QMessageBox *>(modal);
        QVERIFY2(box, modal->metaObject()->className());
        told = box->text();
        box->button(QMessageBox::Ok)->click();
    }});
    QVERIFY(w.window.loadFile(fileName));
    QVERIFY2(told.contains(QStringLiteral("Damaged parts")), qPrintable(told));
}

void TestCommands::pdfOfTooLargeAPageIsRefused()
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

// Where reading does not stop at once after a Cancel, the window says that it is stopping, and goes
// on saying so whatever is pressed: it takes no input meanwhile.
void TestCommands::slowStopIsSaid()
{
    QWidget window;
    window.show();
    const auto shown = [&window]() -> QProgressDialog * {
        for (QProgressDialog *dialog : window.findChildren<QProgressDialog *>()) {
            if (dialog->isVisible()) {
                return dialog;
            }
        }
        return nullptr;
    };
    std::atomic_bool release = false;
    QStringList seen;
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QTimer::singleShot(0, &window, [&] {
        const auto finally = qScopeGuard([&release] {
            release = true;
        });
        QTRY_VERIFY(shown());
        seen << shown()->labelText();
        shown()->findChild<QPushButton *>()->click();
        QVERIFY(!shown()); // most often it is over now
        for (int times = 0; times < 2; ++times) {
            QTRY_VERIFY(shown());
            seen << shown()->labelText();
            QVERIFY(!shown()->findChild<QPushButton *>());
            QTest::keyClick(shown(), Qt::Key_Escape);
        }
        QTRY_VERIFY(shown());
    });
    QVERIFY(!opening.run({}, [&release](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        while (!release) {
            QThread::msleep(5);
        }
        return !progress.cancelled();
    }));
    QVERIFY(opening.cancelled());
    QVERIFY(!shown());
    QCOMPARE(seen, QStringList({QStringLiteral("Opening file.qink…"), QStringLiteral("Stopping…"), QStringLiteral("Stopping…")}));

    // Nor is it said while a file is read that nobody cancelled, however long (Qt would show such a
    // dialog of itself after 4 seconds).
    seen.clear();
    QTimer looking;
    connect(&looking, &QTimer::timeout, &window, [&] {
        for (QProgressDialog *dialog : window.findChildren<QProgressDialog *>()) {
            if (dialog->isVisible() && !seen.contains(dialog->labelText())) {
                seen << dialog->labelText();
            }
        }
    });
    looking.start(50);
    BackgroundOpen slow(&window, QStringLiteral("slow.qink"));
    QVERIFY(slow.run({}, [](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &) {
        QThread::msleep(4500);
        return true;
    }));
    looking.stop();
    QCOMPARE(seen, QStringList{QStringLiteral("Opening slow.qink…")});

    // Stopped at once, nothing is said, then or later.
    seen.clear();
    BackgroundOpen quick(&window, QStringLiteral("file.qink"));
    QTimer::singleShot(20, &window, [&quick] {
        quick.cancel();
    });
    QVERIFY(!quick.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        while (!progress.cancelled()) {
            QThread::msleep(5);
        }
        return false;
    }));
    QTest::qWait(BackgroundOpen::ShowAfterMilliseconds + 100);
    QVERIFY(!shown());
}

// Importing an .xopp whose PDF is in another folder asks first, with the PDF's whole path.
void TestCommands::aPdfFromElsewhereIsAskedAbout()
{
    QTemporaryDir dir;
    QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("sent")));
    const QString pdf = dir.filePath(QStringLiteral("payroll.pdf"));
    QVERIFY(PdfFixtures::write(pdf, PdfFixtures::pages({PdfFixtures::Spec()})));
    const QString xopp = dir.filePath(QStringLiteral("sent/homework.xopp"));
    {
        QFile file(xopp);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(
            "<xournal><page width=\"200\" height=\"300\"><background type=\"pdf\" domain=\"absolute\" filename=\"../payroll.pdf\" "
            "pageno=\"1\"/><layer/></page></xournal>");
    }
    for (const bool use : {false, true}) {
        emptyRecoveryFolder();
        Window w;
        QString asked;
        bool byDefault = true;
        QList<std::function<void(QWidget *)>> answers{[&](QWidget *modal) {
            auto *box = qobject_cast<QMessageBox *>(modal);
            QVERIFY2(box, modal->metaObject()->className());
            asked = box->text();
            byDefault = box->defaultButton() == box->button(QMessageBox::Yes);
            box->button(use ? QMessageBox::Yes : QMessageBox::No)->click();
        }};
        if (!use) {
            answers << clickButton(QMessageBox::Ok); // that the page is blank
        }
        const auto answering = answerModals(answers);
        QVERIFY(w.window.loadFile(xopp));
        QVERIFY2(asked.contains(QDir::toNativeSeparators(QFileInfo(pdf).canonicalFilePath())), qPrintable(asked));
        QVERIFY(!byDefault);
        QCOMPARE(w.widget->editor().document().pages.at(0).hasPdf(), use);
    }
}

// A save that fails is said so, naming the file; the document keeps the name it had, unsaved.
void TestCommands::failedSaveWarnsAndKeepsTheOldName()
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
void TestCommands::saveWithoutMemorySaysSo()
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
void TestCommands::exportWithoutMemorySaysSo()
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
void TestCommands::closeWaitsForTheSaveUnderWay()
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
void TestCommands::saveInTheCloseQuestionWaits()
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
void TestCommands::failedSaveThenSavedKeepsTheName()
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
void TestCommands::failedSavesGiveBackTheFirstName()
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
void TestCommands::failedSaveOfADocumentGoneKeepsTheNewName()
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
void TestCommands::undoDuringSaveKeepsACopy()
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
void TestCommands::saveWarningWaitsForThePen()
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
void TestCommands::saveAfterStopMarksSaved()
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

void TestCommands::discardOnNewMovesTheCopy()
{
    const QString folder = emptyRecoveryFolder();
    Window w(60000, 60000);
    w.draw(100);
    const auto answering = answerModals({[&w](QWidget *modal) {
        QTRY_VERIFY(w.window.autosave().isProtected()); // the copy is written, as in the test above
        clickButton(QMessageBox::Discard)(modal);
    }});
    QVERIFY(QMetaObject::invokeMethod(&w.window, "newFile"));
    QVERIFY(w.widget->editor().document().pages.at(0).elements().empty());
    w.window.autosave().finish();
    QVERIFY(recoveryCopies(folder).isEmpty());
    QCOMPARE(::elementsInCopy(folder + QStringLiteral("/discarded")), size_t(1));
}

void TestCommands::cloneWindowWritesACopy()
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
void TestCommands::closeDoesNotWaitForACopy()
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

void TestCommands::offerLaterKeepsLeftovers()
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
void TestCommands::offerSkipsACopyRestoredMeanwhile()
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
void TestCommands::offeredCopyIsClaimed()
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

void TestCommands::offerDiscardAllMovesThem()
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

void TestCommands::narrowPagesThumbnailIsBounded()
{
    // A page of 20 by 14400 points, which Page Settings takes: as wide as the list, its thumbnail
    // would be 110,880 pixels high (F-089).
    PanelWindow w({842, 14400, 842});
    w.canvas->editor().setPageSettings(1, QSizeF(20, 14400), Qt::white, QInkDoc::PageBackground());
    const QRectF first = w.list->thumbnailRect(0);
    const QRectF narrow = w.list->thumbnailRect(1);
    QVERIFY(narrow.height() <= 3 * first.width() + 1);
    QVERIFY(qAbs(narrow.width() / narrow.height() - 20.0 / 14400) < 1e-6);
    QVERIFY(qAbs(narrow.center().x() - first.center().x()) < 0.01);
    QVERIFY(w.list->heightForWidth(w.list->width()) < 10 * w.list->width());
    // Its place is as wide as any page's, to be tapped and dragged by.
    const QPointF beside(first.left() + 5, narrow.center().y());
    QCOMPARE(w.list->pageAt(beside), std::optional<size_t>(1));
    w.canvas->scrollDocumentToPageNum(1);
    QTRY_VERIFY(w.list->isThumbnailCurrent(1));
    const QSize pixels = w.list->thumbnail(1).size();
    QVERIFY2(qint64(pixels.width()) * pixels.height() < 1'000'000, qPrintable(QStringLiteral("%1 x %2").arg(pixels.width()).arg(pixels.height())));
}

void TestCommands::pageTooLargeForItsPictureIsWrittenOn()
{
    // Its picture is coarser than the screen and shown stretched (F-059): what is written
    // and undone shows where it is, and the page is drawn once, not over and over.
    if (qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) {
        QSKIP("a page of 256 MB: once is enough");
    }
    Canvas canvas((QString()));
    canvas.widget->editor().setPageSettings(0, QSizeF(14400, 1200), Qt::white, QInkDoc::PageBackground());
    canvas.widget->setMaxZoom(10.0);
    canvas.widget->zoomTo(3.0);
    canvas.area.horizontalScrollBar()->setValue(0); // the page's corner in view
    canvas.area.verticalScrollBar()->setValue(0);
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    canvas.widget->setPenColor(Qt::black);
    canvas.widget->setPenWidth(4.0);
    const PageRenderer &renderer = canvas.widget->pageRenderer();
    const auto settled = [&] {
        return renderer.current(0, {canvas.widget->zoom(), canvas.widget->devicePixelRatio()});
    };
    QTRY_VERIFY_WITH_TIMEOUT(settled(), 30000);
    const QPixmap &buffer = renderer.buffers().at(0);
    QVERIFY(qint64(buffer.width()) * buffer.height() <= PageRenderer::MaxPicturePixels);
    QVERIFY(renderer.pictureZoom(0) < 0.9 * canvas.widget->zoom());

    const auto inkAt = [&](QPoint at) {
        const QImage image = pictureOf(*canvas.widget, QRect(at - QPoint(10, 10), QSize(21, 21)));
        return image.pixelColor(image.width() / 2, image.height() / 2).lightness() < 100;
    };
    canvas.pen(QEvent::MouseButtonPress, QPointF(100, 300));
    canvas.pen(QEvent::MouseMove, QPointF(500, 300));
    QVERIFY(inkAt(QPoint(300, 300))); // while it is drawn
    QVERIFY(!inkAt(QPoint(300, 330)));
    // The small areas repainted around the pen fit what is beside them: no seams.
    const QRect large(250, 280, 100, 40);
    const QImage whole = pictureOf(*canvas.widget, large);
    for (int y = 290; y < 310; ++y) {
        const QImage small = pictureOf(*canvas.widget, QRect(290, y, 21, 5));
        QCOMPARE(small, whole.copy(QRect(QPoint(290, y) - large.topLeft(), QSize(21, 5))));
    }
    canvas.pen(QEvent::MouseButtonRelease, QPointF(500, 300));
    QVERIFY(inkAt(QPoint(300, 300)));

    canvas.widget->undo();
    QTRY_VERIFY_WITH_TIMEOUT(!inkAt(QPoint(300, 300)), 30000);
    canvas.widget->redo();
    QTRY_VERIFY_WITH_TIMEOUT(inkAt(QPoint(300, 300)), 30000);
    QTRY_VERIFY_WITH_TIMEOUT(settled(), 30000);
    QTRY_COMPARE_WITH_TIMEOUT(canvas.widget->drawQueue().unfinished(), 0, 30000);
    const int drawn = PageDrawQueue::drawnToTheEnd();
    canvas.widget->updateAllPageBuffers();
    QCOMPARE(canvas.widget->drawQueue().unfinished(), 0);
    QCOMPARE(PageDrawQueue::drawnToTheEnd(), drawn);

    // Come into view, with its paper alone, it can be written on at once.
    QInkDoc::Document document = canvas.document();
    PageRenderer coming(document);
    PageDrawQueue queue;
    coming.setQueue(&queue);
    const PageRenderer::Settings settings{canvas.widget->zoom(), canvas.widget->devicePixelRatio()};
    coming.requestPages(settings, 0, 0, 0, 0);
    QCOMPARE(coming.pictureZoom(0), 0.0);
    QCOMPARE(coming.bufferZoom(0), PageRenderer::pictureSettings(document.pages.at(0), settings).zoom);
}

void TestCommands::pdfPageTooLargeIsDrawnAtItsPicturesSize()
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

QInkDoc::Text textAt(const QString &string, QPointF at)
{
    QInkDoc::Text text;
    text.m_text = string;
    text.m_font.setPointSizeF(12);
    text.m_transform = QTransform::fromTranslate(at.x(), at.y());
    return text;
}

// The page's elements by kind, in its order.
QString kinds(const QInkDoc::Page &page)
{
    QString all;
    for (const auto &element : page.elements()) {
        all += dynamic_cast<const QInkDoc::Text *>(element.get()) ? u'T' : u'S';
    }
    return all;
}

// Opens the first text of the first page with a tap of the text tool.
QPlainTextEdit *openText(Canvas &canvas)
{
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    const QPointF at = canvas.widget->pageLayout().toCanvas(canvas.document().pages.at(0).elements().at(0)->boundingRect().center(), 0);
    canvas.pen(QEvent::MouseButtonPress, at);
    canvas.pen(QEvent::MouseButtonRelease, at);
    return canvas.widget->findChild<QPlainTextEdit *>();
}

}

void TestCommands::wordStillComposedGoesOnThePage()
{
    // An on-screen keyboard, or an input method, composes a word in the editor and gives it only
    // when it is done, such as at the next space. A text that ends first keeps the word.
    Canvas canvas{QString()};
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(200, 200)).toPoint());
    QTest::keyClicks(edit, QStringLiteral("hello !"));
    QTest::keyClick(edit, Qt::Key_Left);
    QInputMethodEvent compose(QStringLiteral("world"), {});
    QApplication::sendEvent(edit, &compose);
    QCOMPARE(edit->toPlainText(), QStringLiteral("hello !")); // not in the text yet
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(500, 500)).toPoint());
    QCOMPARE(canvas.page().elements().size(), size_t(1));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(canvas.page().elements().at(0).get())->m_text, QStringLiteral("hello world!"));

    // The only word, ended by another tool. Nothing of the first text comes along.
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(200, 400)).toPoint());
    QApplication::sendEvent(edit, &compose);
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QCOMPARE(canvas.page().elements().size(), size_t(2));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(canvas.page().elements().at(1).get())->m_text, QStringLiteral("world"));
}

void TestCommands::blankTextIsNotAdded_data()
{
    QTest::addColumn<QString>("typed");
    QTest::newRow("nothing") << QString();
    QTest::newRow("a space") << QStringLiteral(" ");
    QTest::newRow("a line break") << QStringLiteral("\n");
    QTest::newRow("spaces, a tab and line breaks") << QStringLiteral("  \t\n \n");
}

void TestCommands::blankTextIsNotAdded()
{
    // Nothing of it would show: it is no element, no undo step, and in no recovery copy.
    QFETCH(QString, typed);
    Canvas canvas{QString()};
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(200, 200)).toPoint());
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    edit->insertPlainText(typed);
    QVERIFY(canvas.widget->snapshot().pages.at(0).elements().empty());
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QVERIFY(!edit->isVisible());
    QVERIFY(canvas.page().elements().empty());
    QCOMPARE(canvas.stack().count(), 0);
}

void TestCommands::textEditedToBlankIsRemoved()
{
    // As a text emptied is. One that was blank before, from an older file, stays while it is not
    // changed.
    Canvas canvas{QString()};
    QInkDoc::Text text;
    text.m_font.setPointSizeF(12);
    text.m_transform = QTransform::fromTranslate(100, 100);
    text.m_text = QStringLiteral("Hello");
    canvas.page().appendElement(text.clone());
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    const auto open = [&] {
        canvas.widget->setCurrentTool(Widget::Tool::TEXT);
        const QPointF onText = canvas.widget->pageLayout().toCanvas(canvas.page().elements().at(0)->boundingRect().center(), 0);
        QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, onText).toPoint());
    };
    open();
    QCOMPARE(edit->toPlainText(), QStringLiteral("Hello"));
    edit->setPlainText(QStringLiteral(" \n"));
    QVERIFY(canvas.widget->snapshot().pages.at(0).elements().empty());
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QVERIFY(canvas.page().elements().empty());
    canvas.stack().undo();
    QCOMPARE(canvas.page().elements().size(), size_t(1));

    canvas.page().removeElementAt(0);
    text.m_text = QStringLiteral("    \n    ");
    canvas.page().appendElement(text.clone());
    open();
    QVERIFY(edit->isVisible());
    QCOMPARE(edit->toPlainText(), text.m_text);
    QCOMPARE(canvas.widget->snapshot().pages.at(0).elements().size(), size_t(1));
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QCOMPARE(canvas.page().elements().size(), size_t(1));
}

void TestCommands::textOpenedAndClosedIsUnchanged_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<bool>("typedAndTakenBack");
    QTest::newRow("looked at") << QStringLiteral("Hello") << false;
    QTest::newRow("typed and taken back") << QStringLiteral("Hello") << true;
    QTest::newRow("with a no-break space") << QStringLiteral("5\u00a0km") << false; // the editor gives a plain one
}

void TestCommands::textOpenedAndClosedIsUnchanged()
{
    // It stays under what was drawn over it, and there is nothing to undo or save (F-035).
    QFETCH(QString, text);
    QFETCH(bool, typedAndTakenBack);
    Canvas canvas{QString()};
    canvas.page().appendElement(textAt(text, {100, 100}).clone());
    canvas.page().appendElement(strokeAt(300, 300));
    const QByteArray before = snapshot(canvas.page());
    QPlainTextEdit *edit = openText(canvas);
    QVERIFY(edit && edit->isVisible());
    QCOMPARE(kinds(canvas.page()), QStringLiteral("S"));
    QVERIFY(!canvas.widget->editor().isModified());
    QCOMPARE(snapshot(canvas.widget->snapshot().pages.at(0)), before);
    if (typedAndTakenBack) {
        edit->insertPlainText(QStringLiteral("x"));
        edit->textCursor().deletePreviousChar();
        QCOMPARE(edit->toPlainText(), text);
    }
    canvas.widget->finishEditing();
    QVERIFY(!edit->isVisible());
    QCOMPARE(snapshot(canvas.page()), before);
    QCOMPARE(canvas.stack().count(), 0);
    QVERIFY(!canvas.widget->editor().isModified());
}

void TestCommands::editedTextStaysInItsPlace()
{
    Canvas canvas{QString()};
    canvas.page().appendElement(textAt(QStringLiteral("Hello"), {100, 100}).clone());
    canvas.page().appendElement(strokeAt(300, 300));
    const QByteArray before = snapshot(canvas.page());
    openText(canvas)->setPlainText(QStringLiteral("Hello again"));
    canvas.widget->finishEditing();
    QCOMPARE(kinds(canvas.page()), QStringLiteral("TS"));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(canvas.page().elements().at(0).get())->m_text, QStringLiteral("Hello again"));
    QCOMPARE(canvas.stack().count(), 1);
    canvas.widget->undo();
    QCOMPARE(snapshot(canvas.page()), before);
    // Emptied, it is gone, in one step too.
    openText(canvas)->clear();
    canvas.widget->finishEditing();
    QCOMPARE(kinds(canvas.page()), QStringLiteral("S"));
    canvas.widget->undo();
    QCOMPARE(snapshot(canvas.page()), before);
}

void TestCommands::cutRedoneAfterACopiedPagePastesNoElements()
{
    // Cut, Undo, Copy Page, Redo: a page is what was copied last, not the elements cut (F-036).
    Canvas canvas{QString()};
    canvas.page().appendElement(strokeAt(10, 10));
    canvas.select(QRectF(0, 0, 100, 100));
    canvas.widget->cut();
    QVERIFY(!Widget::clipboard().empty());
    canvas.widget->undo();
    Canvas other{QString()};
    other.widget->copyPage(0);
    canvas.widget->redo();
    QVERIFY(Widget::clipboard().empty());
    const int steps = canvas.stack().count();
    canvas.widget->paste();
    QCOMPARE(canvas.stack().count(), steps);
    QGuiApplication::clipboard()->clear();
}

void TestCommands::pageSettingsUnchangedAreNoUndoStep()
{
    MainWindow window;
    auto *widget = window.findChild<Widget *>();
    widget->pageAddEnd();
    QInkDoc::Editor &editor = widget->editor();
    editor.setPageSettings(1, QSizeF(400, 300), Qt::white, QInkDoc::PageBackground());
    const int steps = editor.undoStack().count();
    const auto settings = [&window](bool all) {
        const auto answering = answerModals({[all](QWidget *modal) {
            modal->findChild<QCheckBox *>(QStringLiteral("applyToAll"))->setChecked(all);
            qobject_cast<QDialog *>(modal)->accept();
        }});
        for (QAction *action : window.findChildren<QAction *>()) {
            if (action->text() == u"Page Settings…") {
                action->trigger();
                return;
            }
        }
    };
    settings(false);
    QCOMPARE(editor.undoStack().count(), steps);
    settings(true); // the other page's are another size's
    QCOMPARE(editor.undoStack().count(), steps + 1);
}

QTEST_MAIN(TestCommands)

// Not an undo command either: the text editor shows text as large as the page will, and where it
// will be. A text's point size is in page units, so at zoom 2 a text of 24 points is 48 pixels.
void TestCommands::textEditorMatchesThePage_data()
{
    QTest::addColumn<qreal>("zoom");
    QTest::newRow("zoom 1") << 1.0;
    QTest::newRow("zoom 2") << 2.0;
}

void TestCommands::textEditorMatchesThePage()
{
    QFETCH(qreal, zoom);

    Canvas canvas{QString()};
    canvas.widget->zoomTo(zoom);
    QFont font(QStringLiteral("Sans Serif"));
    font.setPointSizeF(24);
    canvas.widget->setPenFont(font);
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(120, 120)).toPoint());

    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    QVERIFY(edit->isVisible());
    QFont expected = font;
    expected.setPixelSize(static_cast<int>(24 * zoom));
    QCOMPARE(QFontMetricsF(edit->font(), edit).height(), QFontMetricsF(expected, edit).height());

    const QPointF editPos = canvas.widget->fromView(edit->pos()); // on the canvas

    // The editor's top is where the text's top will be on the page: half the text's size above the pen.
    QTest::keyClicks(edit, QStringLiteral("Hi"));
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(300, 400)).toPoint());
    QCOMPARE(canvas.page().elements().size(), size_t(1));
    auto text = dynamic_cast<const QInkDoc::Text *>(canvas.page().elements().at(0).get());
    QVERIFY(text);
    QCOMPARE(text->m_text, QStringLiteral("Hi"));
    const QPointF topLeft(text->m_transform.dx(), text->m_transform.dy());
    QCOMPARE(topLeft, QPointF(120, 120) / zoom - QPointF(0, 12));
    QCOMPARE(qRound(editPos.y()), qRound(canvas.widget->pageLayout().toCanvas(topLeft, 0).y()));
}

namespace
{

PdfFixtures::Spec pdfPageOf(QSizeF size)
{
    PdfFixtures::Spec spec;
    spec.size = size;
    return spec;
}

// A PDF of pages of these sizes, written into dir; its path.
QString pdfFile(const QTemporaryDir &dir, const QString &name, const std::vector<QSizeF> &sizes, const QByteArray &password = {})
{
    std::vector<PdfFixtures::Spec> specs;
    for (const QSizeF &size : sizes) {
        specs.push_back(pdfPageOf(size));
    }
    const QString fileName = dir.filePath(name);
    if (!PdfFixtures::write(fileName, PdfFixtures::pages(specs, password))) {
        qFatal("cannot write the PDF");
    }
    return fileName;
}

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

void TestCommands::openPdfMakesAnUnsavedDocument()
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

void TestCommands::openPdfAsksForThePassword()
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
void TestCommands::cancelWhileOpeningLeavesTheWindowAsItWas()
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

void TestCommands::passwordAskedOnMainThreadWhileOpening()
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

// Closing the window while a file opens stops the opening; the window stays until it has ended.
void TestCommands::closingWhileOpeningCancels()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    Window w;
    std::optional<bool> closed;
    w.window.setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
        closed = w.window.close();
        return QByteArray("secret");
    });
    QVERIFY(!w.window.loadFile(pdf));
    QCOMPARE(closed, std::optional<bool>(false));
    QVERIFY(w.window.wasCancelled());
    QVERIFY(w.window.isVisible());
    QVERIFY(!w.widget->editor().document().pages[0].hasPdf());
    QTRY_VERIFY(!w.window.isVisible()); // closed once the reading has stopped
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
void TestCommands::exitDoesNotWaitForACopy()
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

// While QInk waits for a long save to end (Save on Exit), it says so, rather than seem stuck.
void TestCommands::saveOnExitShowsProgress()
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

// While a file is read, the window takes no input: what was drawn would be lost to the file opened.
void TestCommands::inputIgnoredWhileOpening()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    Window w;
    std::optional<size_t> drawn;
    w.window.setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
        w.pen(QEvent::MouseButtonPress, {100, 100});
        w.pen(QEvent::MouseMove, {150, 120});
        w.pen(QEvent::MouseButtonRelease, {150, 120});
        drawn = w.widget->editor().document().pages.at(0).elements().size();
        return QByteArray("secret");
    });
    QVERIFY(w.window.loadFile(pdf));
    QCOMPARE(drawn, std::optional<size_t>(0));
}

// Nor do other windows: their dialog, once shown, blocks them too.
void TestCommands::inputToOtherWindowsIgnoredWhileOpening()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    Window w;
    Window other;
    w.window.setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
        other.pen(QEvent::MouseButtonPress, {100, 100});
        other.pen(QEvent::MouseMove, {150, 120});
        other.pen(QEvent::MouseButtonRelease, {150, 120});
        return QByteArray("secret");
    });
    QVERIFY(w.window.loadFile(pdf));
    QCOMPARE(other.widget->editor().document().pages.at(0).elements().size(), size_t(0));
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
void TestCommands::exportPdfShowsProgressAndCancels()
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
void TestCommands::exportWhileEditingIsRefused()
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
void TestCommands::exportXournalppShowsProgressAndCancels()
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

// A second file asked for while one is read is refused, not read inside the first.
void TestCommands::secondOpenWhileOpeningIsRefused()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    Window w;
    std::optional<bool> second;
    w.window.setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
        second = w.window.loadFile(dataFile(QStringLiteral("MrWriter.moj")));
        return QByteArray("secret");
    });
    QVERIFY(w.window.loadFile(pdf));
    QCOMPARE(second, std::optional<bool>(false));
    QVERIFY(w.widget->editor().document().pages[0].hasPdf());
}

// A file the system asks QInk to open (macOS) while a window reads one waits for that to end.
void TestCommands::openFromSystemWaitsForAnOpening()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    const auto openWindows = [] {
        QList<MainWindow *> windows;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *window = qobject_cast<MainWindow *>(widget); window && window->isVisible()) {
                windows << window;
            }
        }
        return windows;
    };
    Window w;
    const qsizetype before = openWindows().size();
    std::optional<qsizetype> during;
    w.window.setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
        MainWindow::openFromSystem(dataFile(QStringLiteral("MrWriter.moj")));
        during = openWindows().size();
        return QByteArray("secret");
    });
    QVERIFY(w.window.loadFile(pdf));
    QCOMPARE(during, std::optional<qsizetype>(before));
    QTRY_COMPARE(openWindows().size(), before + 1);
    for (MainWindow *window : openWindows()) {
        if (window != &w.window) {
            QVERIFY(window->close());
            delete window;
        }
    }
}

// A file that opens at once shows no progress at any moment.
void TestCommands::quickFileShowsNoProgress()
{
    emptyRecoveryFolder();
    Window w;
    bool seen = false;
    QTimer probe;
    probe.setInterval(10);
    QObject::connect(&probe, &QTimer::timeout, &w.window, [&] {
        for (QProgressDialog *dialog : w.window.findChildren<QProgressDialog *>()) {
            seen = seen || dialog->isVisible();
        }
    });
    probe.start();
    QVERIFY(w.window.loadFile(dataFile(QStringLiteral("MrWriter.moj"))));
    QTest::qWait(BackgroundOpen::ShowAfterMilliseconds + 200);
    QVERIFY(!seen);
}

// Text read on the reading thread measures its fonts there, and shows as read on the main thread.
void TestCommands::textReadOnTheThreadShowsTheSame()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    QInkDoc::Document saved;
    QInkDoc::Text text;
    text.m_text = QStringLiteral("Hello, threads");
    text.m_color = QInkDoc::black;
    text.m_font = QFont(QStringLiteral("Sans Serif"), 14);
    text.m_transform = QTransform::fromTranslate(40, 60);
    saved.pages.edit(0).appendElement(text.clone());
    const QString file = dir.filePath(QStringLiteral("text.qink"));
    QVERIFY(saved.saveQInk(file));
    QInkDoc::Document onMain;
    QVERIFY(onMain.loadQInk(file));

    Window w;
    QThread *mainThread = qApp->thread();
    QVERIFY(w.window.loadFile(file));
    QCOMPARE(QThread::currentThread(), mainThread);
    QCOMPARE(pageSummary(w.widget->editor().document().pages.at(0)), pageSummary(onMain.pages.at(0)));
}

void TestCommands::openDamagedPdfChangesNothing()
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

void TestCommands::insertPdfAddsAllPagesAfterTheCurrentOne()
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

void TestCommands::insertPdfIsOneUndo()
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

void TestCommands::insertSecondPdfKeepsBoth()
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

void TestCommands::pageAddedAfterAPdfPageTakesItsSize()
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

void TestCommands::pageSettingsKeepAPdfPagesPaper()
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

void TestCommands::pageSettingsDialogLocksAPdfPage()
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

void TestCommands::pageSettingsForAllSkipPdfPages()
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

// A PDF with a red square whose centre is at (40, 80) from the top left of its 200 by 300 page.
QString redSquarePdf(const QTemporaryDir &dir, const QString &name = QStringLiteral("red.pdf"), int pages = 1)
{
    PdfFixtures::Spec spec;
    spec.size = QSizeF(200, 300);
    spec.redSquare = QRectF(20, 200, 40, 40);
    const QString fileName = dir.filePath(name);
    if (!PdfFixtures::write(fileName, PdfFixtures::pages(std::vector<PdfFixtures::Spec>(size_t(pages), spec)))) {
        qFatal("cannot write the PDF");
    }
    return fileName;
}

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

void TestCommands::pdfPageShowsOnTheCanvas()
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

void TestCommands::strokesStayOverThePdf()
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

void TestCommands::noPdfPictureWhileThePenIsDown()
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

void TestCommands::zoomAsksForTheNewSize()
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

void TestCommands::hugePdfDrawsOnlyThePagesInView()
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

void TestCommands::failedPageShowsPaperOnce()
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
void TestCommands::pdfPageWithoutMemoryShowsPaper()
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

void TestCommands::cacheStaysInBudget()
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

void TestCommands::closingWhileDrawingIsSafe()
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

void TestCommands::newDocumentDropsLateResults()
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
void TestCommands::newDocumentLetsThePdfGo()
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
void TestCommands::lateOldSizeKeepsThePageSharp()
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
void TestCommands::closingDoesNotWaitForTheDrawing()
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

void TestCommands::pdfThumbnailShowsThePdf()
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
void TestCommands::pdfPictureKeepsTheThumbnailShown()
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

void TestCommands::duplicatePdfPageSharesThePdf()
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

void TestCommands::copyPastePdfPageAcrossDocuments()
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

void TestCommands::pastedPdfPageReusesTheSameSource()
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

void TestCommands::protectedPdfPasteAsksForThePassword()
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

void TestCommands::clipboardNeverHoldsThePassword()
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
void TestCommands::restoredCopyShowsItsPdf()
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

// A document opened from a PDF and never saved is exported beside the PDF, never over it.
void TestCommands::exportNameOfAnOpenedPdf()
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
void TestCommands::exportNameOfASavedDocument()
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

void TestCommands::exportWritesTheFile()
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
void TestCommands::failedExportIsTold()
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
void TestCommands::xoppOnAProtectedPdfAsksThePassword()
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

// A copy whose PDF's password is not given at start is skipped: not told as unreadable, not asked
// again in a window of its own, and kept.
void TestCommands::restoreCancelledAtStartIsNotUnreadable()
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
void TestCommands::restoreCancelledOnOpeningOpensNothing()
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

// Asked to quit while a file is read, the reading is stopped and nothing waits for good: not even
// a reading thread asking a password on the main thread.
void TestCommands::backgroundOpenEndsWhenTheAppQuits()
{
    QWidget window;
    window.show();
    bool asked = false;
    const QInkDoc::Pdf::PasswordPrompt prompt = [&asked](const QString &, bool) -> std::optional<QByteArray> {
        asked = true;
        return QByteArray("secret");
    };
    QSemaphore quit;
    QTimer::singleShot(50, qApp, [&quit] {
        QCoreApplication::exit(0);
        quit.release();
    });
    std::atomic_bool stopped = false;
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    const bool opened = opening.run(prompt, [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &ask) {
        quit.acquire();
        QThread::msleep(150); // the main thread leaves its loop
        ask(QStringLiteral("locked.pdf"), false);
        for (int i = 0; i < 1000 && !progress.cancelled(); ++i) {
            QThread::msleep(10);
        }
        stopped = progress.cancelled();
        return !progress.cancelled();
    });
    // The quit asked ends once the application's own loop has run: later loops run again. Before the
    // checks, so that one that fails does not end the loops of the tests after this one.
    QTimer::singleShot(0, qApp, [] {
        QCoreApplication::exit(0);
    });
    QCoreApplication::exec();
    QVERIFY(!opened);
    QVERIFY(opening.cancelled());
    QVERIFY(stopped.load());
    QVERIFY(!asked); // the reading was stopped: nothing to ask
}

namespace SizeLimit = QInkDoc::SizeLimit;

void TestCommands::cleanup()
{
    SizeLimit::setMachineMemoryForTests(0);
    SizeLimit::setAskAboveForTests(0);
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
void TestCommands::openLargeAsksYesOpens()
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
void TestCommands::openLargeNoKeepsWindow()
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
void TestCommands::openTooLargeTellsAndKeepsWindow()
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
void TestCommands::restoreLargeCopyAsks()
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
void TestCommands::insertPdfAsks()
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
void TestCommands::importXoppTooLargeTells()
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
void TestCommands::tooLargeSaveAskedThenWritten()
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
void TestCommands::tooLargeSaveCancelLeavesUnsaved()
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
void TestCommands::tooLargeSaveAskedOnce()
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
void TestCommands::tooLargeSaveDuringCloseIsAsked()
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
void TestCommands::largeButOpenableSaveNotAsked()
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
void TestCommands::tooLargeSaveWaitsForThePenToLift()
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
void TestCommands::exportTooLargeAsksThenWrites()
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

void TestCommands::exportTooLargeCancelWritesNothing()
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
void TestCommands::twoTooLargeSavesInFlightAskOnce()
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
void TestCommands::cancelWinsOverASaveFinishedMeanwhile()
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

#include "tst_commands.moc"
