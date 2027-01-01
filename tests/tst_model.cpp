// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the document model as it behaves today: page element bookkeeping,
// lasso selection, element geometry, the selection object and the geometry
// helpers in geometry.h. Like the file format tests, they pin current behavior.

#include "core/formats/qinkdoc.h"
#include "core/geometry.h"
#include "core/model/document.h"
#include "core/model/image.h"
#include "core/model/page.h"
#include "core/model/pagebackground.h"
#include "core/model/pagelist.h"
#include "core/model/pdfsource.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"
#include "core/model/strokeoutline.h"
#include "core/model/text.h"
#include "core/view/canvasplace.h"
#include "core/view/pagelayout.h"
#include "photofixture.h"

#include <QBuffer>
#include <QElapsedTimer>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QPicture>
#include <QRandomGenerator>
#include <QTest>
#include <QThread>
#include <array>
#include <cstddef>
#include <new>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>

using QInkDoc::Page;
using QInkDoc::Stroke;

namespace
{

Stroke makeStroke(QPolygonF points, qreal penWidth = 1.0, QColor color = QInkDoc::black)
{
    Stroke stroke;
    stroke.points = points;
    stroke.pressures = QVector<qreal>(points.size(), 1.0);
    stroke.color = color;
    stroke.penWidth = penWidth;
    stroke.pattern = QInkDoc::solidLinePattern;
    return stroke;
}

// A horizontal stroke from (x, y) to (x + 10, y), used to tell elements apart by position.
std::unique_ptr<QInkDoc::Element> strokeAt(qreal x, qreal y)
{
    return makeStroke(QPolygonF({QPointF(x, y), QPointF(x + 10, y)})).clone();
}

qreal firstX(Page &page, size_t element)
{
    return dynamic_cast<const Stroke *>(page.elements().at(element).get())->points.first().x();
}

QList<qreal> firstXs(Page &page)
{
    QList<qreal> xs;
    for (size_t i = 0; i < page.elements().size(); ++i) {
        xs.append(firstX(page, i));
    }
    return xs;
}

// A closed rectangle as a lasso polygon. In page coordinates (y down) the
// clockwise direction is top left, top right, bottom right, bottom left.
QPolygonF lasso(QRectF rect, bool clockwise)
{
    QPolygonF polygon({rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()});
    if (!clockwise) {
        std::reverse(polygon.begin(), polygon.end());
    }
    return polygon;
}

}

class TestModel : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void writingADocumentLeavesItsStrokesAlone();
    void canvasLiesInItsView_data();
    void canvasLiesInItsView();
    void viewIsWithoutScrollBarsIfTheCanvasFits();
    void revisionChangesWithEveryChange();
    void backgroundIsPlainByDefault();
    void copyKeepsTheBackground();
    void configReadsAndWritesXournalsString_data();
    void configReadsAndWritesXournalsString();
    void partsWithoutEqualsAreNoSetting();
    void settingAValueKeepsTheRest();
    void badValuesFallBackToXournalsDefaults_data();
    void badValuesFallBackToXournalsDefaults();
    void unknownStyleIsPlain();
    void ruledLinesStartBelowTheHeader();
    void linedHasItsMarginLine();
    void graphLinesEveryStep();
    void graphWithBorderStopsAtTheMargin();
    void graphBoldEveryFifth();
    void dottedDots();
    void stavesDrawFiveLines();
    void isometricDrawsSomething_data();
    void isometricDrawsSomething();
    void darkPageUsesTheAltColours();
    void onlyTheRegionIsDrawn();
    void zeroLineWidthDrawsNothing();
    void xournalEntriesAreItsMenu();
    void papersDrawQuickly_data();
    void papersDrawQuickly();
    void pageDefaults();
    void pagePixelSizeAtFractionalScale();
    void pageIgnoresNonPositiveSizes();
    void pageElementOrder();
    void pageTracksDirtyRect();
    void pageCopyIsDeep();
    void pageKnowsWhereItsElementsLie();
    void strokeWithoutWidthIsLassoed();
    void selectionKnowsWhereItsTurnedElementsLie();
    void insertElementsPutsThemBackWhereTheyWere();
    void copiedPagesAreShared();
    void editingCopiesThatPageOnly();
    void editingAnUnsharedPageDoesNotCopy();
    void pageListShareSurvivesAnEdit();
    void appendedSinceCountsAppends();
    void appendedSinceIsZeroWithoutChange();
    void appendedSinceIsUnknownAfterAnyOtherChange_data();
    void appendedSinceIsUnknownAfterAnyOtherChange();
    void appendedSinceSurvivesACopy();
    void appendedSinceIsUnknownForAnotherBranch();
    void copyTakenWhileEditingKeepsItsPages();
    void copyFreedOnAnotherThreadWhileEditing();
    void lassoSelection_data();
    void lassoSelection();
    void removeAndReinsertKeepsOrder();
    void changeElementProperties();
    void changeColorKeepsHighlightsSeeThrough();
    void strokeBoundingRect();
    void strokeTransformScalesPenWidth();
    void strokeFinalizeCollapsesTinyStrokes();
    void dotLiesInItsBox();
    void newestSegmentsMakeTheStroke_data();
    void newestSegmentsMakeTheStroke();
    void newestSegmentCostsTheSameInALongStroke();
    void seeThroughStrokeIsEvenlySeeThrough();
    void seeThroughPressureStrokeIsEven();
    void filledStrokePaintsInside();
    void filledSeeThroughStrokeIsEvenlySeeThrough();
    void filledSeeThroughStrokeHasNoSeam();
    void filledSeeThroughStrokeOfManyPointsPaintsQuickly();
    void filledSeeThroughStrokePaintsOnOtherDevices();
    void lineEndsEndAsTheyShould_data();
    void lineEndsEndAsTheyShould();
    void flatEndsStayFlatWithDensePoints_data();
    void flatEndsStayFlatWithDensePoints();
    void cornerOfAFlatEndedStrokeIsJoined();
    void bendsBehindAFlatEndAreJoined();
    void squareEndedTapIsASquare();
    void imageGeometryFollowsTransform();
    void newStrokeHasAPenWidth();
    void assignedToItselfKeepsItsElements();
    void lassoAnswersAsQtDoes_data();
    void lassoAnswersAsQtDoes();
    void selectionPictureIsOnThePagesPixels_data();
    void selectionPictureIsOnThePagesPixels();
    void selectionPictureIsBounded();
    void selectionWithoutAPictureIsSeen();
    void selectionMovedStaysSharp_data();
    void selectionMovedStaysSharp();
    void shownTransformIsLaterDone();
    void pictureMadeDuringAGestureShowsIt();
    void textGeometryFollowsTransform();
    void textIsMeasuredInPoints();
    void textPaintsInPointsOnAnyDevice();
    void selectionTransformMovesElements();
    void selectionFinalizeWrapsElements();
    void selectionGrabZones();
    void selectionBoxTurnsWithIt();
    void elementsKnowTheirAngle();
    void newSelectionBoxTakesTheElementsAngle();
    void polygonHelpers();
    void transformStringRoundTrip();
    void pagePaintsOnlyElementsInRegion();
    void outlineOfTwoPointsIsACapsule();
    void outlineCoversEveryDisc_data();
    void outlineCoversEveryDisc();
    void outlineHasNoGapAtAHairpin();
    void outlineOfRepeatedPointsIsFinite();
    void outlineOfNoWidthIsEmpty();
    void outlineOfUnevenPressureIsOnePiece();
    void outlineOfALongStrokeIsInPieces();
    void outlineSkipsPointsThatAreNoNumbers();
    void layoutStacksPagesWithGaps();
    void layoutFindsThePageAtAHeight_data();
    void layoutFindsThePageAtAHeight();
    void layoutConvertsPositions();
    void layoutRoundsPageHeightsUp();
    void layoutOfFarTooManyPagesIsAsHighAsACanvasCanBe();
    void droppedPhotoIsUpright_data();
    void droppedPhotoIsUpright();
    void layoutCentresNarrowerPages();
    void copiedPageSharesItsPdf();
    void setPdfTakesARevision();
};

void TestModel::pageDefaults()
{
    Page page;
    QCOMPARE(page.width(), 595.0);
    QCOMPARE(page.height(), 842.0);
    QCOMPARE(page.backgroundColor(), QColor(255, 255, 255));
    QVERIFY(page.elements().empty());
    QCOMPARE(page.pixelWidth(1.5), 893); // 892.5, rounded up
    QCOMPARE(page.pixelHeight(1.5, 2), 2526);
}

void TestModel::pagePixelSizeAtFractionalScale()
{
    // At a display scale of 125%, a page buffer needs 1.25 pixels per point, rounded up so that it
    // covers the whole page: 595 by 842 points are 743.75 by 1052.5 pixels.
    Page page;
    QCOMPARE(page.pixelWidth(1.0, 1.25), 744);
    QCOMPARE(page.pixelHeight(1.0, 1.25), 1053);
    QCOMPARE(page.pixelWidth(2.0, 1.5), 1785);
}

void TestModel::pageIgnoresNonPositiveSizes()
{
    Page page;
    page.setWidth(0.0);
    page.setHeight(-10.0);
    QCOMPARE(page.width(), 595.0);
    QCOMPARE(page.height(), 842.0);
}

void TestModel::pageElementOrder()
{
    Page page;
    page.appendElement(strokeAt(20, 0));
    page.appendElement(strokeAt(30, 0));
    page.prependElement(strokeAt(10, 0));
    page.insertElement(1, strokeAt(15, 0));
    QCOMPARE(firstXs(page), QList<qreal>({10, 15, 20, 30}));

    page.removeElementAt(1);
    QCOMPARE(firstXs(page), QList<qreal>({10, 20, 30}));
    page.removeFirstElement();
    page.removeLastElement();
    QCOMPARE(firstXs(page), QList<qreal>({20}));

    std::vector<std::unique_ptr<QInkDoc::Element>> more;
    more.push_back(strokeAt(1, 0));
    more.push_back(strokeAt(2, 0));
    page.appendElements(more);
    QCOMPARE(firstXs(page), QList<qreal>({20, 1, 2}));
    page.prependElements(more);
    QCOMPARE(firstXs(page), QList<qreal>({1, 2, 20, 1, 2}));
}

void TestModel::pageTracksDirtyRect()
{
    Page page;
    QVERIFY(page.dirtyRect().isNull());

    auto a = strokeAt(10, 10);
    auto b = strokeAt(100, 50);
    const QRectF aRect = a->boundingRect();
    const QRectF bRect = b->boundingRect();
    page.appendElement(std::move(a));
    QCOMPARE(page.dirtyRect(), aRect);
    page.appendElement(std::move(b));
    QCOMPARE(page.dirtyRect(), aRect.united(bRect));

    page.clearDirtyRect();
    QVERIFY(page.dirtyRect().isNull());
    page.removeElementAt(1);
    QCOMPARE(page.dirtyRect(), bRect);
}

void TestModel::pageCopyIsDeep()
{
    Page page;
    page.setWidth(300);
    page.setBackgroundColor(QInkDoc::yellow);
    page.appendElement(strokeAt(10, 10));

    Page copy(page);
    Page assigned;
    assigned.appendElement(strokeAt(99, 99));
    assigned = page;

    page.changePenWidth(0, 5.0);
    page.appendElement(strokeAt(20, 20));

    for (Page *other : {&copy, &assigned}) {
        QCOMPARE(other->width(), 300.0);
        QCOMPARE(other->backgroundColor(), QInkDoc::yellow);
        QCOMPARE(other->elements().size(), size_t(1));
        QCOMPARE(firstX(*other, 0), 10.0);
        QCOMPARE(dynamic_cast<const Stroke *>(other->elements().at(0).get())->penWidth, 1.0);
    }
}

// The page keeps where each element lies, so that drawing and erasing need not work it out from
// every point each time: it must follow every change.
void TestModel::pageKnowsWhereItsElementsLie()
{
    const auto inStep = [](const Page &page) {
        for (size_t i = 0; i < page.elements().size(); ++i) {
            if (page.elementBounds(i) != page.elements().at(i)->boundingRect()) {
                return false;
            }
        }
        return true;
    };
    Page page;
    page.appendElement(strokeAt(20, 0));
    page.prependElement(strokeAt(10, 0));
    page.insertElement(1, strokeAt(15, 5));
    QVERIFY(inStep(page));
    page.removeElementAt(1);
    QVERIFY(inStep(page));
    page.removeFirstElement();
    page.removeLastElement();
    QVERIFY(page.elements().empty());

    std::vector<std::unique_ptr<QInkDoc::Element>> more;
    more.push_back(strokeAt(1, 1));
    more.push_back(strokeAt(2, 2));
    page.appendElements(more);
    page.prependElements(more);
    QVERIFY(inStep(page));
    const auto taken = page.getElements(lasso(QRectF(0, 0, 5, 5), false));
    for (const auto &elementAndPosition : taken) {
        page.removeElementAt(elementAndPosition.second);
    }
    page.insertElements(taken);
    QVERIFY(inStep(page));

    // Changes that move an element's edges.
    const QRectF before = page.elementBounds(0);
    QVERIFY(page.changePenWidth(0, 8.0));
    QVERIFY(page.elementBounds(0) != before);
    QVERIFY(inStep(page));
    // Thinner again: where it reached before is drawn again too, or it would be left there.
    const QRectF wide = page.elementBounds(0);
    page.clearDirtyRect();
    QVERIFY(page.changePenWidth(0, 1.0));
    QVERIFY(page.dirtyRect().contains(wide));
    QVERIFY(inStep(page));
    QInkDoc::Text text;
    text.m_text = QStringLiteral("text");
    page.appendElement(text.clone());
    QVERIFY(page.changeFont(page.elements().size() - 1, QFont(QStringLiteral("Sans Serif"), 40)));
    QVERIFY(page.changeStrokeColor(0, QInkDoc::red));
    QVERIFY(page.changeStrokePattern(0, QInkDoc::dotLinePattern));
    QVERIFY(inStep(page));

    Page copy(page);
    Page assigned;
    assigned = page;
    QVERIFY(inStep(copy));
    QVERIFY(inStep(assigned));
    Page moved(std::move(copy));
    QVERIFY(inStep(moved));
}

void TestModel::strokeWithoutWidthIsLassoed()
{
    // A straight stroke with no width has a box with no height: still on the page, and lassoed.
    Page page;
    page.appendElement(makeStroke(QPolygonF({QPointF(0, 10), QPointF(10, 10)}), 0.0).clone());
    QCOMPARE(page.elementBounds(0).height(), 0.0);
    QCOMPARE(page.getElements(lasso(QRectF(2, 5, 6, 10), true)).size(), size_t(1));
    QCOMPARE(page.getElements(lasso(QRectF(-1, 5, 12, 10), false)).size(), size_t(1));
    QCOMPARE(page.getElements(lasso(QRectF(2, 20, 6, 10), true)).size(), size_t(0));
}

