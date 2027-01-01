// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the undo commands on a real canvas, and for what makes them: the eraser, the grid, page
// settings, copy and paste, and pictures dropped. Most set up a Widget inside a scroll area, the way
// MainWindow does, so that what the canvas shows (its state, page buffers and size) is checked too.
// tst_editor checks the commands on an editor alone.

#include "answermodals.h"
#include "app/canvas/widget.h"
#include "app/panels/snippetstore.h"
#include "app/ui/mainwindow.h"
#include "app/ui/pagesettingsdialog.h"
#include "apptests.h"
#include "canvasview.h"
#include "core/editing/commands.h"
#include "core/formats/clipboardformat.h"
#include "core/formats/container.h"
#include "core/formats/qinkdoc.h"
#include "core/model/image.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "dragevents.h"
#include "pagesummary.h"
#include "panelwindow.h"
#include "photofixture.h"
#include "savingwindow.h"
#include "testcanvas.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QPageSize>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QScrollBar>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <cmath>
#include <tuple>
#include <utility>

using QInkDoc::Stroke;
using State = Widget::State;

class TestCommands : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void pasteActionTakesElementsFromAnotherQInk();
    void copiedPageIsNoElementsToPaste();
    void cutWithoutASelectionLeavesTheClipboard();
    void copiedPagePastesWhole();
    void copyPutsQInkElementsOnTheClipboard();
    void pasteTakesElementsFromAnotherQInk();
    void pageFromAnotherQInkPastes();
    void pageActionsByNumberFinishEditingAndUndo();
    void pageActionsGoByThePageInView_data();
    void pageActionsGoByThePageInView();
    void addingAPageAtTheEndFinishesEditing();
    void theOnlyPageIsNotRemoved();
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
    void eraserStrokeIsOneUndoStep();
    void eraserSplitsWhileASaveHoldsThePage();
    void eraserErasesStrokeWithoutWidth();
    void eraserThatErasesNothingIsNoUndoStep();
    void eraserReachesAsFarAsItsCursor_data();
    void eraserReachesAsFarAsItsCursor();
    void eraserCutsAGapAsWideAsItsCursor_data();
    void eraserCutsAGapAsWideAsItsCursor();
    void eraserKeepsTheWidthOfWhatItLeaves();
    void eraserKeepsTheTurnOfWhatItLeaves();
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
    void pageSettingsFinishTheText();
    void pageSettingsDialogOffersXournalsPapers();
    void pageSettingsLineColourFollowsThePageColour();
    void pageSettingsKeepCanvasInPlace();
    void pasteCutDelete();
    void undoAllRestoresDocument();
    void dragTheSelection();
    void turnedSelectionKeepsItsBox();
    void cutRedoneAfterACopiedPagePastesNoElements();
    void pageSettingsUnchangedAreNoUndoStep();
    void editsMarkTheDocumentModified_data();
    void editsMarkTheDocumentModified();
    void undoingToTheSavedStateIsUnmodified();
    void removingThePageOfTheSelection();
    void pasteWithNothingOnTheClipboard();
    void pasteActionsTellWhatTheyPaste();
    void dropWaitsForTextEditing();
    void droppedPhotoLiesUpright();
    void droppedPictureSnapsToTheGrid();
    void dropOfNoPictureChangesNothing();
    void pictureBesideThePagesIsRefused();
    void pasteMovesByTheGrid_data();
    void pasteMovesByTheGrid();
    void clipboardTellsWhatHappensInOrder_data();
    void clipboardTellsWhatHappensInOrder();
    void systemClipboardGetsAPictureTwiceAsFine_data();
    void systemClipboardGetsAPictureTwiceAsFine();
    void nothingToCopyOrCutLeavesTheClipboards();
    void pasteWaitsForTextEditing();
    void pasteAtAPlaceFinishesTheText();
    void pagePastesOnlyWithinTheDocument();
    void pictureLandsWhereTheViewIsOnceTheSelectionIsLetGo();
    void tooLargePictureIsMadeSmallerAndSaysSo();
};

void TestCommands::initTestCase()
{
    prepareAppTests();
}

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

void TestCommands::eraserKeepsTheTurnOfWhatItLeaves()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.draw({{100, 100}, {300, 100}});
    canvas.widget->selectAll();
    canvas.widget->rotateSelection(-90);
    canvas.widget->letGoSelection();
    QCOMPARE(canvas.stroke(0, 0)->angle(), 90.0);

    canvas.widget->setCurrentTool(Widget::Tool::ERASER);
    canvas.draw({{200, 100}}); // its middle, which it was turned about
    QCOMPARE(canvas.page().elements().size(), size_t(2));
    QCOMPARE(canvas.stroke(0, 0)->angle(), 90.0);
    QCOMPARE(canvas.stroke(0, 1)->angle(), 90.0);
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

// Text being written goes on the page before Page Settings asks, so that its undo step comes first.
void TestCommands::pageSettingsFinishTheText()
{
    MainWindow window;
    auto widget = window.findChild<Widget *>();
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    widget->setCurrentTool(Widget::Tool::TEXT);
    QTest::mouseClick(widget, Qt::LeftButton, {}, onWidget(*widget, QPointF(120, 120)).toPoint());
    QCOMPARE(widget->currentState(), Widget::State::TEXTING);
    widget->findChild<QPlainTextEdit *>()->insertPlainText(QStringLiteral("Hello"));
    Widget::State whileAsking = Widget::State::TEXTING;
    const auto answering = answerModals({[&](QWidget *modal) {
        whileAsking = widget->currentState();
        closeModal(modal);
    }});
    window.pageSettings();
    QVERIFY(whileAsking != Widget::State::TEXTING);
    QCOMPARE(widget->editor().document().pages.at(0).elements().size(), size_t(1));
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

void TestCommands::pageActionsGoByThePageInView_data()
{
    using Action = void (Widget::*)();
    QTest::addColumn<Action>("action");
    QTest::addColumn<QList<qreal>>("widths"); // of the pages then; a new page takes that of the page before it, or of the first
    QTest::addColumn<int>("added"); // the new page
    QTest::newRow("before") << &Widget::pageAddBefore << QList<qreal>{500, 500, 600, 700, 800} << 1;
    QTest::newRow("after") << &Widget::pageAddAfter << QList<qreal>{500, 600, 600, 700, 800} << 2;
    QTest::newRow("beginning") << &Widget::pageAddBeginning << QList<qreal>{500, 500, 600, 700, 800} << 0;
    QTest::newRow("end") << &Widget::pageAddEnd << QList<qreal>{500, 600, 700, 800, 800} << 4;
    QTest::newRow("remove") << &Widget::pageRemove << QList<qreal>{500, 700, 800} << -1;
}

void TestCommands::pageActionsGoByThePageInView()
{
    // With the second of four pages in view: where a page is added, and which one is removed. Each
    // is one undo step.
    using Action = void (Widget::*)();
    QFETCH(Action, action);
    QFETCH(QList<qreal>, widths);
    QFETCH(int, added);
    Canvas canvas{QString()};
    for (size_t i = 1; i < 4; ++i) {
        canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), i));
    }
    for (size_t i = 0; i < 4; ++i) {
        canvas.page(i).setWidth(500 + 100 * qreal(i));
        canvas.page(i).appendElement(strokeAt(10, 10)); // tells it from the new page
    }
    canvas.widget->zoomTo(1.0);
    canvas.area.verticalScrollBar()->setValue(qRound(canvas.widget->pageLayout().pageTop(1)));
    QCOMPARE(canvas.widget->currentPage(), size_t(1));
    const QByteArray before = snapshot(canvas.document());
    const int steps = canvas.stack().index();

    (canvas.widget->*action)();
    QList<qreal> shown;
    int empty = -1;
    for (size_t i = 0; i < canvas.document().pages.size(); ++i) {
        shown.append(canvas.document().pages.at(i).width());
        if (canvas.document().pages.at(i).elements().empty()) {
            empty = int(i);
        }
    }
    QCOMPARE(shown, widths);
    QCOMPARE(empty, added);
    QCOMPARE(canvas.stack().index(), steps + 1);
    canvas.stack().undo();
    QCOMPARE(snapshot(canvas.document()), before);
}