void TestModel::selectionKnowsWhereItsTurnedElementsLie()
{
    QInkDoc::Selection selection;
    selection.appendElement(strokeAt(10, 10));
    selection.setSelectionPolygon(QPolygonF(QRectF(0, 0, 30, 30)));
    selection.transform(QTransform().rotate(90), 0);
    QCOMPARE(selection.elementBounds(0), selection.elements().at(0)->boundingRect());
    QVERIFY(selection.elementBounds(0).height() > selection.elementBounds(0).width());
}

void TestModel::lassoSelection_data()
{
    // A clockwise lasso selects every element it touches; a counterclockwise one
    // selects only elements entirely inside it.
    QTest::addColumn<bool>("clockwise");
    QTest::addColumn<QList<qreal>>("selected");

    QTest::newRow("clockwise selects touched") << true << QList<qreal>({45, 10});
    QTest::newRow("counterclockwise selects enclosed") << false << QList<qreal>({10});
}

void TestModel::lassoSelection()
{
    QFETCH(bool, clockwise);
    QFETCH(QList<qreal>, selected);

    Page page;
    page.appendElement(strokeAt(10, 10)); // inside the lasso
    page.appendElement(strokeAt(200, 200)); // outside
    page.appendElement(strokeAt(45, 20)); // crosses the right edge at x = 50

    QVERIFY(QInk::polygonIsClockwise(lasso(QRectF(0, 0, 50, 50), true)));
    QVERIFY(!QInk::polygonIsClockwise(lasso(QRectF(0, 0, 50, 50), false)));

    const auto found = page.getElements(lasso(QRectF(0, 0, 50, 50), clockwise));
    QList<qreal> xs;
    for (const auto &[element, position] : found) {
        auto stroke = dynamic_cast<const Stroke *>(element.get());
        QVERIFY(stroke);
        QCOMPARE(stroke->points.first().x(), firstX(page, position));
        xs.append(stroke->points.first().x());
    }
    // Found elements come last to first.
    QCOMPARE(xs, selected);
    // getElements returns copies and leaves the page alone.
    QCOMPARE(page.elements().size(), size_t(3));
}

void TestModel::removeAndReinsertKeepsOrder()
{
    Page page;
    for (qreal x : {0, 100, 10, 200, 20}) {
        page.appendElement(strokeAt(x, 10));
    }

    // As the selection command does: take the lassoed elements off the page, then put them back.
    const auto removed = page.getElements(lasso(QRectF(-5, 0, 40, 40), false));
    for (const auto &elementAndPosition : removed) {
        page.removeElementAt(elementAndPosition.second);
    }
    QCOMPARE(removed.size(), size_t(3));
    QCOMPARE(firstXs(page), QList<qreal>({100, 200}));

    page.insertElements(removed);
    QCOMPARE(firstXs(page), QList<qreal>({0, 100, 10, 200, 20}));
}

void TestModel::changeElementProperties()
{
    Page page;
    page.appendElement(strokeAt(10, 10));
    QInkDoc::Text text;
    text.m_text = QStringLiteral("text");
    text.m_color = QInkDoc::black;
    page.appendElement(text.clone());

    QVERIFY(page.changePenWidth(0, 3.0));
    QVERIFY(page.changeStrokeColor(0, QInkDoc::red));
    QVERIFY(page.changeStrokePattern(0, QInkDoc::dotLinePattern));
    auto stroke = dynamic_cast<const Stroke *>(page.elements().at(0).get());
    QCOMPARE(stroke->penWidth, 3.0);
    QCOMPARE(stroke->color, QInkDoc::red);
    QCOMPARE(stroke->pattern, QInkDoc::dotLinePattern);

    const QFont font(QStringLiteral("Sans Serif"), 20);
    QVERIFY(page.changeFont(1, font));
    QVERIFY(!page.changeFont(0, font));
    QVERIFY(!page.changePenWidth(1, 3.0));
    QVERIFY(!page.changeStrokePattern(1, QInkDoc::dotLinePattern));

    QVERIFY(page.changeStrokeColor(1, QInkDoc::blue));
    auto changedText = dynamic_cast<const QInkDoc::Text *>(page.elements().at(1).get());
    QCOMPARE(changedText->m_color, QInkDoc::blue);
    QCOMPARE(changedText->m_font, font);

    QVERIFY(!page.changePenWidth(2, 3.0));
    QVERIFY(!page.changeStrokeColor(2, QInkDoc::red));
    QVERIFY(!page.changeStrokePattern(2, QInkDoc::dotLinePattern));
    QVERIFY(!page.changeFont(2, font));
}

void TestModel::changeColorKeepsHighlightsSeeThrough()
{
    // A highlight given another color stays as see-through as it was, also a filled one from
    // Xournal++, which would otherwise cover what lies under it.
    QInkDoc::Page page;
    Stroke highlight = makeStroke(QPolygonF({QPointF(0, 0), QPointF(10, 0), QPointF(10, 10), QPointF(0, 0)}), 8.0);
    highlight.color = QColor(255, 255, 0, 100);
    highlight.fill = 255;
    page.appendElement(highlight.clone());
    QVERIFY(page.changeStrokeColor(0, QColor(0, 0, 255)));
    QCOMPARE(dynamic_cast<const Stroke *>(page.elements().at(0).get())->color, QColor(0, 0, 255, 100));
}

void TestModel::strokeBoundingRect()
{
    // The bounding box of the points, padded by penWidth times the largest pressure.
    Stroke stroke = makeStroke(QPolygonF({QPointF(10, 20), QPointF(30, 25), QPointF(15, 40)}), 2.0);
    stroke.pressures = {0.5, 1.5, 1.0};
    QCOMPARE(stroke.boundingRectSansPenWidth(), QRectF(10, 20, 20, 20));
    QCOMPARE(stroke.boundingRect(), QRectF(7, 17, 26, 26));

    // A single point gets a tiny box rather than a null one.
    Stroke dot = makeStroke(QPolygonF({QPointF(5, 5)}), 0.0);
    QVERIFY(!dot.boundingRectSansPenWidth().isNull());
    QVERIFY(dot.boundingRectSansPenWidth().contains(QPointF(5, 5)));
}

void TestModel::strokeTransformScalesPenWidth()
{
    // The pen width scales with the square root of the area factor.
    Stroke stroke = makeStroke(QPolygonF({QPointF(1, 1), QPointF(2, 3)}), 1.5);
    stroke.transform(QTransform::fromScale(2, 8));
    QCOMPARE(stroke.points, QPolygonF({QPointF(2, 8), QPointF(4, 24)}));
    QCOMPARE(stroke.penWidth, 6.0);

    stroke.transform(QTransform().rotate(90));
    QCOMPARE(stroke.penWidth, 6.0);
}

void TestModel::dotLiesInItsBox()
{
    // A dot is painted as wide as the pen whatever its pressure: its box holds all of it.
    for (const qreal pressure : {0.0, 0.1, 0.5, 1.0, 1.25}) {
        Stroke dot = makeStroke(QPolygonF({QPointF(50, 50)}), 8.0);
        dot.pressures = {pressure};
        QImage image(100, 100, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        dot.paint(painter, 1.0);
        painter.end();
        const QRectF box = dot.boundingRect();
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (qAlpha(image.pixel(x, y)) > 0) {
                    QVERIFY2(box.contains(QPointF(x + 0.5, y + 0.5)), qPrintable(QStringLiteral("%1, %2 at pressure %3").arg(x).arg(y).arg(pressure)));
                }
            }
        }
    }
}

void TestModel::newestSegmentsMakeTheStroke_data()
{
    QTest::addColumn<QVector<qreal>>("pattern");
    QTest::newRow("dashed") << QInkDoc::dashLinePattern;
    QTest::newRow("dash dot") << QInkDoc::dashDotLinePattern;
    QTest::newRow("dotted") << QInkDoc::dotLinePattern;
}

void TestModel::newestSegmentsMakeTheStroke()
{
    // Drawn segment by segment as the pen moves, a line pattern runs on as in the finished stroke.
    QFETCH(QVector<qreal>, pattern);
    Stroke stroke;
    stroke.pattern = pattern;
    stroke.penWidth = 3.0;
    QImage grown(400, 200, QImage::Format_ARGB32_Premultiplied);
    grown.fill(Qt::white);
    QImage whole = grown;
    QPainter painter(&grown);
    painter.setRenderHint(QPainter::Antialiasing);
    qreal dashes = 0.0;
    for (int i = 0; i < 60; ++i) {
        stroke.points.append(QPointF(10 + 3 * i, 50 + 25 * std::sin(i * 0.2)));
        stroke.pressures.append(i % 20 == 5 ? 0.0 : 0.5 + 0.5 * std::sin(i * 0.3) * std::sin(i * 0.3));
        stroke.paintNewestSegment(painter, 2.0, dashes);
        dashes += stroke.newestDashes();
    }
    painter.end();
    painter.begin(&whole);
    painter.setRenderHint(QPainter::Antialiasing);
    stroke.paint(painter, 2.0);
    painter.end();
    int apart = 0;
    for (int y = 0; y < whole.height(); ++y) {
        for (int x = 0; x < whole.width(); ++x) {
            apart += std::abs(qGray(whole.pixel(x, y)) - qGray(grown.pixel(x, y))) > 8 ? 1 : 0;
        }
    }
    QCOMPARE(apart, 0);
}

void TestModel::newestSegmentCostsTheSameInALongStroke()
{
    // Painted at every move of the pen: a stroke of 20,000 points cost hundreds of times what a
    // short one does.
    const auto cost = [](int points) {
        Stroke stroke;
        stroke.penWidth = 1.0;
        for (int i = 0; i < points; ++i) {
            stroke.points.append(QPointF(50 + 40 * std::sin(i * 0.1), 50 + 40 * std::cos(i * 0.13)));
            stroke.pressures.append(0.5);
        }
        QImage image(100, 100, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::white);
        QPainter painter(&image);
        qint64 best = std::numeric_limits<qint64>::max();
        for (int round = 0; round < 10; ++round) {
            QElapsedTimer timer;
            timer.start();
            for (int i = 0; i < 20; ++i) {
                stroke.paintNewestSegment(painter, 1.0, 0.0);
            }
            best = std::min(best, timer.nsecsElapsed());
        }
        return best;
    };
    const qint64 brief = cost(2);
    const qint64 lengthy = cost(20000);
    QVERIFY2(lengthy < 10 * brief, qPrintable(QStringLiteral("%1 ns, and %2 ns in a long stroke").arg(brief).arg(lengthy)));
}

void TestModel::strokeFinalizeCollapsesTinyStrokes()
{
    Stroke tiny = makeStroke(QPolygonF({QPointF(1, 1), QPointF(1.3, 1.3), QPointF(1.5, 1.6)}));
    tiny.pressures = {0.4, 0.5, 0.6};
    tiny.finalize();
    QCOMPARE(tiny.points, QPolygonF({QPointF(1, 1)}));
    QCOMPARE(tiny.pressures, QVector<qreal>({0.4}));

    Stroke normal = makeStroke(QPolygonF({QPointF(1, 1), QPointF(2, 1)}));
    normal.finalize();
    QCOMPARE(normal.points.size(), 2);
}