void TestCommands::addingAPageAtTheEndFinishesEditing()
{
    Canvas canvas{QString()};
    canvas.page().appendElement(strokeAt(100, 100));
    canvas.select(QRectF(90, 90, 40, 40));
    QVERIFY(canvas.widget->editor().isSelectionShown());
    canvas.widget->pageAddEnd();
    QVERIFY(!canvas.widget->editor().isSelectionShown());
    QCOMPARE(canvas.document().pages.at(0).elements().size(), size_t(1));
}

void TestCommands::theOnlyPageIsNotRemoved()
{
    Canvas canvas{QString()};
    const int steps = canvas.stack().count();
    canvas.widget->pageRemove();
    QCOMPARE(canvas.document().pages.size(), size_t(1));
    QCOMPARE(canvas.stack().count(), steps);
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

// Over the desk beside a page a picture cannot be dropped, over the page it can.
void TestCommands::pictureBesideThePagesIsRefused()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(0.5);
    const QRect pages = canvas.widget->canvasRect();
    QVERIFY(pages.left() > 10); // desk is in view
    QImage picture(20, 20, QImage::Format_RGB32);
    picture.fill(Qt::red);
    QMimeData mimeData;
    mimeData.setImageData(picture);
    const auto enter = dragEnter(onWidget(*canvas.widget, QPointF(100, 100)), &mimeData);
    QApplication::sendEvent(canvas.widget, enter.get());
    QVERIFY(enter->isAccepted());
    const auto taken = [&canvas, &mimeData](QPointF canvasPos) {
        const auto move = dragEnter<QDragMoveEvent>(onWidget(*canvas.widget, canvasPos), &mimeData);
        QApplication::sendEvent(canvas.widget, move.get());
        return move->isAccepted();
    };
    QVERIFY(taken(QPointF(100, 100)));
    QVERIFY(!taken(QPointF(-5, 100)));
    QVERIFY(taken(QPointF(5, 100)));
    QVERIFY(!taken(QPointF(pages.width() + 5, 100)));
}

void TestCommands::pasteMovesByTheGrid_data()
{
    QTest::addColumn<bool>("atAPlace");
    QTest::newRow("in the middle of the view") << false;
    QTest::newRow("at a place") << true;
}

// With snap to grid, what is pasted moves from where it was copied by whole grid cells, to the
// nearest to where it lies without: strokes copied off the grid stay as far off it.
void TestCommands::pasteMovesByTheGrid()
{
    QFETCH(bool, atAPlace);
    const auto pasted = [atAPlace](bool snap) {
        Canvas canvas{QString()};
        canvas.widget->zoomTo(1.0);
        if (snap) {
            canvas.widget->toggleSnapToGrid();
        }
        const QInkDoc::Selection elements = savedStroke(Qt::red); // from 0, 0
        if (atAPlace) {
            canvas.widget->pasteSelectionAt(elements, QPointF(303, 208));
        } else {
            QGuiApplication::clipboard()->clear();
            Widget::clipboard() = elements;
            canvas.widget->paste();
        }
        canvas.widget->letGoSelection();
        return canvas.page().elements().empty() ? QPointF() : canvas.stroke(0, 0)->points.first();
    };
    const QPointF free = pasted(false);
    const QPointF snapped = pasted(true);
    QVERIFY(!free.isNull());

    constexpr qreal Grid = 5.0 * 72.0 / 25.4;
    const QPointF nearest(std::round(free.x() / Grid) * Grid, std::round(free.y() / Grid) * Grid);
    QVERIFY(QLineF(free, nearest).length() > 0.5); // or the test shows nothing
    QVERIFY2(QLineF(snapped, nearest).length() < 0.01, qPrintable(QStringLiteral("%1, %2 grid cells").arg(snapped.x() / Grid).arg(snapped.y() / Grid)));
}

void TestCommands::clipboardTellsWhatHappensInOrder_data()
{
    QTest::addColumn<QString>("action");
    QTest::addColumn<QString>("told");
    QTest::newRow("copy") << "copy" << "system 1 selected, clipboard 1 selected";
    QTest::newRow("cut") << "cut" << "state idle 1, undo step 1, system 1, clipboard 1";
    QTest::newRow("copy a page") << "copy page" << "state idle 1, undo step 1, state idle 1, system 1, clipboard 0";
    QTest::newRow("paste") << "paste" << "state idle 1, state selected 1 selected, undo step 1 selected";
    QTest::newRow("paste a page") << "paste page" << "state idle 0, undo step 0, state idle 0, undo step 0";
    QTest::newRow("paste a text") << "paste text" << "state idle 0, state selected 0 selected, undo step 0 selected";
    QTest::newRow("paste a large picture") << "paste picture"
                                           << "state idle 0, state selected 0 selected, undo step 0 selected, smaller 70000x10 to 65500x9 0 selected";
    QTest::newRow("paste no picture") << "paste nothing" << "unreadable  0 selected";
    QTest::newRow("paste at a place") << "paste at" << "state idle 0, state selected 0 selected, undo step 0 selected";
    QTest::newRow("drop a large picture")
        << "drop" << "state idle 0, undo step 0, state idle 0, state selected 0 selected, undo step 0 selected, smaller 70000x10 to 65500x9 0 selected";
    QTest::newRow("drop no picture") << "drop nothing" << "unreadable holiday.png 0 selected";
}