void TestModel::seeThroughStrokeIsEvenlySeeThrough()
{
    // A see-through stroke of one width, such as an imported highlighter stroke, is as see-through
    // where its segments meet as along them: they do not overlap and darken.
    Stroke stroke;
    stroke.points = QPolygonF({QPointF(5, 10), QPointF(25, 10), QPointF(25, 35)});
    stroke.pressures = {1.0, 1.0, 1.0};
    stroke.penWidth = 6.0;
    stroke.color = QColor(255, 0, 0, 0x7f);
    stroke.pattern = QInkDoc::solidLinePattern;

    QImage image(40, 40, QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    stroke.paint(painter, 1.0);
    painter.end();

    const QColor alongSegment = image.pixelColor(15, 10);
    QVERIFY(alongSegment != QColor(Qt::white));
    QCOMPARE(image.pixelColor(25, 10), alongSegment); // where the segments meet
    QCOMPARE(image.pixelColor(25, 20), alongSegment);
}

namespace
{
Stroke strokeOf(QPolygonF points, QVector<qreal> pressures, QColor color, qreal width)
{
    Stroke stroke;
    stroke.points = points;
    stroke.pressures = pressures;
    stroke.penWidth = width;
    stroke.color = color;
    stroke.pattern = QInkDoc::solidLinePattern;
    return stroke;
}

QImage painted(Stroke &stroke)
{
    QImage image(60, 60, QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    stroke.paint(painter, 1.0);
    painter.end();
    return image;
}
}

void TestModel::filledStrokePaintsInside()
{
    // A filled stroke from Xournal++: its inside in its color, as opaque as the fill says, under
    // the line.
    const QPolygonF square({QPointF(10, 10), QPointF(50, 10), QPointF(50, 50), QPointF(10, 50), QPointF(10, 10)});
    Stroke stroke = strokeOf(square, {1, 1, 1, 1, 1}, QColor(0, 0, 255), 2.0);
    stroke.fill = 128;
    const QImage image = painted(stroke);

    const QColor inside = image.pixelColor(30, 30);
    QCOMPARE(inside.blue(), 255);
    QVERIFY2(std::abs(inside.red() - 127) <= 2, qPrintable(inside.name()));
    QCOMPARE(image.pixelColor(10, 30), QColor(0, 0, 255)); // the line stays opaque

    stroke.fill = -1;
    QCOMPARE(painted(stroke).pixelColor(30, 30), QColor(Qt::white));
}

void TestModel::filledSeeThroughStrokeIsEvenlySeeThrough()
{
    // A filled highlighter stroke is one see-through shape, as in Xournal++: the line is not
    // darker where it lies over the fill.
    const QPolygonF square({QPointF(10, 10), QPointF(50, 10), QPointF(50, 50), QPointF(10, 50), QPointF(10, 10)});
    Stroke stroke = strokeOf(square, {1, 1, 1, 1, 1}, QColor(255, 0, 0, 0x7f), 6.0);
    stroke.fill = 255;
    const QImage image = painted(stroke);

    const QColor onLine = image.pixelColor(30, 10);
    QVERIFY(onLine != QColor(Qt::white));
    QCOMPARE(image.pixelColor(30, 30), onLine);
    QCOMPARE(image.pixelColor(10, 30), onLine);
}

void TestModel::filledSeeThroughStrokeHasNoSeam()
{
    // Smoothed, the line's inner edge and the fill's edge must not let the page show through
    // between them.
    const QPolygonF square({QPointF(10, 10), QPointF(50, 10), QPointF(50, 50), QPointF(10, 50), QPointF(10, 10)});
    Stroke stroke = strokeOf(square, {1, 1, 1, 1, 1}, QColor(0, 0, 0, 128), 4.0);
    stroke.fill = 255;
    for (const qreal zoom : {1.0, 1.37}) {
        QImage image(90, 90, QImage::Format_ARGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        stroke.paint(painter, zoom);
        painter.end();
        const int inside = image.pixelColor(int(30 * zoom), int(30 * zoom)).red();
        for (int x = int(10 * zoom); x <= int(30 * zoom); ++x) {
            const int red = image.pixelColor(x, int(30 * zoom)).red();
            QVERIFY2(std::abs(red - inside) <= 2, qPrintable(QStringLiteral("zoom %1, x %2: %3, inside %4").arg(zoom).arg(x).arg(red).arg(inside)));
        }
    }
}

void TestModel::filledSeeThroughStrokeOfManyPointsPaintsQuickly()
{
    // Xournal++ writes a point about every unit: a large filled highlight has thousands. It is
    // painted again whenever the pen draws over it.
    QPolygonF loop;
    for (int i = 0; i < 3000; ++i) {
        const qreal angle = 2 * M_PI * i / 3000;
        loop.append(QPointF(250 + 230 * std::cos(angle), 250 + 230 * std::sin(angle) * (1 + 0.1 * std::sin(7 * angle))));
    }
    Stroke stroke = strokeOf(loop, QVector<qreal>(loop.size(), 1.0), QColor(255, 255, 0, 100), 4.0);
    stroke.fill = 255;
    QImage image(500, 500, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QElapsedTimer timer;
    timer.start();
    stroke.paint(painter, 1.0);
    painter.end();
    QVERIFY2(timer.elapsed() < 400, qPrintable(QStringLiteral("%1 ms").arg(timer.elapsed())));
    QVERIFY(image.pixelColor(250, 250) != QColor(Qt::white));
}

void TestModel::filledSeeThroughStrokePaintsOnOtherDevices()
{
    // A PDF is not painted as a screen is: there, the layer is finer than the device.
    const QPolygonF square({QPointF(10, 10), QPointF(50, 10), QPointF(50, 50), QPointF(10, 50), QPointF(10, 10)});
    Stroke stroke = strokeOf(square, {1, 1, 1, 1, 1}, QColor(255, 0, 0, 0x7f), 6.0);
    stroke.fill = 255;
    QPicture picture;
    QPainter recorder(&picture);
    stroke.paint(recorder, 1.0);
    recorder.end();

    QImage image(60, 60, QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.drawPicture(0, 0, picture);
    painter.end();
    const QColor onLine = image.pixelColor(30, 10);
    QVERIFY(onLine != QColor(Qt::white));
    QVERIFY(std::abs(image.pixelColor(30, 30).green() - onLine.green()) <= 2);
    QCOMPARE(image.pixelColor(5, 30), QColor(Qt::white));
}

void TestModel::lineEndsEndAsTheyShould_data()
{
    QTest::addColumn<int>("cap");
    QTest::addColumn<QVector<qreal>>("pressures");
    QTest::addColumn<bool>("beyondTheEnd"); // ink half a width beyond the end, in line
    QTest::addColumn<bool>("inTheCorner"); // ink in the corner of that square

    // A segment is as wide as its two points' pressures on average: only the middle is lighter.
    const QVector<qreal> even = {1.0, 1.0, 1.0, 1.0, 1.0};
    const QVector<qreal> pressed = {1.0, 1.0, 0.6, 1.0, 1.0};
    QTest::newRow("round") << int(Qt::RoundCap) << even << true << false;
    QTest::newRow("flat") << int(Qt::FlatCap) << even << false << false;
    QTest::newRow("square") << int(Qt::SquareCap) << even << true << true;
    QTest::newRow("round, with pressure") << int(Qt::RoundCap) << pressed << true << false;
    QTest::newRow("flat, with pressure") << int(Qt::FlatCap) << pressed << false << false;
    QTest::newRow("square, with pressure") << int(Qt::SquareCap) << pressed << true << true;
}

void TestModel::lineEndsEndAsTheyShould()
{
    QFETCH(int, cap);
    QFETCH(QVector<qreal>, pressures);
    QFETCH(bool, beyondTheEnd);
    QFETCH(bool, inTheCorner);

    // A line 10 wide from x 10 to 40 at y 20: a round end reaches x 5, and so does a square end,
    // which also fills the corners from y 15 to 25; a flat end stops at x 10. So at either end.
    const QPolygonF line({QPointF(10, 20), QPointF(17, 20), QPointF(25, 20), QPointF(33, 20), QPointF(40, 20)});
    Stroke stroke = strokeOf(line, pressures, Qt::black, 10.0);
    stroke.capStyle = Qt::PenCapStyle(cap);
    const QImage image = painted(stroke);

    const QColor white(Qt::white);
    QCOMPARE(image.pixelColor(25, 20) != white, true);
    QCOMPARE(image.pixelColor(12, 20) != white, true);
    QCOMPARE(image.pixelColor(7, 20) != white, beyondTheEnd);
    QCOMPARE(image.pixelColor(42, 20) != white, beyondTheEnd);
    QCOMPARE(image.pixelColor(5, 15) != white, inTheCorner);
    QCOMPARE(image.pixelColor(44, 24) != white, inTheCorner);
}

void TestModel::flatEndsStayFlatWithDensePoints_data()
{
    QTest::addColumn<int>("cap");
    QTest::newRow("flat") << int(Qt::FlatCap);
    QTest::newRow("square") << int(Qt::SquareCap);
}

void TestModel::flatEndsStayFlatWithDensePoints()
{
    // Xournal++ writes a point about every unit. With pressure, the joints between such short
    // segments must not show round beyond a flat or square end.
    QFETCH(int, cap);
    QPolygonF line;
    QVector<qreal> pressures;
    for (int x = 10; x <= 40; ++x) {
        line.append(QPointF(x, 20));
        pressures.append(x % 2 ? 0.9 : 1.0);
    }
    Stroke stroke = strokeOf(line, pressures, Qt::black, 10.0);
    stroke.capStyle = Qt::PenCapStyle(cap);
    const QImage image = painted(stroke);

    // A flat end stops at x 10 and 40, a square one 5 beyond; neither has ink beyond that.
    const int reach = cap == Qt::FlatCap ? 0 : 5;
    for (int y = 10; y < 30; ++y) {
        for (int x = 0; x < 60; ++x) {
            if (x < 10 - reach - 1 || x > 40 + reach) {
                QVERIFY2(image.pixelColor(x, y) == QColor(Qt::white), qPrintable(QStringLiteral("ink at %1, %2").arg(x).arg(y)));
            }
        }
    }
    QVERIFY(image.pixelColor(25, 20) != QColor(Qt::white));
}

void TestModel::cornerOfAFlatEndedStrokeIsJoined()
{
    // Two segments, each first or last: where they meet, the corner is round, not notched.
    QImage image(200, 200, QImage::Format_ARGB32);
    image.fill(Qt::white);
    Stroke stroke = strokeOf(QPolygonF({QPointF(50, 150), QPointF(150, 150), QPointF(150, 50)}), {1.0, 0.8, 1.0}, Qt::black, 10.0);
    stroke.capStyle = Qt::FlatCap;
    QPainter painter(&image);
    stroke.paint(painter, 1.0);
    painter.end();
    QVERIFY(image.pixelColor(152, 152) != QColor(Qt::white));
    QCOMPARE(image.pixelColor(45, 150), QColor(Qt::white));
    QCOMPARE(image.pixelColor(150, 45), QColor(Qt::white));
}

void TestModel::bendsBehindAFlatEndAreJoined()
{
    // A stroke that curls back behind where it starts, as an "o" or an "e" does: its bends there
    // are joined, as everywhere else.
    QImage image(250, 250, QImage::Format_ARGB32);
    image.fill(Qt::white);
    const QPolygonF curl({QPointF(100, 100), QPointF(150, 100), QPointF(200, 100), QPointF(200, 160), QPointF(60, 160), QPointF(40, 175), QPointF(20, 160)});
    Stroke stroke = strokeOf(curl, {1.0, 0.9, 1.0, 0.9, 1.0, 0.9, 1.0}, Qt::black, 16.0);
    stroke.capStyle = Qt::FlatCap;
    QPainter painter(&image);
    stroke.paint(painter, 1.0);
    painter.end();
    QVERIFY(image.pixelColor(40, 181) != QColor(Qt::white)); // outside the bend, within its round joint
    QCOMPARE(image.pixelColor(95, 100), QColor(Qt::white)); // the start stays flat
}

void TestModel::squareEndedTapIsASquare()
{
    // A tap of square ends, its points in one place: a square, as Xournal++ draws it.
    Stroke stroke = strokeOf(QPolygonF({QPointF(30, 30), QPointF(30, 30), QPointF(30, 30)}), {1.0, 0.8, 1.0}, Qt::black, 10.0);
    stroke.capStyle = Qt::SquareCap;
    const QImage image = painted(stroke);
    QVERIFY(image.pixelColor(26, 26) != QColor(Qt::white)); // a corner a disc does not reach
    QCOMPARE(image.pixelColor(23, 30), QColor(Qt::white));
}

void TestModel::imageGeometryFollowsTransform()
{
    QInkDoc::Image image(QPointF(5, 6));
    image.m_image = QImage(4, 3, QImage::Format_ARGB32);
    QCOMPARE(image.boundingRect(), QRectF(5, 6, 4, 3));

    image.transform(QTransform::fromScale(2, 2));
    QCOMPARE(image.boundingRect(), QRectF(10, 12, 8, 6));

    QVERIFY(image.containedInPolygon(lasso(QRectF(0, 0, 20, 20), false)));
    QVERIFY(!image.containedInPolygon(lasso(QRectF(0, 0, 15, 15), false)));
    QVERIFY(image.containedInPolygon(lasso(QRectF(0, 0, 15, 15), true)));
    QVERIFY(!image.containedInPolygon(lasso(QRectF(50, 50, 10, 10), true)));
    // A clockwise lasso that only touches the image's edge selects it.
    QVERIFY(image.containedInPolygon(lasso(QRectF(0, 0, 10, 20), true)));
}

// The bounding box of the dark pixels of image.
QRect inkRect(const QImage &image)
{
    QRect ink;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qGray(image.pixel(x, y)) < 128) {
                ink |= QRect(x, y, 1, 1);
            }
        }
    }
    return ink;
}

void TestModel::textIsMeasuredInPoints()
{
    // A text's point size is in page units, as in a PDF: 72 points take 72 units, whatever the
    // screen's DPI (96 on Linux and Windows, 72 on macOS). A font sized in pixels is measured in
    // pixels on any device, so it is the reference.
    QInkDoc::Text text;
    text.m_text = QStringLiteral("Hg");
    text.m_font.setPointSizeF(72);
    QFont reference = text.m_font;
    reference.setPixelSize(72);
    const QRectF expected = QFontMetricsF(reference).boundingRect(QRectF(0, 0, 5, 5), Qt::AlignLeft, text.m_text);

    const QRectF rect = text.boundingRect();
    QVERIFY2(qAbs(rect.height() - expected.height()) <= 1, qPrintable(QStringLiteral("height %1, expected %2").arg(rect.height()).arg(expected.height())));
    QVERIFY2(qAbs(rect.width() - expected.width()) <= 2, qPrintable(QStringLiteral("width %1, expected %2").arg(rect.width()).arg(expected.width())));
}

void TestModel::textPaintsInPointsOnAnyDevice()
{
    // Painted on a device of 96 DPI, as screens on Linux, and of 72 DPI, as a PDF, a text covers
    // the same part of the page.
    QInkDoc::Text text;
    text.m_text = QStringLiteral("H");
    text.m_color = Qt::black;
    text.m_font.setPointSizeF(72);
    QList<QRect> inks;
    for (const int dotsPerMeter : {3780, 2835}) { // 96 and 72 DPI
        QImage image(300, 200, QImage::Format_ARGB32_Premultiplied);
        image.setDotsPerMeterX(dotsPerMeter);
        image.setDotsPerMeterY(dotsPerMeter);
        image.fill(Qt::white);
        QPainter painter(&image);
        text.paint(painter, 1.0);
        painter.end();
        inks.append(inkRect(image));
    }
    QVERIFY(!inks.at(1).isEmpty());
    QVERIFY2(qAbs(inks.at(0).height() - inks.at(1).height()) <= 1,
             qPrintable(QStringLiteral("ink %1 high at 96 DPI, %2 at 72 DPI").arg(inks.at(0).height()).arg(inks.at(1).height())));
    QVERIFY(qAbs(inks.at(0).top() - inks.at(1).top()) <= 1);
    QVERIFY(qAbs(inks.at(0).width() - inks.at(1).width()) <= 1);
    // Measured and painted alike: the ink lies within the text's bounding box.
    for (const QRect &ink : inks) {
        QVERIFY2(text.boundingRect().adjusted(-1, -1, 1, 1).contains(QRectF(ink)),
                 qPrintable(QStringLiteral("ink %1,%2 %3x%4").arg(ink.x()).arg(ink.y()).arg(ink.width()).arg(ink.height())));
    }
}

void TestModel::textGeometryFollowsTransform()
{
    QInkDoc::Text text;
    text.m_text = QStringLiteral("Hello");
    text.m_font = QFont(QStringLiteral("Sans Serif"), 12);
    const QRectF untransformed = text.boundingRect();
    QVERIFY(untransformed.width() > 0);
    QVERIFY(untransformed.height() > 0);

    text.transform(QTransform::fromTranslate(100, 50));
    QCOMPARE(text.boundingRect(), untransformed.translated(100, 50));
}

void TestModel::selectionTransformMovesElements()
{
    QInkDoc::Selection selection;
    selection.appendElement(strokeAt(10, 10));
    selection.setSelectionPolygon(QPolygonF(QRectF(0, 0, 30, 30)));
    QVERIFY(!selection.empty());
    QVERIFY(selection.selectionPolygon().containsPoint(QPointF(15, 15), Qt::OddEvenFill));

    selection.transform(QTransform::fromTranslate(100, 200), 3);
    QCOMPARE(selection.pageNum(), size_t(3));
    QCOMPARE(selection.boundingRect(), QRectF(100, 200, 30, 30));
    QVERIFY(!selection.selectionPolygon().containsPoint(QPointF(15, 15), Qt::OddEvenFill));
    QCOMPARE(firstX(selection, 0), 110.0);
    QCOMPARE(dynamic_cast<const Stroke *>(selection.elements().at(0).get())->points.first().y(), 210.0);

    QVERIFY(QInkDoc::Selection().empty());
}

void TestModel::selectionFinalizeWrapsElements()
{
    // Finalizing replaces the lasso by the elements' bounding box, padded when it is
    // narrower or lower than 10 points.
    QInkDoc::Selection wide;
    wide.appendElement(makeStroke(QPolygonF({QPointF(10, 10), QPointF(60, 60)}), 1.0).clone());
    wide.setSelectionPolygon(lasso(QRectF(0, 0, 100, 100), true));
    wide.finalize();
    QCOMPARE(wide.boundingRect(), QRectF(9, 9, 52, 52));

    QInkDoc::Selection flat;
    flat.appendElement(strokeAt(10, 10));
    flat.finalize();
    QCOMPARE(flat.boundingRect(), QRectF(9, 9, 12, 2).adjusted(-10, -10, 10, 10));
}

void TestModel::selectionGrabZones()
{
    using Zone = QInkDoc::Selection::GrabZone;
    QInkDoc::Selection selection;
    selection.setSelectionPolygon(QPolygonF(QRectF(100, 100, 50, 40)));

    // Handles are 10 pixels wide, so 10 points at zoom 1 and 5 points at zoom 2.
    QCOMPARE(selection.grabZone(QPointF(120, 120), 1.0), Zone::Move);
    QCOMPARE(selection.grabZone(QPointF(120, 95), 1.0), Zone::Top);
    QCOMPARE(selection.grabZone(QPointF(120, 145), 1.0), Zone::Bottom);
    QCOMPARE(selection.grabZone(QPointF(95, 120), 1.0), Zone::Left);
    QCOMPARE(selection.grabZone(QPointF(155, 120), 1.0), Zone::Right);
    QCOMPARE(selection.grabZone(QPointF(95, 95), 1.0), Zone::TopLeft);
    QCOMPARE(selection.grabZone(QPointF(155, 95), 1.0), Zone::TopRight);
    QCOMPARE(selection.grabZone(QPointF(95, 145), 1.0), Zone::BottomLeft);
    QCOMPARE(selection.grabZone(QPointF(155, 145), 1.0), Zone::BottomRight);
    QCOMPARE(selection.grabZone(QPointF(125, 70), 1.0), Zone::Rotate);
    QCOMPARE(selection.grabZone(QPointF(300, 300), 1.0), Zone::None);
    QCOMPARE(selection.grabZone(QPointF(120, 93), 2.0), Zone::None);
}

void TestModel::selectionBoxTurnsWithIt()
{
    // Turning a selection turns its box, and the handles around it: the rotate handle stays where
    // the turn left it, and the sides are the box's own.
    using Zone = QInkDoc::Selection::GrabZone;
    QInkDoc::Selection selection;
    selection.appendElement(makeStroke(QPolygonF({QPointF(100, 100), QPointF(200, 100)})).clone());
    selection.finalize();
    QCOMPARE(selection.boxAngle(), 0.0);
    QCOMPARE(selection.boundingRect(), QRectF(89, 89, 122, 22));
    QCOMPARE(selection.grabZone(QPointF(150, 59), 1.0), Zone::Rotate);

    // A quarter turn clockwise about its middle: the box's top faces right, its right side down.
    selection.transform(QTransform().translate(150, 100).rotate(90).translate(-150, -100), 0);
    selection.finalize();
    QCOMPARE(selection.boxAngle(), 90.0);
    QCOMPARE(selection.boxRect().size(), QSizeF(122, 22));
    QCOMPARE(selection.boundingRect(), QRectF(139, 39, 22, 122));
    QCOMPARE(selection.grabZone(QPointF(191, 100), 1.0), Zone::Rotate);
    QCOMPARE(selection.grabZone(QPointF(166, 100), 1.0), Zone::Top);
    QCOMPARE(selection.grabZone(QPointF(150, 166), 1.0), Zone::Right);
    QCOMPARE(selection.grabZone(QPointF(166, 166), 1.0), Zone::TopRight);
    QCOMPARE(selection.grabZone(QPointF(150, 59), 1.0), Zone::Move);

    // Moving it, or stretching it along its own sides, leaves it turned.
    selection.transform(QTransform::fromTranslate(10, 0), 0);
    selection.finalize();
    QCOMPARE(selection.boxAngle(), 90.0);
    selection.transform(QTransform().rotate(90).scale(2, 1).rotate(-90), 0);
    selection.finalize();
    QCOMPARE(selection.boxAngle(), 90.0);
    // Along its length: stretching widens the pen a little too.
    QVERIFY(selection.boxRect().width() > 200);
    QVERIFY(selection.boxRect().height() < 25);
}

void TestModel::elementsKnowTheirAngle()
{
    // Text and pictures are turned by their matrix; a stroke remembers how it was turned.
    QInkDoc::Text text;
    QCOMPARE(text.angle(), 0.0);
    text.transform(QTransform().rotate(30).scale(2, 1));
    QCOMPARE(text.angle(), 30.0);

    QInkDoc::Image image(QPointF(10, 10));
    image.transform(QTransform().rotate(-45));
    QCOMPARE(image.angle(), -45.0);

    const auto stroke = strokeAt(10, 10);
    QCOMPARE(stroke->angle(), 0.0);
    stroke->transform(QTransform().translate(50, 50).rotate(30).translate(-50, -50));
    QCOMPARE(stroke->angle(), 30.0);
    // Moved, or stretched along its turned sides, it stays turned; each turn adds to the one before.
    stroke->transform(QTransform::fromTranslate(7, -3));
    QCOMPARE(stroke->angle(), 30.0);
    stroke->transform(QTransform().rotate(30).scale(3, 0.5).rotate(-30));
    QCOMPARE(stroke->angle(), 30.0);
    stroke->transform(QTransform().rotate(170));
    QCOMPARE(stroke->angle(), -160.0);
    QCOMPARE(stroke->clone()->angle(), -160.0);

    // Stretched askew, as in the box of others, both take the direction their own level line has then.
    const auto askew = strokeAt(10, 10);
    QInkDoc::Text askewText;
    for (QInkDoc::Element *element : {static_cast<QInkDoc::Element *>(askew.get()), static_cast<QInkDoc::Element *>(&askewText)}) {
        element->transform(QTransform().rotate(45));
        element->transform(QTransform::fromScale(1, std::sqrt(3.0)));
        QCOMPARE(element->angle(), 60.0);
    }
}

void TestModel::newSelectionBoxTakesTheElementsAngle()
{
    // A new selection's box is turned as all its elements are, so that what was turned and is
    // selected again shows its turn; elements turned differently give an upright box.
    const auto turnedText = [](qreal angle) {
        QInkDoc::Text text;
        text.m_text = QStringLiteral("turned");
        text.transform(QTransform().translate(100, 100).rotate(angle));
        return text.clone();
    };
    const auto turnedStroke = [](qreal angle) {
        auto stroke = strokeAt(100, 100);
        stroke->transform(QTransform().rotate(angle));
        return stroke;
    };
    const auto boxAngle = [](std::vector<std::unique_ptr<QInkDoc::Element>> elements) {
        QInkDoc::Selection selection;
        for (auto &element : elements) {
            selection.appendElement(std::move(element));
        }
        selection.turnBoxToElements();
        selection.finalize();
        return selection.boxAngle();
    };
    const auto list = [](auto... elements) {
        std::vector<std::unique_ptr<QInkDoc::Element>> all;
        (all.push_back(std::move(elements)), ...);
        return all;
    };

    QCOMPARE(boxAngle(list(turnedText(30))), 30.0);
    QCOMPARE(boxAngle(list(turnedText(30), turnedText(390))), 30.0);
    QCOMPARE(boxAngle(list(turnedText(30), turnedText(45))), 0.0);
    QCOMPARE(boxAngle(list(turnedText(30), strokeAt(10, 10))), 0.0);
    QCOMPARE(boxAngle(list(strokeAt(10, 10))), 0.0);
    QCOMPARE(boxAngle(list(turnedStroke(30), turnedStroke(30))), 30.0);
    QCOMPARE(boxAngle(list(turnedStroke(30), turnedText(30))), 30.0);
    QCOMPARE(boxAngle(list(turnedStroke(30), turnedStroke(45))), 0.0);
    QCOMPARE(boxAngle(list(turnedStroke(30), strokeAt(10, 10))), 0.0);

    // The turned box fits the text as tightly as an upright box fits upright text (whatever the
    // fonts make its size: without fonts, as on CI's Windows, it is small enough to be padded).
    const auto boxSize = [&](qreal angle) {
        QInkDoc::Selection selection;
        selection.appendElement(turnedText(angle));
        selection.turnBoxToElements();
        selection.finalize();
        return selection.boxRect().size();
    };
    QCOMPARE(boxSize(30), boxSize(0));
}

void TestModel::polygonHelpers()
{
    const QPolygonF square = lasso(QRectF(0, 0, 10, 10), true);
    QCOMPARE(QInk::polygonSignedArea(square), 200.0);
    QCOMPARE(QInk::polygonSignedArea(lasso(QRectF(0, 0, 10, 10), false)), -200.0);
    QCOMPARE(QInk::polygonSignedArea(QPolygonF({QPointF(1, 1)})), 0.0);

    QVERIFY(QInk::polygonLinesIntersect(QPolygonF({QPointF(5, -5), QPointF(5, 5)}), square));
    QVERIFY(QInk::polygonLinesIntersect(QPolygonF({QPointF(15, 5), QPointF(5, 5)}), square));
    // The polygon is closed: its edge from the last point back to the first (here the
    // left side of the square) counts, whether or not the polygon repeats its first point.
    QVERIFY(QInk::polygonLinesIntersect(QPolygonF({QPointF(-5, 5), QPointF(5, 5)}), square));
    QVERIFY(!square.isClosed());
    // The line is open: a line that only crosses where its ends would join does not count.
    QVERIFY(!QInk::polygonLinesIntersect(QPolygonF({QPointF(-5, 2), QPointF(5, 2), QPointF(5, 8), QPointF(-5, 8)}), lasso(QRectF(-6, 4, 2, 2), true)));
    QVERIFY(!QInk::polygonLinesIntersect(QPolygonF({QPointF(2, 5), QPointF(8, 5)}), square));
    QVERIFY(!QInk::polygonLinesIntersect(QPolygonF({QPointF(20, 5), QPointF(30, 5)}), square));
}

void TestModel::transformStringRoundTrip()
{
    QTransform transform(1.5, 0.25, 0, -0.5, 2, 0, 10.125, -20, 1);
    const QString string = QInk::transformToString(transform);
    QCOMPARE(string, QStringLiteral("1.5 0.25 0 -0.5 2 0 10.125 -20 1"));
    QCOMPARE(QInk::stringToTransform(string), transform);

    // What is no matrix of a plane that leaves something to see is none.
    for (const char *none : {"",
                             "1 2 3",
                             "1 0 0 0 1 0 0 0 x",
                             "nan 0 0 0 1 0 0 0 1",
                             "1 0 0 0 inf 0 0 0 1",
                             "1 0 0 0 1 0 1e308 0 1",
                             "0 0 0 0 0 0 0 0 0",
                             "1 2 0 2 4 0 5 5 1",
                             "1 0 0.1 0 1 0 0 0 1",
                             "1 0 0 0 1 0 0 0 2"}) {
        QCOMPARE(QInk::stringToTransform(QString::fromLatin1(none)), std::nullopt);
    }

    // reallyScaleTransform scales the linear part and the translation, not the projective column.
    QCOMPARE(QInk::reallyScaleTransform(transform, 2.0), QTransform(3, 0.5, 0, -1, 4, 0, 20.25, -40, 1));
}

void TestModel::pagePaintsOnlyElementsInRegion()
{
    Page page;
    page.setWidth(100);
    page.setHeight(100);
    page.appendElement(makeStroke(QPolygonF({QPointF(10, 10), QPointF(40, 10)}), 4.0, QInkDoc::red).clone());
    page.appendElement(makeStroke(QPolygonF({QPointF(60, 80), QPointF(90, 80)}), 4.0, QInkDoc::blue).clone());

    const auto render = [&page](qreal zoom, QRectF region) {
        QImage image(int(100 * zoom), int(100 * zoom), QImage::Format_ARGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        page.paint(painter, zoom, region);
        return image;
    };

    QImage all = render(1.0, QRectF());
    QCOMPARE(all.pixelColor(25, 10), QInkDoc::red);
    QCOMPARE(all.pixelColor(75, 80), QInkDoc::blue);
    QCOMPARE(all.pixelColor(50, 50), QColor(Qt::white));

    QImage zoomed = render(2.0, QRectF());
    QCOMPARE(zoomed.pixelColor(50, 20), QInkDoc::red);
    QCOMPARE(zoomed.pixelColor(150, 160), QInkDoc::blue);

    // Only elements whose bounding box meets the region are painted.
    QImage clipped = render(1.0, QRectF(0, 0, 50, 50));
    QCOMPARE(clipped.pixelColor(25, 10), QInkDoc::red);
    QCOMPARE(clipped.pixelColor(75, 80), QColor(Qt::white));
}

// Three pages of different sizes: 400, 1000 and 300 high, 100, 300 and 200 wide.
QInkDoc::Document mixedPages()
{
    QInkDoc::Document document;
    document.pages.clear();
    for (const QSizeF size : {QSizeF(100, 400), QSizeF(300, 1000), QSizeF(200, 300)}) {
        Page page;
        page.setWidth(size.width());
        page.setHeight(size.height());
        document.pages.push_back(page);
    }
    return document;
}

void TestModel::layoutStacksPagesWithGaps()
{
    const QInkDoc::Document document = mixedPages();
    const QInkDoc::PageLayout layout(document, 1.0);
    QCOMPARE(layout.pageTop(0), 0.0);
    QCOMPARE(layout.pageTop(1), 410.0);
    QCOMPARE(layout.pageTop(2), 1420.0);
    QCOMPARE(layout.canvasSize(), QSize(300, 1720));

    const QInkDoc::PageLayout zoomed(document, 2.0);
    QCOMPARE(zoomed.pageTop(2), 2820.0); // 800 + 10 + 2000 + 10: the gaps stay 10 pixels
    QCOMPARE(zoomed.canvasSize(), QSize(600, 3420));
}

void TestModel::layoutFindsThePageAtAHeight_data()
{
    QTest::addColumn<qreal>("canvasY");
    QTest::addColumn<size_t>("pageNum");

    QTest::newRow("above the first page") << -50.0 << size_t(0);
    QTest::newRow("first page") << 200.0 << size_t(0);
    QTest::newRow("gap below the first page") << 405.0 << size_t(0);
    QTest::newRow("end of that gap") << 410.0 << size_t(0);
    QTest::newRow("second page") << 411.0 << size_t(1);
    QTest::newRow("last page") << 1460.0 << size_t(2);
    QTest::newRow("below the last page") << 5000.0 << size_t(2);
}

void TestModel::layoutFindsThePageAtAHeight()
{
    QFETCH(qreal, canvasY);
    QFETCH(size_t, pageNum);
    const QInkDoc::Document document = mixedPages();
    QCOMPARE(QInkDoc::PageLayout(document, 1.0).pageAt(canvasY), pageNum);
}

void TestModel::layoutConvertsPositions()
{
    // Pages above of other heights than the page itself.
    const QInkDoc::Document document = mixedPages();
    const QInkDoc::PageLayout layout(document, 1.0);
    // The last page is 200 wide, so 50 from the left of the 300 wide canvas.
    const QPointF onLastPage(80, 1460); // 400 + 10 + 1000 + 10 + 40
    QCOMPARE(layout.pageAt(onLastPage.y()), size_t(2));
    QCOMPARE(layout.toPage(onLastPage, 2), QPointF(30, 40));
    QCOMPARE(layout.toCanvas(QPointF(30, 40), 2), onLastPage);

    const QInkDoc::PageLayout zoomed(document, 2.0);
    QCOMPARE(zoomed.toPage(QPointF(160, 2900), 2), QPointF(30, 40));
    QCOMPARE(zoomed.toCanvas(QPointF(30, 40), 2), QPointF(160, 2900));
}

void TestModel::layoutRoundsPageHeightsUp()
{
    // At zoom 1.25 an A4 page (842 high) is 1052.5, so 1053 pixels high on the canvas, as its
    // buffer.
    QInkDoc::Document document; // one page
    document.pages.push_back(Page());
    const QInkDoc::PageLayout layout(document, 1.25);
    QCOMPARE(layout.pageTop(1), 1053.0 + 10.0);
    QCOMPARE(layout.canvasSize().height(), 1053 * 2 + 10);
}

void TestModel::droppedPhotoIsUpright_data()
{
    // The EXIF orientations: 1 upright, 2-4 mirrored or turned half way, 5-8 turned a quarter.
    QTest::addColumn<int>("orientation");
    for (int orientation = 1; orientation <= 8; ++orientation) {
        QTest::addRow("%d", orientation) << orientation;
    }
}

void TestModel::droppedPhotoIsUpright()
{
    // A photo stored sideways, its EXIF saying how to turn it, shows as Qt reads it turned; its
    // file and pixels are kept as they came.
    QFETCH(int, orientation);
    QImage stored(80, 40, QImage::Format_RGB32);
    QPainter quarters(&stored);
    quarters.fillRect(0, 0, 40, 20, Qt::red);
    quarters.fillRect(40, 0, 40, 20, Qt::blue);
    quarters.fillRect(0, 20, 40, 20, Qt::green);
    quarters.fillRect(40, 20, 40, 20, Qt::yellow);
    quarters.end();
    const QByteArray jpeg = jpegWithOrientation(stored, orientation);
    QVERIFY(!jpeg.isEmpty());

    QBuffer in;
    in.setData(jpeg);
    QImageReader reader(&in);
    reader.setAutoTransform(true);
    const QImage upright = reader.read();
    QCOMPARE(upright.size(), orientation >= 5 ? QSize(40, 80) : QSize(80, 40)); // Qt reads the tag

    QInkDoc::Image photo(QPointF(0, 0));
    QVERIFY(photo.loadDropped(jpeg));
    QCOMPARE(photo.m_image.size(), QSize(80, 40));
    QCOMPARE(photo.fileData(), jpeg);
    QCOMPARE(photo.boundingRect(), QRectF(QPointF(0, 0), upright.size()));

    QImage shown(upright.size(), QImage::Format_RGB32);
    shown.fill(Qt::black);
    QPainter painter(&shown);
    photo.paint(painter, 1.0);
    painter.end();
    for (const QPoint quarter : {QPoint(1, 1), QPoint(3, 1), QPoint(1, 3), QPoint(3, 3)}) {
        const QPoint at(quarter.x() * upright.width() / 4, quarter.y() * upright.height() / 4);
        const QColor want = upright.pixelColor(at);
        const QColor got = shown.pixelColor(at);
        QVERIFY2(qAbs(want.red() - got.red()) + qAbs(want.green() - got.green()) + qAbs(want.blue() - got.blue()) < 30,
                 qPrintable(QStringLiteral("at %1,%2: %3, not %4").arg(at.x()).arg(at.y()).arg(got.name(), want.name())));
    }

    // A picture read from a file is placed as stored: its matrix already holds how it is shown.
    QInkDoc::Image read(QPointF(0, 0));
    QVERIFY(read.loadFromData(jpeg));
    QCOMPARE(read.boundingRect(), QRectF(0, 0, 80, 40));
}

// Pages higher together than an int holds: the canvas is cut, not of a height that overflowed.
void TestModel::layoutOfFarTooManyPagesIsAsHighAsACanvasCanBe()
{
    QInkDoc::Document document;
    QInkDoc::Page page;
    page.setHeight(QInkDoc::Page::MaxSide);
    for (int i = 0; i < 20000; ++i) {
        document.pages.push_back(page);
    }
    QCOMPARE(QInkDoc::PageLayout(document, 10.0).canvasSize().height(), QInkDoc::CanvasPlace::MaxSide);
}

void TestModel::layoutCentresNarrowerPages()
{
    // Pages 100, 300 and 200 wide on a canvas as wide as the widest, each in its middle.
    const QInkDoc::Document document = mixedPages();
    const QInkDoc::PageLayout layout(document, 1.0);
    QCOMPARE(layout.pageLeft(0), 100.0);
    QCOMPARE(layout.pageLeft(1), 0.0);
    QCOMPARE(layout.pageLeft(2), 50.0);
    QCOMPARE(layout.toCanvas(QPointF(0, 0), 0), QPointF(100, 0));
    QCOMPARE(layout.toPage(QPointF(100, 0), 0), QPointF(0, 0));

    // On whole pixels, as the page buffers are copied: at 1.25 the pages are 125, 375 and 250
    // wide, so the last lies 62.5 from the left and is put at 62.
    const QInkDoc::PageLayout zoomed(document, 1.25);
    QCOMPARE(zoomed.pageLeft(0), 125.0);
    QCOMPARE(zoomed.pageLeft(2), 62.0);
}

namespace
{

using QInkDoc::PageBackground;

// A page of 200 × 300 points with a background, drawn at four pixels a point so that its thinnest
// lines cover whole pixels.
constexpr qreal Scale = 4.0;

QInkDoc::Page backgroundPage(const QString &style, const QString &config = QString(), QColor color = Qt::white)
{
    QInkDoc::Page page;
    page.setWidth(200);
    page.setHeight(300);
    page.setBackgroundColor(color);
    page.setBackground(PageBackground::fromXournal(style, config));
    return page;
}

QImage drawn(const QInkDoc::Page &page, QRectF region = QRectF())
{
    QImage image(qRound(page.width() * Scale), qRound(page.height() * Scale), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    page.paintBackground(painter, Scale, region);
    return image;
}

// The colour at a page position (points).
QColor at(const QImage &image, qreal x, qreal y)
{
    return image.pixelColor(static_cast<int>(x * Scale), static_cast<int>(y * Scale));
}

bool near(QColor a, QColor b)
{
    return std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue()) < 30 && a.alpha() == 255;
}

// How many pixels of a row, between two page x positions, are not the page's white.
int inkAlongRow(const QImage &image, qreal y, qreal fromX, qreal toX)
{
    int ink = 0;
    for (int x = static_cast<int>(fromX * Scale); x < static_cast<int>(toX * Scale); ++x) {
        ink += image.pixelColor(x, static_cast<int>(y * Scale)) != QColor(Qt::white) ? 1 : 0;
    }
    return ink;
}

}

void TestModel::backgroundIsPlainByDefault()
{
    const QInkDoc::Page page;
    QCOMPARE(page.background().style, PageBackground::Style::Plain);
    QCOMPARE(page.background().styleName(), QStringLiteral("plain"));
    QCOMPARE(page.background().configString(), QString());
}

void TestModel::copyKeepsTheBackground()
{
    const QInkDoc::Page page = backgroundPage(QStringLiteral("graph"), QStringLiteral("m1=40,rm=1"));
    const QInkDoc::Page copy(page);
    QCOMPARE(copy.background(), page.background());
    QInkDoc::Page assigned;
    assigned = page;
    QCOMPARE(assigned.background(), page.background());
}

void TestModel::configReadsAndWritesXournalsString_data()
{
    QTest::addColumn<QString>("config");
    QTest::newRow("empty") << QString();
    QTest::newRow("border") << QStringLiteral("m1=40,rm=1");
    QTest::newRow("bold") << QStringLiteral("m1=20,rm=1,bli=5,blw=1");
    QTest::newRow("right") << QStringLiteral("m1=-72");
    QTest::newRow("colour") << QStringLiteral("r1=20,f1=0xff112233");
    QTest::newRow("unknown key first") << QStringLiteral("zz=1,r1=10");
    QTest::newRow("part without =") << QStringLiteral("zz,r1=10");
    QTest::newRow("empty value") << QStringLiteral("r1=10,zz=");
}

void TestModel::configReadsAndWritesXournalsString()
{
    // What QInk reads it writes back as it was, keys it does not know included.
    QFETCH(QString, config);
    QCOMPARE(PageBackground::fromXournal(QStringLiteral("graph"), config).configString(), config);
}

void TestModel::partsWithoutEqualsAreNoSetting()
{
    // As in Xournal++, a part without "=" sets nothing: the r1 before it holds.
    const PageBackground background = PageBackground::fromXournal(QStringLiteral("graph"), QStringLiteral("r1=20,r1"));
    QCOMPARE(background.spacing(), 20.0);
    QCOMPARE(background.configString(), QStringLiteral("r1=20,r1"));
}

void TestModel::settingAValueKeepsTheRest()
{
    PageBackground background = PageBackground::fromXournal(QStringLiteral("graph"), QStringLiteral("zz=1,r1=10,m1=20"));
    background.setSpacing(20);
    QCOMPARE(background.configString(), QStringLiteral("zz=1,r1=20,m1=20"));
    QCOMPARE(background.spacing(), 20.0);

    background = PageBackground::fromXournal(QStringLiteral("graph"), QStringLiteral("zz=1"));
    background.setLineColor(QColor(0x11, 0x22, 0x33), Qt::white);
    QCOMPARE(background.configString(), QStringLiteral("zz=1,f1=0xff112233"));
    QCOMPARE(background.lineColor(Qt::white), QColor(0x11, 0x22, 0x33));
    // On a dark page the colour is the one for dark pages.
    background.setLineColor(QColor(0x44, 0x55, 0x66), QColor(0x20, 0x20, 0x20));
    QCOMPARE(background.configString(), QStringLiteral("zz=1,f1=0xff112233,af1=0xff445566"));
    QCOMPARE(background.lineColor(QColor(0x20, 0x20, 0x20)), QColor(0x44, 0x55, 0x66));
}

void TestModel::badValuesFallBackToXournalsDefaults_data()
{
    QTest::addColumn<QString>("config");
    QTest::newRow("r1=0") << QStringLiteral("r1=0");
    QTest::newRow("r1=-5") << QStringLiteral("r1=-5");
    QTest::newRow("r1=nan") << QStringLiteral("r1=nan");
    QTest::newRow("r1=inf") << QStringLiteral("r1=inf");
    QTest::newRow("r1=x") << QStringLiteral("r1=x");
    QTest::newRow("r1=0.01") << QStringLiteral("r1=0.01");
    QTest::newRow("bli=-1") << QStringLiteral("bli=-1");
    QTest::newRow("lw=-1") << QStringLiteral("lw=-1");
    QTest::newRow("f1=zz") << QStringLiteral("f1=zz");
    QTest::newRow("no value") << QStringLiteral("r1");
    QTest::newRow("empty parts") << QStringLiteral("==,,");
}

void TestModel::badValuesFallBackToXournalsDefaults()
{
    QFETCH(QString, config);
    const PageBackground background = PageBackground::fromXournal(QStringLiteral("graph"), config);
    QCOMPARE(background.spacing(), 14.17);
    QCOMPARE(background.boldInterval(), 0);
    QCOMPARE(background.lineWidth(), 0.5);
    QCOMPARE(background.lineColor(Qt::white), QColor(0xbd, 0xbd, 0xbd));
    drawn(backgroundPage(QStringLiteral("graph"), config)); // and drawing it ends
    drawn(backgroundPage(QStringLiteral("dotted"), config));
    drawn(backgroundPage(QStringLiteral("isograph"), config));
}

void TestModel::unknownStyleIsPlain()
{
    QCOMPARE(PageBackground::fromXournal(QStringLiteral("nonsense"), QString()).style, PageBackground::Style::Plain);
}

void TestModel::ruledLinesStartBelowTheHeader()
{
    // Every 24 points from 80, to no lower than 60 above the bottom: 80, 104, … 224.
    const QImage image = drawn(backgroundPage(QStringLiteral("ruled")));
    const QColor blue(0x40, 0xa0, 0xff);
    QVERIFY(near(at(image, 100, 80), blue));
    QVERIFY(near(at(image, 100, 104), blue));
    QVERIFY(near(at(image, 1, 224), blue)); // across the whole page
    QCOMPARE(at(image, 100, 92), QColor(Qt::white));
    QCOMPARE(at(image, 100, 60), QColor(Qt::white));
    for (qreal y = 226; y < 300; y += 0.25) {
        QCOMPARE(inkAlongRow(image, y, 0, 200), 0);
    }
}

void TestModel::linedHasItsMarginLine()
{
    const QColor pink(0xff, 0x00, 0x80);
    QVERIFY(near(at(drawn(backgroundPage(QStringLiteral("lined"))), 72, 40), pink));
    QVERIFY(near(at(drawn(backgroundPage(QStringLiteral("lined"))), 72, 299), pink)); // top to bottom
    QVERIFY(near(at(drawn(backgroundPage(QStringLiteral("lined"), QStringLiteral("m1=-72"))), 128, 40), pink));
}

void TestModel::graphLinesEveryStep()
{
    const QImage image = drawn(backgroundPage(QStringLiteral("graph")));
    const QColor grey(0xbd, 0xbd, 0xbd);
    QVERIFY(near(at(image, 100, 14.17), grey));
    QVERIFY(near(at(image, 14.17, 100), grey));
    QVERIFY(near(at(image, 13 * 14.17, 100), grey));
    QCOMPARE(at(image, 7, 7), QColor(Qt::white));
    // None on the edge, where it would be cut in half.
    QCOMPARE(at(image, 0, 100), QColor(Qt::white));
    QCOMPARE(at(image, 100, 0), QColor(Qt::white));
}

void TestModel::graphWithBorderStopsAtTheMargin()
{
    // Margin 40, rounded to the grid: lines from 3 × 14.17 to 11 × 14.17 across.
    const QImage image = drawn(backgroundPage(QStringLiteral("graph"), QStringLiteral("m1=40,rm=1")));
    QCOMPARE(at(image, 20, 20), QColor(Qt::white));
    QCOMPARE(at(image, 20, 3 * 14.17), QColor(Qt::white));
    QVERIFY(at(image, 100, 3 * 14.17) != QColor(Qt::white));
    QVERIFY(at(image, 3 * 14.17, 100) != QColor(Qt::white));
    QCOMPARE(at(image, 2 * 14.17, 100), QColor(Qt::white));
    QCOMPARE(at(image, 12 * 14.17, 100), QColor(Qt::white));
}

void TestModel::graphBoldEveryFifth()
{
    const QImage image = drawn(backgroundPage(QStringLiteral("graph"), QStringLiteral("bli=5,blw=2")));
    const int thin = inkAlongRow(image, 100.5 + 3, 14.17 - 3, 14.17 + 3);
    const int bold = inkAlongRow(image, 100.5 + 3, 5 * 14.17 - 3, 5 * 14.17 + 3);
    QVERIFY2(thin > 0 && bold >= 3 * thin, qPrintable(QStringLiteral("%1 and %2").arg(thin).arg(bold)));
}

void TestModel::dottedDots()
{
    const QImage image = drawn(backgroundPage(QStringLiteral("dotted")));
    QVERIFY(near(at(image, 14.17, 14.17), QColor(0xbd, 0xbd, 0xbd)));
    QVERIFY(near(at(image, 14 * 14.17, 20 * 14.17), QColor(0xbd, 0xbd, 0xbd)));
    QCOMPARE(at(image, 7, 7), QColor(Qt::white));
    QCOMPARE(at(image, 14.17, 7), QColor(Qt::white));
    QCOMPARE(at(image, 100, 14.17), QColor(Qt::white)); // dots, not lines
}

void TestModel::stavesDrawFiveLines()
{
    // A staff of five lines 5 apart from 80, from x 50 to 150, closed at both ends.
    const QImage image = drawn(backgroundPage(QStringLiteral("staves")));
    for (int line = 0; line < 5; ++line) {
        QVERIFY(near(at(image, 100, 80 + 5 * line), Qt::black));
    }
    QCOMPARE(at(image, 100, 82.5), QColor(Qt::white));
    QCOMPARE(at(image, 30, 80), QColor(Qt::white));
    QVERIFY(near(at(image, 50, 82.5), Qt::black));
    QVERIFY(near(at(image, 150, 82.5), Qt::black));
    QCOMPARE(at(image, 100, 110), QColor(Qt::white));
    // The next staff: 40 + (0.5 + 20) + 4 × 0.5 = 62.5 below.
    QVERIFY(near(at(image, 100, 80 + 62.5), Qt::black));
}

void TestModel::isometricDrawsSomething_data()
{
    QTest::addColumn<QString>("style");
    QTest::newRow("isodotted") << QStringLiteral("isodotted");
    QTest::newRow("isograph") << QStringLiteral("isograph");
}

void TestModel::isometricDrawsSomething()
{
    // Centred on the page, a triangle's side (14.17) from its edges at least.
    QFETCH(QString, style);
    const QImage image = drawn(backgroundPage(style));
    QVERIFY(inkAlongRow(image, 150, 0, 200) > 0 || inkAlongRow(image, 151, 0, 200) > 0);
    for (qreal y = 0; y < 300; y += 0.5) {
        QCOMPARE(inkAlongRow(image, y, 0, 13), 0);
        QCOMPARE(inkAlongRow(image, y, 187, 200), 0);
    }
    QCOMPARE(inkAlongRow(image, 5, 0, 200), 0);
    QCOMPARE(inkAlongRow(image, 295, 0, 200), 0);
}

void TestModel::darkPageUsesTheAltColours()
{
    const QImage image = drawn(backgroundPage(QStringLiteral("graph"), QString(), QColor(0x20, 0x20, 0x20)));
    QVERIFY(near(at(image, 100, 14.17), QColor(0x43, 0x43, 0x43)));
    QVERIFY(near(at(image, 7, 7), QColor(0x20, 0x20, 0x20)));
}

void TestModel::onlyTheRegionIsDrawn()
{
    const QImage image = drawn(backgroundPage(QStringLiteral("ruled")), QRectF(0, 0, 200, 90));
    QVERIFY(near(at(image, 100, 80), QColor(0x40, 0xa0, 0xff)));
    QCOMPARE(at(image, 100, 92).alpha(), 0); // not even the paper
    QCOMPARE(at(image, 100, 104).alpha(), 0);
}

void TestModel::zeroLineWidthDrawsNothing()
{
    const QImage image = drawn(backgroundPage(QStringLiteral("graph"), QStringLiteral("lw=0")));
    for (qreal y = 0; y < 300; y += 1.0) {
        QCOMPARE(inkAlongRow(image, y, 0, 200), 0);
    }
}

void TestModel::xournalEntriesAreItsMenu()
{
    const QList<PageBackground::Entry> &entries = PageBackground::xournalEntries();
    const QStringList names{QStringLiteral("Plain"),
                            QStringLiteral("Ruled"),
                            QStringLiteral("Ruled with vertical line"),
                            QStringLiteral("Ruled with vertical line on the right"),
                            QStringLiteral("Staves"),
                            QStringLiteral("Graph"),
                            QStringLiteral("Dotted"),
                            QStringLiteral("Isometric Dotted"),
                            QStringLiteral("Isometric Graph"),
                            QStringLiteral("Graph with border"),
                            QStringLiteral("Graph with border (bold every 5th)")};
    const QStringList styles{QStringLiteral("plain"),
                             QStringLiteral("ruled"),
                             QStringLiteral("lined"),
                             QStringLiteral("lined"),
                             QStringLiteral("staves"),
                             QStringLiteral("graph"),
                             QStringLiteral("dotted"),
                             QStringLiteral("isodotted"),
                             QStringLiteral("isograph"),
                             QStringLiteral("graph"),
                             QStringLiteral("graph")};
    const QStringList configs{QString(),
                              QString(),
                              QString(),
                              QStringLiteral("m1=-72"),
                              QString(),
                              QString(),
                              QString(),
                              QString(),
                              QString(),
                              QStringLiteral("m1=40,rm=1"),
                              QStringLiteral("m1=20,rm=1,bli=5,blw=1")};
    QCOMPARE(entries.size(), qsizetype(11));
    for (qsizetype i = 0; i < entries.size(); ++i) {
        QCOMPARE(QString::fromUtf8(entries.at(i).name), names.at(i));
        QCOMPARE(entries.at(i).background.styleName(), styles.at(i));
        QCOMPARE(entries.at(i).background.configString(), configs.at(i));
    }
}

void TestModel::papersDrawQuickly_data()
{
    QTest::addColumn<QString>("style");
    QTest::addColumn<QString>("config");
    for (const char *style : {"ruled", "lined", "staves", "graph", "dotted", "isodotted", "isograph"}) {
        QTest::newRow(style) << QString::fromLatin1(style) << QString();
    }
    QTest::newRow("dotted every 2 mm") << QStringLiteral("dotted") << QStringLiteral("r1=5.67"); // the least Page Settings sets
}

void TestModel::papersDrawQuickly()
{
    // A whole A4 page at zoom 2 on a display at 125%, as when it comes into view: well under a
    // second whatever the paper, as the page is drawn again at every zoom.
    QFETCH(QString, style);
    QFETCH(QString, config);
    QInkDoc::Page page;
    page.setBackground(PageBackground::fromXournal(style, config));
    QImage image(qRound(595 * 2 * 1.25), qRound(842 * 2 * 1.25), QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(1.25);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QElapsedTimer timer;
    timer.start();
    page.paintBackground(painter, 2.0);
    const qint64 elapsed = timer.elapsed();
    QVERIFY2(elapsed < 400, qPrintable(QStringLiteral("%1 ms").arg(elapsed)));
}

void TestModel::revisionChangesWithEveryChange()
{
    // Every change takes a new revision, from one counter for all pages; a copy keeps its page's.
    QInkDoc::Page page;
    QSet<quint64> seen{page.revision()};
    auto changed = [&](const char *what) {
        QVERIFY2(!seen.contains(page.revision()), what);
        seen.insert(page.revision());
    };
    page.appendElement(makeStroke(QPolygonF({QPointF(10, 10), QPointF(20, 20)})).clone());
    changed("append");
    page.insertElement(0, makeStroke(QPolygonF({QPointF(30, 10), QPointF(40, 20)})).clone());
    changed("insert");
    page.prependElement(makeStroke(QPolygonF({QPointF(50, 10), QPointF(60, 20)})).clone());
    changed("prepend");
    page.changeStrokeColor(0, Qt::red);
    changed("colour");
    page.changePenWidth(0, 3.0);
    changed("width");
    page.changeStrokePattern(0, QInkDoc::dashLinePattern);
    changed("pattern");
    page.removeElementAt(0);
    changed("remove");
    page.setWidth(300);
    changed("page width");
    page.setHeight(300);
    changed("page height");
    page.setBackgroundColor(Qt::yellow);
    changed("page colour");
    page.setBackground(QInkDoc::PageBackground::fromXournal(u"graph", u""));
    changed("paper");

    const QInkDoc::Page copy(page);
    QCOMPARE(copy.revision(), page.revision());
    QInkDoc::Page assigned;
    assigned = page;
    QCOMPARE(assigned.revision(), page.revision());
    QVERIFY(QInkDoc::Page().revision() != QInkDoc::Page().revision());
}

// Elements taken from a page (as a selection takes them, last position first) and put back (as its
// undo does) are where they were, and each element's box is still beside it.
void TestModel::insertElementsPutsThemBackWhereTheyWere()
{
    Page page;
    QList<qreal> original;
    for (int i = 0; i < 20; ++i) {
        page.appendElement(strokeAt(10 * i, 0));
        original.append(10 * i);
    }
    std::vector<QPair<std::unique_ptr<QInkDoc::Element>, size_t>> taken;
    for (const size_t position : {19, 11, 4, 3, 0}) {
        taken.emplace_back(page.elements().at(position)->clone(), position);
    }
    for (const auto &elementAndPosition : taken) {
        page.removeElementAt(elementAndPosition.second);
    }
    QCOMPARE(page.elements().size(), size_t(15));

    page.insertElements(taken);

    QCOMPARE(firstXs(page), original);
    for (size_t i = 0; i < page.elements().size(); ++i) {
        QCOMPARE(page.elementBounds(i), page.elements().at(i)->boundingRect());
    }
}

namespace
{
QInkDoc::PageList fivePages()
{
    QInkDoc::PageList list;
    for (int i = 0; i < 5; ++i) {
        Page page;
        page.appendElement(strokeAt(10 * i, 0));
        list.push_back(std::move(page));
    }
    return list;
}
}

void TestModel::copiedPagesAreShared()
{
    const QInkDoc::PageList original = fivePages();
    const QInkDoc::PageList copy = original;
    QCOMPARE(copy.size(), size_t(5));
    for (size_t i = 0; i < copy.size(); ++i) {
        QVERIFY(copy.shares(i, original));
    }
}

void TestModel::editingCopiesThatPageOnly()
{
    QInkDoc::PageList original = fivePages();
    const QInkDoc::PageList copy = original;
    original.edit(2).appendElement(strokeAt(0, 50));
    QCOMPARE(original.at(2).elements().size(), size_t(2));
    QCOMPARE(copy.at(2).elements().size(), size_t(1));
    QVERIFY(!copy.shares(2, original));
    for (const size_t i : {0, 1, 3, 4}) {
        QVERIFY(copy.shares(i, original));
    }
}

void TestModel::editingAnUnsharedPageDoesNotCopy()
{
    QInkDoc::PageList list = fivePages();
    Page *first = &list.edit(1);
    QCOMPARE(&list.edit(1), first);
    {
        const QInkDoc::PageList copy = list;
        QVERIFY(&list.edit(1) != first); // shared then: copied
    }
    Page *second = &list.edit(1);
    QCOMPARE(&list.edit(1), second); // the copy is gone: no copy again
}

// One page shared (as a page drawn on a worker thread holds it) stays as it was while the list
// changes it: the list copies it first.
void TestModel::pageListShareSurvivesAnEdit()
{
    QInkDoc::PageList list = fivePages();
    const std::shared_ptr<const Page> shared = list.share(3);
    list.edit(3).appendElement(strokeAt(0, 50));
    QCOMPARE(shared->elements().size(), size_t(1));
    QCOMPARE(list.at(3).elements().size(), size_t(2));
    QVERIFY(shared.get() != &list.at(3));
}

// A copy read on another thread (as a save's or a recovery copy's) keeps its pages as they were
// while the window goes on editing them.
void TestModel::copyTakenWhileEditingKeepsItsPages()
{
    QInkDoc::Document original;
    original.pages = fivePages();
    QInkDoc::Document copy = original;
    const QString before = QString::fromUtf8(copy.toQInkXml());
    std::atomic_bool differs = false;
    QThread *reader = QThread::create([&copy, &before, &differs] {
        for (int i = 0; i < 200; ++i) {
            if (copy.pages.at(0).elements().size() != 1 || QString::fromUtf8(copy.toQInkXml()) != before) {
                differs = true;
            }
        }
    });
    reader->start();
    for (int i = 0; i < 300; ++i) {
        original.pages.edit(0).appendElement(strokeAt(i, 100));
    }
    QVERIFY(reader->wait(60000));
    delete reader;
    QVERIFY(!differs);
    QCOMPARE(copy.pages.at(0).elements().size(), size_t(1));
    QCOMPARE(original.pages.at(0).elements().size(), size_t(301));
}

// Copies freed on another thread while the list they came from is edited: each edit sees the page
// as it last changed it, whether or not a copy still shared it.
void TestModel::copyFreedOnAnotherThreadWhileEditing()
{
    QInkDoc::PageList list = fivePages();
    for (int round = 0; round < 200; ++round) {
        auto copy = std::make_unique<QInkDoc::PageList>(list);
        QThread *freeing = QThread::create([held = std::move(copy)]() mutable {
            size_t elements = 0;
            for (const Page &page : *held) {
                elements += page.elements().size();
            }
            Q_UNUSED(elements);
            held.reset();
        });
        freeing->start();
        list.edit(0).appendElement(strokeAt(round, 200));
        list.edit(0).appendElement(strokeAt(round, 300));
        QVERIFY(freeing->wait(10000));
        delete freeing;
    }
    QCOMPARE(list.at(0).elements().size(), size_t(401));
    QCOMPARE(list.at(1).elements().size(), size_t(1));
}

// The outline of a stroke is the shape its segments cover, each round at both ends and as wide
// as its segment width.
void TestModel::outlineOfTwoPointsIsACapsule()
{
    const QPainterPath outline = QInkDoc::strokeOutline(QPolygonF({QPointF(0, 0), QPointF(100, 0)}), {10.0}, 0.0001);
    const QRectF bounds = outline.boundingRect();
    QVERIFY(std::abs(bounds.left() + 5) < 0.01 && std::abs(bounds.top() + 5) < 0.01);
    QVERIFY(std::abs(bounds.width() - 110) < 0.01 && std::abs(bounds.height() - 10) < 0.01);
    QVERIFY(outline.contains(QPointF(50, 4.9)));
    QVERIFY(!outline.contains(QPointF(50, 5.1)));
    QVERIFY(outline.contains(QPointF(-4.9, 0)));
    QVERIFY(!outline.contains(QPointF(-5.1, 0)));
    QVERIFY(outline.contains(QPointF(104.9, 0)));
}

void TestModel::outlineCoversEveryDisc_data()
{
    QTest::addColumn<bool>("smooth");
    QTest::newRow("widths changing smoothly, as pressure makes them") << true;
    QTest::newRow("widths jumping from segment to segment") << false;
}

void TestModel::outlineCoversEveryDisc()
{
    // A wobbly line with sharp turns between points close together: around every point, the disc
    // of its widest segment is inside, as the segments' round ends cover it.
    QFETCH(bool, smooth);
    QPolygonF points;
    QVector<qreal> widths;
    qreal angle = 0.3;
    QPointF at(50, 50);
    for (int i = 0; i < 60; ++i) {
        points.append(at);
        angle += 0.9 * std::sin(i * 1.7);
        at += QPointF(std::cos(angle), std::sin(angle)) * (1.0 + (i % 5));
        if (i > 0) {
            widths.append(smooth ? 6.0 + 3.0 * std::sin(i * 0.15) : 2.0 + (i * 7 % 11));
        }
    }
    const QPainterPath outline = QInkDoc::strokeOutline(points, widths, 0.01);
    for (qsizetype i = 0; i < points.size(); ++i) {
        const qreal before = i > 0 ? widths.at(i - 1) : 0.0;
        const qreal after = i + 1 < points.size() ? widths.at(i) : 0.0;
        const qreal radius = 0.95 * std::max(before, after) / 2;
        for (int k = 0; k < 16; ++k) {
            const QPointF probe = points.at(i) + QPointF(std::cos(k * 0.3927), std::sin(k * 0.3927)) * radius;
            QVERIFY2(outline.contains(probe), qPrintable(QStringLiteral("point %1, angle %2").arg(i).arg(k)));
        }
    }
}

void TestModel::outlineHasNoGapAtAHairpin()
{
    const QPainterPath outline = QInkDoc::strokeOutline(QPolygonF({QPointF(0, 0), QPointF(100, 0), QPointF(0, 1)}), {10.0, 10.0}, 0.01);
    QVERIFY(outline.contains(QPointF(104.9, 0.5)));
    QVERIFY(outline.contains(QPointF(50, 0.5)));
    QVERIFY(outline.contains(QPointF(50, 5.5)));
}

void TestModel::outlineOfRepeatedPointsIsFinite()
{
    QPolygonF points;
    for (int i = 0; i < 5; ++i) {
        points.append(QPointF(10, 10));
    }
    points.append(QPointF(30, 10));
    points.append(QPointF(30, 30));
    const QPainterPath outline = QInkDoc::strokeOutline(points, QVector<qreal>(points.size() - 1, 4.0), 0.01);
    const QRectF bounds = outline.boundingRect();
    QVERIFY(std::isfinite(bounds.width()) && std::isfinite(bounds.height()));
    QVERIFY(!bounds.isEmpty());
    QVERIFY(outline.contains(QPointF(10, 11.9))); // the repeated point is a disc
}

void TestModel::outlineOfNoWidthIsEmpty()
{
    QVERIFY(QInkDoc::strokeOutline(QPolygonF({QPointF(0, 0), QPointF(10, 10), QPointF(20, 0)}), {0.0, 0.0}, 0.01).isEmpty());
    QVERIFY(QInkDoc::strokeOutline(QPolygonF({QPointF(0, 0)}), {}, 0.01).isEmpty());
}

// Pressure that changes from point to point by more than the tolerance (pen width 3 at 400 %,
// the pressure 0.08 apart from point to point) still makes one piece: the joints follow the wider
// round end, with no disc laid over each (a disc a point made strokes slower to draw than lines,
// and PDFs larger).
void TestModel::outlineOfUnevenPressureIsOnePiece()
{
    QPolygonF points;
    QVector<qreal> widths;
    for (int i = 0; i <= 40; ++i) {
        points.append(QPointF(i * 4.0, 20 * std::sin(i / 8.0)));
        if (i > 0) {
            widths.append(12.0 + (i % 2 == 0 ? 0.5 : -0.5)); // jumps of 1 px at every point
        }
    }
    const QPainterPath outline = QInkDoc::strokeOutline(points, widths, 0.1);
    QCOMPARE(outline.toSubpathPolygons().size(), 1);
    for (int i = 0; i + 1 < points.size(); ++i) {
        // It covers what each segment drawn with round ends covers: its middle and its ends.
        const QPointF middle = (points.at(i) + points.at(i + 1)) / 2;
        const QPointF across = QPointF(points.at(i + 1).y() - points.at(i).y(), points.at(i).x() - points.at(i + 1).x());
        const QPointF side = across / std::hypot(across.x(), across.y()) * (widths.at(i) / 2 - 0.2);
        QVERIFY(outline.contains(middle + side));
        QVERIFY(outline.contains(middle - side));
    }
}

// A long stroke over the page is filled in pieces of at most 64 segments, each near itself, far
// quicker than one polygon over the page; the pieces meet with round ends, leaving no gap.
void TestModel::outlineOfALongStrokeIsInPieces()
{
    QPolygonF points;
    QVector<qreal> widths;
    for (int i = 0; i < 1000; ++i) {
        points.append(QPointF(300 + 250 * std::sin(i / 37.0), 300 + 250 * std::cos(i / 23.0)));
        if (i > 0) {
            widths.append(2.0);
        }
    }
    const QList<QPolygonF> pieces = QInkDoc::strokeOutlinePolygons(points, widths, 0.1);
    QCOMPARE(pieces.size(), 16); // 999 segments
    const QPainterPath outline = QInkDoc::strokeOutline(points, widths, 0.1);
    for (const QPointF &point : points) {
        QVERIFY(outline.contains(point));
    }
}

// A point that is no number (from a damaged file) is left out, with its segments: the outline's
// points are all numbers, and the rest of the stroke is there.
void TestModel::outlineSkipsPointsThatAreNoNumbers()
{
    const qreal nan = std::numeric_limits<qreal>::quiet_NaN();
    const QPolygonF points({QPointF(0, 0), QPointF(10, 0), QPointF(nan, 5), QPointF(30, 0), QPointF(40, 0)});
    const QList<QPolygonF> pieces = QInkDoc::strokeOutlinePolygons(points, {4.0, 4.0, 4.0, 4.0}, 0.1);
    QVERIFY(!pieces.isEmpty());
    for (const QPolygonF &piece : pieces) {
        for (const QPointF &point : piece) {
            QVERIFY(std::isfinite(point.x()) && std::isfinite(point.y()));
        }
    }
    const QPainterPath outline = QInkDoc::strokeOutline(points, {4.0, 4.0, 4.0, 4.0}, 0.1);
    QVERIFY(outline.contains(QPointF(5, 0)));
    QVERIFY(outline.contains(QPointF(35, 0)));
}

// A see-through stroke whose width changes is one shape too: no darker spots where its segments
// meet.
void TestModel::seeThroughPressureStrokeIsEven()
{
    Stroke stroke;
    stroke.color = QColor(0, 0, 0, 128);
    stroke.penWidth = 6.0;
    stroke.pattern = QInkDoc::solidLinePattern;
    for (int i = 0; i <= 40; ++i) {
        const qreal a = i * 0.04;
        stroke.points.append(QPointF(60 + 60 * std::cos(a), 60 + 60 * std::sin(a)) + QPointF(10, 10));
        stroke.pressures.append(0.7 + 0.3 * std::sin(i * 0.3));
    }
    QImage image(400, 400, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    stroke.paint(painter, 2.0);
    painter.end();
    // Along the middle of the stroke, well inside it: one colour.
    int lightest = 0;
    int darkest = 255;
    for (qsizetype i = 0; i + 1 < stroke.points.size(); ++i) {
        for (const qreal t : {0.0, 0.25, 0.5, 0.75}) {
            const QPointF at = (stroke.points.at(i) * (1 - t) + stroke.points.at(i + 1) * t) * 2.0;
            const int grey = qGray(image.pixel(at.toPoint()));
            lightest = std::max(lightest, grey);
            darkest = std::min(darkest, grey);
        }
    }
    QVERIFY2(lightest - darkest <= 2, qPrintable(QStringLiteral("greys from %1 to %2").arg(darkest).arg(lightest)));
}

namespace
{
std::unique_ptr<Stroke> appendable(qreal x)
{
    return std::make_unique<Stroke>(makeStroke(QPolygonF({QPointF(x, 10), QPointF(x + 5, 20)}), 1.0));
}
}

// What was appended to a page since one of its revisions, as a picture drawn at that revision
// needs to catch up: the strokes written meanwhile.
void TestModel::appendedSinceCountsAppends()
{
    QInkDoc::Page page;
    page.appendElement(appendable(1));
    const quint64 drawn = page.revision();
    page.appendElement(appendable(2));
    page.appendElement(appendable(3));
    page.appendElements([] {
        std::vector<std::unique_ptr<QInkDoc::Element>> more;
        more.push_back(appendable(4));
        return more;
    }());
    QCOMPARE(page.appendedSince(drawn), std::optional<size_t>(3));
}

void TestModel::appendedSinceIsZeroWithoutChange()
{
    QInkDoc::Page page;
    page.appendElement(appendable(1));
    QCOMPARE(page.appendedSince(page.revision()), std::optional<size_t>(0));
}

// Anything but an append since: not known, the picture is drawn again.
void TestModel::appendedSinceIsUnknownAfterAnyOtherChange_data()
{
    QTest::addColumn<int>("change");
    QTest::newRow("remove") << 0;
    QTest::newRow("insert") << 1;
    QTest::newRow("prepend") << 2;
    QTest::newRow("element changed") << 3;
    QTest::newRow("colour") << 4;
    QTest::newRow("paper") << 5;
    QTest::newRow("size") << 6;
}

void TestModel::appendedSinceIsUnknownAfterAnyOtherChange()
{
    QFETCH(int, change);
    QInkDoc::Page page;
    page.appendElement(appendable(1));
    page.appendElement(appendable(2));
    const quint64 drawn = page.revision();
    page.appendElement(appendable(3));
    switch (change) {
    case 0:
        page.removeElementAt(0);
        break;
    case 1:
        page.insertElement(1, appendable(9));
        break;
    case 2:
        page.prependElement(appendable(9));
        break;
    case 3:
        QVERIFY(page.changePenWidth(0, 4.0));
        break;
    case 4:
        page.setBackgroundColor(Qt::yellow);
        break;
    case 5:
        page.setBackground(QInkDoc::PageBackground::fromXournal(u"lined", u""));
        break;
    case 6:
        page.setWidth(300);
        break;
    }
    page.appendElement(appendable(4));
    QCOMPARE(page.appendedSince(drawn), std::nullopt);
    // From the change on, appends are known again.
    const quint64 later = page.revision();
    page.appendElement(appendable(5));
    QCOMPARE(page.appendedSince(later), std::optional<size_t>(1));
}

void TestModel::appendedSinceSurvivesACopy()
{
    QInkDoc::Page page;
    page.appendElement(appendable(1));
    const quint64 drawn = page.revision();
    page.appendElement(appendable(2));
    const QInkDoc::Page copy = page;
    QCOMPARE(copy.appendedSince(drawn), std::optional<size_t>(1));
    QInkDoc::Page assigned;
    assigned = page;
    QCOMPARE(assigned.appendedSince(drawn), std::optional<size_t>(1));
}

// A revision of a state an undo went back from is none of the page's now: the picture drawn at it
// shows strokes the page no longer has.
void TestModel::appendedSinceIsUnknownForAnotherBranch()
{
    QInkDoc::Page page;
    page.appendElement(appendable(1));
    const QInkDoc::Page before = page;
    page.appendElement(appendable(2));
    const quint64 undone = page.revision();
    page = before; // as an undo puts back the copy it kept
    page.appendElement(appendable(3));
    QCOMPARE(page.appendedSince(undone), std::nullopt);
}

void TestModel::canvasLiesInItsView_data()
{
    using QInkDoc::CanvasPlace;
    QTest::addColumn<QSize>("canvas");
    QTest::addColumn<QPoint>("scroll");
    QTest::addColumn<QPoint>("maximum");
    QTest::addColumn<QPoint>("origin");
    // In a view of 1000 by 600.
    QTest::newRow("long, in the middle") << QSize(800, 5000) << QPoint(0, 300) << QPoint(0, 4400) << QPoint(100, -300);
    QTest::newRow("of an odd width") << QSize(801, 5000) << QPoint(0, 0) << QPoint(0, 4400) << QPoint(100, 0);
    QTest::newRow("wide, at the top") << QSize(1500, 500) << QPoint(200, 0) << QPoint(500, 0) << QPoint(-200, 0);
    QTest::newRow("as large as the view") << QSize(1000, 600) << QPoint(0, 0) << QPoint(0, 0) << QPoint(0, 0);
    QTest::newRow("a pixel larger") << QSize(1001, 601) << QPoint(1, 1) << QPoint(1, 1) << QPoint(-1, -1);
    QTest::newRow("scrolled where it fits now") << QSize(800, 500) << QPoint(20, 30) << QPoint(0, 0) << QPoint(100, 0);
    QTest::newRow("as large as can be") << QSize(CanvasPlace::MaxSide, CanvasPlace::MaxSide) << QPoint(CanvasPlace::MaxSide - 1000, CanvasPlace::MaxSide - 600)
                                        << QPoint(CanvasPlace::MaxSide - 1000, CanvasPlace::MaxSide - 600)
                                        << QPoint(1000 - CanvasPlace::MaxSide, 600 - CanvasPlace::MaxSide);
}

void TestModel::canvasLiesInItsView()
{
    QFETCH(QSize, canvas);
    QFETCH(QPoint, scroll);
    const QInkDoc::CanvasPlace place{canvas, QSize(1000, 600)};
    QTEST(place.scrollMaximum(), "maximum");
    QTEST(place.origin(scroll), "origin");
}

void TestModel::viewIsWithoutScrollBarsIfTheCanvasFits()
{
    const QSize with(985, 585);
    const QSize without(1000, 600);
    using QInkDoc::CanvasPlace;
    QCOMPARE(CanvasPlace::viewFor(QSize(1000, 600), with, without), without);
    QCOMPARE(CanvasPlace::viewFor(QSize(300, 300), with, without), without);
    // One bar needed: the view of now, which the other bar goes from as its axis fits.
    QCOMPARE(CanvasPlace::viewFor(QSize(990, 700), with, without), with);
    QCOMPARE(CanvasPlace::viewFor(QSize(1001, 300), with, without), with);
}

// Writing reads pages that the window and other threads read too (ADR 0040). A stroke just drawn
// shares its points with its undo command: they were copied, and the stroke changed, to be read.
void TestModel::writingADocumentLeavesItsStrokesAlone()
{
    Stroke drawn;
    drawn.points = QPolygonF({QPointF(10, 10), QPointF(20, 25), QPointF(30, 5)});
    drawn.pressures = {0.5, 0.75, 1.0};
    drawn.color = Qt::black;
    drawn.penWidth = 1.5;
    QInkDoc::Document document;
    document.pages.edit(0).appendElement(drawn.clone());
    const QInkDoc::Document snapshot = document;
    const auto *stroke = dynamic_cast<const Stroke *>(snapshot.pages[0].elements().at(0).get());
    QVERIFY(stroke);
    const QPointF *points = stroke->points.constData();
    const qreal *pressures = stroke->pressures.constData();
    QVERIFY(!stroke->points.isDetached());

    QVERIFY(!snapshot.toQInkXml().isEmpty());
    QCOMPARE(stroke->points.constData(), points);
    QCOMPARE(stroke->pressures.constData(), pressures);
}

// The compiler keeps the rule: what a page hands out cannot be changed.
static_assert(std::is_same_v<decltype(*std::declval<const QInkDoc::Page &>().elements()[0]), const QInkDoc::Element &>);
static_assert(std::is_same_v<decltype(*std::declval<QInkDoc::Page &>().elements()[0]), const QInkDoc::Element &>);

void TestModel::lassoAnswersAsQtDoes_data()
{
    QTest::addColumn<int>("corners");
    QTest::addColumn<int>("step"); // of the grid the points are on, 0 for none
    QTest::newRow("by hand") << 400 << 0;
    QTest::newRow("on a grid") << 40 << 10; // points on edges, corners and level edges
    QTest::newRow("a triangle") << 3 << 5;
    QTest::newRow("two points") << 2 << 5;
    QTest::newRow("one point") << 1 << 5;
    QTest::newRow("none") << 0 << 0;
}

void TestModel::lassoAnswersAsQtDoes()
{
    QFETCH(int, corners);
    QFETCH(int, step);
    QRandomGenerator random(20261223);
    const auto anywhere = [&random, step](int from, int to) {
        const auto one = [&] {
            const qreal value = from + random.generateDouble() * (to - from);
            return step > 0 ? std::round(value / step) * step : value;
        };
        const qreal x = one();
        return QPointF(x, one());
    };
    int inside = 0;
    int crossing = 0;
    for (int round = 0; round < 20; ++round) {
        QPolygonF polygon;
        for (int i = 0; i < corners; ++i) {
            polygon.append(anywhere(0, 100));
        }
        if (round % 2 == 1 && corners > 2) {
            polygon.append(polygon.first()); // closed already
        }
        const QInk::Lasso lasso(polygon);
        QCOMPARE(lasso.isClockwise(), QInk::polygonIsClockwise(polygon));
        for (int i = 0; i < 300; ++i) {
            const QPointF point = anywhere(-20, 120);
            QCOMPARE(lasso.containsPoint(point), polygon.containsPoint(point, Qt::OddEvenFill));
            inside += lasso.containsPoint(point);
            const QPolygonF line({point, point + (anywhere(0, 100) - QPointF(50, 50)) / 5, anywhere(-20, 120)});
            const QPolygonF part = i % 2 == 0 ? line : QPolygonF(line.first(2));
            QCOMPARE(lasso.crossedBy(part), QInk::polygonLinesIntersect(part, polygon));
            crossing += lasso.crossedBy(part);
        }
    }
    QCOMPARE(inside > 0, corners > 2);
    QCOMPARE(crossing > 0, corners > 1);
}

namespace
{

// A selection of strokes, as a lasso makes it: its box is around them.
QInkDoc::Selection selectionOf(const QList<QPolygonF> &lines, qreal width = 2.0)
{
    QInkDoc::Selection selection;
    for (const QPolygonF &line : lines) {
        selection.appendElement(strokeOf(line, QVector<qreal>(line.size(), 1.0), Qt::black, width).clone());
    }
    selection.finalize();
    return selection;
}

// The selection as painted on a canvas of 300 by 300 at this zoom.
QImage shown(const QInkDoc::Selection &selection, qreal zoom = 1.0)
{
    QImage image(300, 300, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    selection.paint(painter, zoom);
    return image;
}

bool isInk(const QImage &image, int x, int y)
{
    return image.pixelColor(x, y).lightness() < 60;
}

}

void TestModel::selectionPictureIsOnThePagesPixels_data()
{
    QTest::addColumn<qreal>("dpr");
    QTest::newRow("100%") << 1.0;
    QTest::newRow("125%") << 1.25;
    QTest::newRow("200%") << 2.0;
    QTest::newRow("250%") << 2.5;
}

void TestModel::selectionPictureIsOnThePagesPixels()
{
    // One of its pixels for each of the display's, the page's own: what is selected looks as it did
    // on the page, not soft (F-058).
    QFETCH(qreal, dpr);
    const qreal zoom = 1.5;
    QInkDoc::Selection selection = selectionOf({QPolygonF({QPointF(20.3, 30.7), QPointF(80.1, 90.2)}), QPolygonF({QPointF(90, 20), QPointF(25, 85.5)})});
    selection.updateBuffer(zoom, dpr);

    const qreal scale = zoom * dpr;
    QImage page(qCeil(120 * scale), qCeil(120 * scale), QImage::Format_ARGB32_Premultiplied);
    page.fill(Qt::transparent);
    QPainter painter(&page);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    for (const auto &element : selection.elements()) {
        element->paint(painter, scale);
    }
    painter.end();
    const QRectF box = selection.boundingRect();
    const QRect pixels = QRectF(box.topLeft() * scale, box.size() * scale).toAlignedRect();
    QCOMPARE(selection.buffer().size(), pixels.size());
    QCOMPARE(selection.buffer(), page.copy(pixels));
}

void TestModel::selectionPictureIsBounded()
{
    // Select All on a page at 1000% on a 250% display: 14,000 by 20,000 pixels (F-058).
    QInkDoc::Selection selection = selectionOf({QPolygonF({QPointF(5, 5), QPointF(590, 5)}), QPolygonF({QPointF(5, 5), QPointF(5, 837)})});
    const auto pixels = [](const QImage &image) {
        return qint64(image.width()) * image.height();
    };
    selection.updateBuffer(10.0, 2.5);
    QVERIFY(!selection.buffer().isNull());
    const qint64 most = QInkDoc::Selection::MaxBufferPixels * 101 / 100; // each side rounded up
    QVERIFY2(pixels(selection.buffer()) <= most, qPrintable(QString::number(pixels(selection.buffer()))));
    QVERIFY(pixels(selection.buffer()) > most / 2);
    // Shown where it is, though stretched.
    const QImage image = shown(selection, 10.0);
    QVERIFY(isInk(image, 200, 50));
    QVERIFY(isInk(image, 50, 200));
    QVERIFY(!isInk(image, 200, 200));

    const QImage copied = selection.picture(20.0, Qt::white);
    QVERIFY(pixels(copied) <= most);
    QVERIFY(pixels(copied) > most / 2);
    QCOMPARE(copied.pixelColor(copied.width() / 2, copied.height() / 2), QColor(Qt::white));
}

void TestModel::selectionWithoutAPictureIsSeen()
{
    // As when there is no memory for one: its elements are not on the page while selected.
    QInkDoc::Selection selection = selectionOf({QPolygonF({QPointF(20, 20), QPointF(100, 20)}), QPolygonF({QPointF(20, 20), QPointF(20, 100)})}, 4.0);
    QVERIFY(selection.buffer().isNull());
    QVERIFY(isInk(shown(selection), 60, 20));
    QVERIFY(isInk(shown(selection, 2.0), 120, 40));
    selection.transformShown(QTransform::fromTranslate(30, 50), 0);
    QVERIFY(isInk(shown(selection), 90, 70));
    QVERIFY(!isInk(shown(selection), 60, 20));

    selection.updateBuffer(1.0, 1.0);
    QVERIFY(!selection.buffer().isNull());
    selection.dropBuffer();
    QVERIFY(isInk(shown(selection), 90, 70));
}

void TestModel::selectionMovedStaysSharp_data()
{
    QTest::addColumn<qreal>("dpr");
    QTest::newRow("100%") << 1.0;
    QTest::newRow("125%") << 1.25;
    QTest::newRow("200%") << 2.0;
}

void TestModel::selectionMovedStaysSharp()
{
    // Dragged by part of a pixel, its lines keep their pixels: not blended with those beside them,
    // nor one left out.
    QFETCH(qreal, dpr);
    QInkDoc::Selection selection = selectionOf({QPolygonF({QPointF(50, 20), QPointF(50, 100)}), QPolygonF({QPointF(20, 60), QPointF(100, 60)})}, 1.6);
    selection.updateBuffer(1.0, dpr);
    const auto across = [&selection, dpr]() {
        QImage image(qCeil(200 * dpr), qCeil(200 * dpr), QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(dpr);
        image.fill(Qt::white);
        QPainter painter(&image);
        selection.paint(painter, 1.0);
        painter.end();
        // The pixels of the line down, from side to side, without the box's own.
        QList<int> ink;
        for (int x = qRound(35 * dpr); x < qRound(80 * dpr); ++x) {
            if (const int value = image.pixelColor(x, qRound(40 * dpr)).lightness();
                value != image.pixelColor(qRound(75 * dpr), qRound(40 * dpr)).lightness()) {
                ink.append(value);
            }
        }
        return ink;
    };
    const QList<int> before = across();
    QVERIFY(!before.isEmpty());
    qreal moved = 0;
    for (const qreal by : {0.1, 0.3, 0.17, 0.4, 5.33}) {
        selection.transformShown(QTransform::fromTranslate(by, 0.3), 0);
        moved += by;
        QVERIFY2(across() == before, qPrintable(QString::number(moved)));
    }
}

void TestModel::shownTransformIsLaterDone()
{
    // A gesture's steps move the box and what is seen; the elements wait for one transform, which
    // gives what the steps would have.
    const QInkDoc::Selection start = selectionOf({QPolygonF({QPointF(20, 20), QPointF(100, 40)}), QPolygonF({QPointF(30, 90), QPointF(80, 50)})});
    const QList<QTransform> steps = {QTransform::fromTranslate(5, 7), QTransform::fromScale(1.5, 0.75), QTransform::fromTranslate(-3, 2)};
    QInkDoc::Selection atOnce = start;
    QInkDoc::Selection inSteps = start;
    for (const QTransform &step : steps) {
        atOnce.transform(step, 3);
        inSteps.transformShown(step, 3);
    }
    QCOMPARE(inSteps.pageNum(), size_t(3));
    QCOMPARE(inSteps.boundingRect(), atOnce.boundingRect());
    QCOMPARE(inSteps.elements()[0]->boundingRect(), start.elements()[0]->boundingRect());

    QInkDoc::Selection done = start;
    done.transform(inSteps.pendingTransform(), 3);
    QCOMPARE(done.boundingRect(), atOnce.boundingRect());
    for (size_t i = 0; i < 2; ++i) {
        const QRectF is = done.elements()[i]->boundingRect();
        const QRectF should = atOnce.elements()[i]->boundingRect();
        QVERIFY(QLineF(is.topLeft(), should.topLeft()).length() < 1e-9 && QLineF(is.bottomRight(), should.bottomRight()).length() < 1e-9);
    }
}

void TestModel::pictureMadeDuringAGestureShowsIt()
{
    // As when fingers zoom while the pen holds the selection: the picture is drawn again before the
    // elements are where they are seen.
    QInkDoc::Selection selection = selectionOf({QPolygonF({QPointF(20, 20), QPointF(100, 20)}), QPolygonF({QPointF(20, 20), QPointF(20, 100)})}, 4.0);
    selection.transformShown(QTransform::fromTranslate(30, 50), 0);
    selection.updateBuffer(2.0, 1.0);
    QImage image = shown(selection, 2.0);
    QVERIFY(isInk(image, 180, 140));
    QVERIFY(isInk(image, 100, 220));
    selection.transformShown(QTransform::fromTranslate(-10, 0), 0);
    image = shown(selection, 2.0);
    QVERIFY(isInk(image, 160, 140));
    QVERIFY(isInk(image, 80, 220));
    QVERIFY(!isInk(image, 100, 220));
}

void TestModel::newStrokeHasAPenWidth()
{
    // Whatever was in its memory before (F-107).
    alignas(Stroke) std::array<std::byte, sizeof(Stroke)> memory;
    memory.fill(std::byte{0x7f});
    auto *stroke = new (memory.data()) Stroke;
    const qreal width = stroke->penWidth;
    std::destroy_at(stroke);
    QCOMPARE(width, 0.0);
}

void TestModel::assignedToItselfKeepsItsElements()
{
    QInkDoc::Page page;
    page.appendElement(strokeOf(QPolygonF({QPointF(1, 2), QPointF(3, 4)}), {1.0, 1.0}, Qt::black, 2.0).clone());
    const QInkDoc::Page &same = page;
    page = same;
    QCOMPARE(page.elements().size(), size_t(1));
    QInkDoc::Selection selection = selectionOf({QPolygonF({QPointF(1, 2), QPointF(30, 40)})});
    const QInkDoc::Selection &sameSelection = selection;
    selection = sameSelection;
    QCOMPARE(selection.elements().size(), size_t(1));
}

QTEST_MAIN(TestModel)
void TestModel::copiedPageSharesItsPdf()
{
    const QInkDoc::PdfRef pdf = QInkDoc::makePdfSource(QByteArray("%PDF-1.7"), QString(), QByteArray());
    Page page;
    QVERIFY(!page.hasPdf());
    QCOMPARE(page.pdfPage(), -1);
    page.setPdf(pdf, 3);
    const Page copy(page);
    QVERIFY(copy.hasPdf());
    QCOMPARE(copy.pdf().get(), pdf.get());
    QCOMPARE(copy.pdfPage(), 3);
    Page assigned;
    assigned = page;
    QCOMPARE(assigned.pdf().get(), pdf.get());
    QCOMPARE(assigned.pdfPage(), 3);
}

void TestModel::setPdfTakesARevision()
{
    const QInkDoc::PdfRef pdf = QInkDoc::makePdfSource(QByteArray("%PDF-1.7"), QString(), QByteArray());
    Page page;
    const quint64 before = page.revision();
    page.setPdf(pdf, 0);
    QVERIFY(page.revision() != before);
    const quint64 shown = page.revision();
    page.setPdf(nullptr, -1);
    QVERIFY(!page.hasPdf());
    QVERIFY(page.revision() != shown);
}

#include "tst_model.moc"