// What the canvas, its undo stack and the clipboards tell, in order, and what others see as they are
// told: how many elements this QInk's clipboard holds, and whether a selection is shown.
void TestCommands::clipboardTellsWhatHappensInOrder()
{
    QFETCH(QString, action);
    QFETCH(QString, told);
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.page().appendElement(strokeAt(10, 10));
    canvas.page().appendElement(strokeAt(200, 200));
    QImage large(70000, 10, QImage::Format_RGB32);
    large.fill(Qt::red);
    QTemporaryDir folder;
    QMimeData dragged;

    Widget::clipboard() = QInkDoc::Selection();
    QClipboard *system = QGuiApplication::clipboard();
    const auto emptied = qScopeGuard([system] {
        system->clear();
        Widget::clipboard() = QInkDoc::Selection();
    });
    if (action == u"copy page") {
        Widget::clipboard() = savedStroke(Qt::red); // which the page takes the place of
    } else if (action == u"paste nothing") {
        auto *data = new QMimeData;
        data->setImageData(QImage());
        system->setMimeData(data);
    } else if (action == u"paste page") {
        canvas.widget->copyPage(0);
    } else if (action == u"paste") {
        canvas.widget->copyElements(savedStroke(Qt::red));
    } else if (action == u"paste text") {
        system->setText(QStringLiteral("text"));
    } else if (action == u"paste picture") {
        system->setImage(large);
    } else if (action == u"drop") {
        dragged.setImageData(large);
    } else if (action == u"drop nothing") {
        QFile file(folder.filePath(QStringLiteral("holiday.png")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not a picture");
        dragged.setUrls({QUrl::fromLocalFile(file.fileName())});
    }
    canvas.select(QRectF(0, 0, 100, 100));
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    // The enter of a drag comes before what is listened to; a drop goes to where the drag is.
    const QPointF place(300, 300);
    if (action.startsWith(u"drop")) {
        const auto enter = dragEnter(onWidget(*canvas.widget, place), &dragged);
        QApplication::sendEvent(canvas.widget, enter.get());
        QVERIFY(enter->isAccepted());
    }

    QStringList seen;
    const auto note = [&canvas, &seen](const QString &what) {
        const auto held = Widget::clipboard().elements().size();
        const bool shown = canvas.widget->editor().isSelectionShown();
        seen << QStringLiteral("%1 %2%3").arg(what).arg(held).arg(shown ? QStringLiteral(" selected") : QString());
    };
    const QObject listening;
    connect(canvas.widget, &Widget::clipboardChanged, &listening, [&note] {
        note(QStringLiteral("clipboard"));
    });
    connect(system, &QClipboard::dataChanged, &listening, [&note] {
        note(QStringLiteral("system"));
    });
    connect(canvas.widget, &Widget::stateChanged, &listening, [&note, &canvas] {
        note(canvas.widget->currentState() == State::SELECTED ? QStringLiteral("state selected") : QStringLiteral("state idle"));
    });
    connect(&canvas.stack(), &QUndoStack::indexChanged, &listening, [&note] {
        note(QStringLiteral("undo step"));
    });
    connect(canvas.widget, &Widget::pictureUnreadable, &listening, [&note](const QString &name) {
        note(QStringLiteral("unreadable ") + name);
    });
    connect(canvas.widget, &Widget::pictureMadeSmaller, &listening, [&note](QSize from, QSize to) {
        note(QStringLiteral("smaller %1x%2 to %3x%4").arg(from.width()).arg(from.height()).arg(to.width()).arg(to.height()));
    });

    if (action == u"copy") {
        canvas.widget->copy();
    } else if (action == u"cut") {
        canvas.widget->cut();
    } else if (action == u"copy page") {
        canvas.widget->copyPage(0);
    } else if (action == u"paste") {
        canvas.widget->paste();
    } else if (action == u"paste page") {
        canvas.widget->pastePage(1);
    } else if (action == u"paste text") {
        canvas.widget->pasteText();
    } else if (action == u"paste picture" || action == u"paste nothing") {
        canvas.widget->pasteImage();
    } else if (action == u"paste at") {
        canvas.widget->pasteSelectionAt(savedStroke(Qt::red), place);
    } else {
        QDropEvent drop(onWidget(*canvas.widget, place), Qt::CopyAction, &dragged, Qt::LeftButton, Qt::NoModifier);
        drop.ignore();
        QApplication::sendEvent(canvas.widget, &drop);
        QCOMPARE(drop.isAccepted(), action == u"drop");
    }
    QCOMPARE(seen.join(QStringLiteral(", ")), told);
}

void TestCommands::systemClipboardGetsAPictureTwiceAsFine_data()
{
    QTest::addColumn<QString>("action");
    QTest::newRow("copy") << "copy";
    QTest::newRow("cut") << "cut";
    QTest::newRow("a saved drawing") << "elements";
}

// Other applications get a picture twice as fine as the selection is seen; one of a saved drawing,
// which was never seen, as at 100 %.
void TestCommands::systemClipboardGetsAPictureTwiceAsFine()
{
    QFETCH(QString, action);
    const auto emptied = qScopeGuard([] {
        QGuiApplication::clipboard()->clear();
        Widget::clipboard() = QInkDoc::Selection();
    });
    Canvas canvas{QString()};
    canvas.page().appendElement(strokeAt(10, 10));
    canvas.widget->zoomTo(3.0);
    canvas.select(QRectF(0, 0, 100, 100));
    const QInkDoc::Selection selected = canvas.widget->editor().selection();
    QVERIFY(!selected.buffer().isNull());
    const QInkDoc::Selection saved = savedStroke(Qt::red);
    if (action == u"copy") {
        canvas.widget->copy();
    } else if (action == u"cut") {
        canvas.widget->cut();
    } else {
        canvas.widget->copyElements(saved);
    }
    const QImage expected = action == u"elements" ? saved.picture(2.0, Qt::white) : selected.picture(6.0, Qt::white);
    QCOMPARE(QGuiApplication::clipboard()->image().size(), expected.size());
    QVERIFY(Widget::clipboard().buffer().isNull()); // drawn again when pasted
}

void TestCommands::nothingToCopyOrCutLeavesTheClipboards()
{
    const auto emptied = qScopeGuard([] {
        QGuiApplication::clipboard()->clear();
        Widget::clipboard() = QInkDoc::Selection();
    });
    Canvas canvas{QString()};
    Widget::clipboard() = savedStroke(Qt::red);
    QGuiApplication::clipboard()->setText(QStringLiteral("other"));
    canvas.widget->copy(); // nothing is selected
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("other"));
    QCOMPARE(Widget::clipboard().elements().size(), size_t(1));

    canvas.select(QRectF(0, 0, 100, 100)); // of an empty page
    QVERIFY(canvas.widget->editor().isSelectionShown());
    canvas.widget->cut();
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("other"));
}

// Paste does nothing to the page while a text is being written: there it is the text's.
void TestCommands::pasteWaitsForTextEditing()
{
    const auto emptied = qScopeGuard([] {
        Widget::clipboard() = QInkDoc::Selection();
    });
    Canvas canvas{QString()};
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    canvas.pen(QEvent::MouseButtonPress, {100, 100});
    canvas.pen(QEvent::MouseButtonRelease, {100, 100});
    QCOMPARE(canvas.widget->currentState(), State::TEXTING);
    QGuiApplication::clipboard()->clear();
    Widget::clipboard() = savedStroke(Qt::red);
    const int steps = canvas.stack().count();
    canvas.widget->paste();
    QCOMPARE(canvas.widget->currentState(), State::TEXTING);
    QCOMPARE(canvas.stack().count(), steps);
}

// A drawing from the Saved list dropped while a text is being written: the text is on its page first.
void TestCommands::pasteAtAPlaceFinishesTheText()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    canvas.pen(QEvent::MouseButtonPress, {100, 100});
    canvas.pen(QEvent::MouseButtonRelease, {100, 100});
    auto *edit = canvas.area.findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    edit->insertPlainText(QStringLiteral("note"));
    canvas.widget->pasteSelectionAt(savedStroke(Qt::red), QPointF(300, 300));
    QCOMPARE(canvas.widget->currentState(), State::SELECTED);
    QCOMPARE(canvas.page().elements().size(), size_t(1));
    const auto *text = dynamic_cast<const QInkDoc::Text *>(canvas.page().elements().front().get());
    QVERIFY(text);
    QCOMPARE(text->m_text, QStringLiteral("note"));
}

void TestCommands::pagePastesOnlyWithinTheDocument()
{
    const auto emptied = qScopeGuard([] {
        QGuiApplication::clipboard()->clear();
    });
    Canvas canvas{QString()};
    canvas.widget->copyPage(0);
    const int steps = canvas.stack().count();
    canvas.widget->pastePage(2); // a document of one page
    QCOMPARE(canvas.document().pages.size(), size_t(1));
    QCOMPARE(canvas.stack().count(), steps);
    canvas.widget->pastePage(1);
    QCOMPARE(canvas.document().pages.size(), size_t(2));
}

// Letting go of the selection tells others, who may scroll the view: the picture lands under the
// pointer all the same. Where that is, is rounded to a whole pixel of the canvas.
void TestCommands::pictureLandsWhereTheViewIsOnceTheSelectionIsLetGo()
{
    const auto dropped = [](qreal beside, int scrolledBy) {
        Canvas canvas{QString()};
        canvas.widget->zoomTo(1.0);
        canvas.page().appendElement(strokeAt(10, 10));
        canvas.select(QRectF(0, 0, 100, 100));
        QImage picture(80, 40, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QMimeData mimeData;
        mimeData.setImageData(picture);
        const QPointF place = onWidget(*canvas.widget, QPointF(300, 300)) + QPointF(beside, 0);
        const auto enter = dragEnter(place, &mimeData);
        QApplication::sendEvent(canvas.widget, enter.get());
        const QObject listening;
        connect(canvas.widget, &Widget::stateChanged, &listening, [&canvas, scrolledBy] {
            canvas.area.verticalScrollBar()->setValue(scrolledBy);
        });
        QDropEvent drop(place, Qt::CopyAction, &mimeData, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(canvas.widget, &drop);
        return canvas.widget->editor().selection().boundingRect().center();
    };
    const QPointF still = dropped(0.0, 0);
    QCOMPARE(dropped(0.0, 50) - still, QPointF(0, 50));
    QCOMPARE(dropped(0.3, 0), still);
}

QTEST_MAIN(TestCommands)

#include "tst_commands.moc"
