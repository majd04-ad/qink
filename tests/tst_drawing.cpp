// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// How strokes look, and how pages are drawn: compared with pictures of how they looked before
// they were drawn faster.

#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/pagerenderer.h"
#include "app/canvas/tools/shapegeometry.h"
#include "app/canvas/widget.h"
#include "app/panels/pagelist.h"
#include "app/panels/sidepanel.h"
#include "canvasview.h"
#include "core/editing/commands.h"
#include "core/editing/editor.h"
#include "core/model/document.h"
#include "core/model/page.h"
#include "core/model/pagebackground.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"
#include "lookcompare.h"
#include "nomemory.h"

#include <QDir>
#include <QElapsedTimer>
#include <QPainter>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QThread>
#include <QWidget>
#include <QtTest>

#include <cmath>
#include <limits>
#include <memory>

using QInkDoc::Stroke;

namespace
{

// The same numbers on every platform (the standard distributions differ between libraries).
class Numbers
{
public:
    explicit Numbers(quint64 seed)
        : m_state(seed * 6364136223846793005ULL + 1442695040888963407ULL)
    {
    }
    double next(double from, double to)
    {
        m_state = m_state * 6364136223846793005ULL + 1442695040888963407ULL;
        return from + (to - from) * static_cast<double>(m_state >> 11) / 9007199254740992.0;
    }

private:
    quint64 m_state;
};

Stroke strokeOf(QColor color, qreal width)
{
    Stroke stroke;
    stroke.color = color;
    stroke.penWidth = width;
    stroke.pattern = QInkDoc::solidLinePattern;
    return stroke;
}

// Handwriting: a smooth wandering line, points about 1.2 points apart, as a pen gives them.
Stroke hand(quint64 seed, int count, bool pressure, QColor color = Qt::black, qreal width = 2.5)
{
    Numbers numbers(seed);
    Stroke stroke = strokeOf(color, width);
    QPointF at(120, 150);
    qreal angle = numbers.next(0, 6.28);
    qreal turn = 0;
    qreal p = 0.8;
    for (int i = 0; i < count; ++i) {
        stroke.points.append(at);
        stroke.pressures.append(pressure ? p : 1.0);
        turn = 0.8 * turn + numbers.next(-0.25, 0.25);
        angle += turn;
        at += QPointF(std::cos(angle), std::sin(angle) * 0.8) * numbers.next(0.8, 1.6) * 2.0;
        p = std::clamp(p + numbers.next(-0.06, 0.06), 0.3, 1.0);
    }
    return stroke;
}

Stroke loop(QColor color, int fill)
{
    Stroke stroke = strokeOf(color, 2.0);
    for (int i = 0; i <= 80; ++i) {
        const qreal a = i * 6.2832 / 80;
        stroke.points.append(QPointF(200 + 110 * std::cos(a), 150 + 80 * std::sin(a) + 15 * std::sin(3 * a)));
        stroke.pressures.append(0.6 + 0.4 * std::sin(a * 2) * std::sin(a * 2));
    }
    stroke.fill = fill;
    return stroke;
}

Stroke strokeCase(const QString &name)
{
    if (name == u"pressure") {
        return hand(1, 70, true);
    }
    if (name == u"oneWidth") {
        return hand(2, 70, false);
    }
    if (name == u"highlighter") {
        Numbers numbers(3);
        Stroke stroke = strokeOf(QColor(255, 230, 0, 0x7f), 8.46);
        for (int i = 0; i < 100; ++i) {
            stroke.points.append(QPointF(40 + i * 3.2, 150 + numbers.next(-0.3, 0.3) + 6 * std::sin(i * 0.05)));
            stroke.pressures.append(1.0);
        }
        return stroke;
    }
    if (name == u"filled") {
        return loop(QColor(20, 60, 200), 80);
    }
    if (name == u"filledSeeThrough") {
        return loop(QColor(200, 30, 30, 150), 80);
    }
    if (name == u"dot") {
        Stroke stroke = strokeOf(Qt::black, 6.0);
        stroke.points.append(QPointF(200, 150));
        stroke.pressures.append(0.9);
        return stroke;
    }
    if (name == u"twoPoints") {
        Stroke stroke = strokeOf(Qt::darkGreen, 4.0);
        stroke.points = QPolygonF({QPointF(60, 80), QPointF(330, 230)});
        stroke.pressures = {0.5, 1.0};
        return stroke;
    }
    if (name == u"hairpin") {
        Stroke stroke = strokeOf(Qt::black, 5.0);
        stroke.points = QPolygonF({QPointF(50, 140), QPointF(200, 140), QPointF(350, 142), QPointF(200, 150), QPointF(50, 152)});
        stroke.pressures = {0.6, 0.8, 1.0, 0.8, 0.6};
        return stroke;
    }
    if (name == u"zeroPressureRun") {
        Stroke stroke = hand(4, 60, true);
        for (int i = 25; i < 32; ++i) {
            stroke.pressures[i] = 0.0;
        }
        return stroke;
    }
    if (name == u"repeatedPoints") {
        Stroke stroke = strokeOf(Qt::black, 3.0);
        for (const QPointF point : {QPointF(100, 100), QPointF(100, 100), QPointF(100, 100), QPointF(180, 160), QPointF(180, 160), QPointF(300, 120)}) {
            stroke.points.append(point);
            stroke.pressures.append(0.8);
        }
        return stroke;
    }
    if (name == u"dashed") {
        Stroke stroke = hand(5, 70, true);
        stroke.pattern = QInkDoc::dashLinePattern;
        return stroke;
    }
    if (name == u"flatEnds") {
        Stroke stroke = hand(6, 70, true);
        stroke.capStyle = Qt::FlatCap;
        return stroke;
    }
    return Stroke();
}

const QStringList caseNames{QStringLiteral("pressure"),
                            QStringLiteral("oneWidth"),
                            QStringLiteral("highlighter"),
                            QStringLiteral("filled"),
                            QStringLiteral("filledSeeThrough"),
                            QStringLiteral("dot"),
                            QStringLiteral("twoPoints"),
                            QStringLiteral("hairpin"),
                            QStringLiteral("zeroPressureRun"),
                            QStringLiteral("repeatedPoints"),
                            QStringLiteral("dashed"),
                            QStringLiteral("flatEnds")};

// A stroke drawn on white, 400 x 300 points at this scale (zoom times display scale).
QImage lookCase(const Stroke &stroke, qreal scale)
{
    QImage image(QSize(400, 300) * scale, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setRenderHints(PageRenderer::RenderHints);
    if (!stroke.points.isEmpty()) {
        stroke.paint(painter, scale);
    }
    return image;
}

// The blocks look pictures are compared in, in pixels: 2 points, about a pen's width.
int lookBlock(qreal scale)
{
    return std::max(4, qRound(2 * scale));
}

// How far apart (in 0..255) a block may be on average. The faults of wrongStrokeIsNoticed() are
// further apart than this, and what drawing strokes as one shape changed is less: at one pixel a
// point, thin handwriting is mostly soft edges, which it softens differently.
double lookLimit(const QString &name, qreal scale)
{
    if (scale > 1.0) {
        return 12.0;
    }
    const bool thin = name == u"pressure" || name == u"oneWidth" || name == u"zeroPressureRun" || name == u"hairpin" || name == u"highlighter";
    return thin ? 19.0 : 8.0;
}

const QStringList faultNames{QStringLiteral("not drawn"),
                             QStringLiteral("colour off"),
                             QStringLiteral("15% thinner"),
                             QStringLiteral("pressure ignored"),
                             QStringLiteral("end lost"),
                             QStringLiteral("more opaque"),
                             QStringLiteral("fill more opaque"),
                             QStringLiteral("round ends"),
                             QStringLiteral("moved")};

// Puts a fault into a stroke. False if it makes no difference to this one.
bool spoil(Stroke &stroke, const QString &fault)
{
    if (fault == u"not drawn") {
        stroke.points.clear();
        stroke.pressures.clear();
        return true;
    }
    if (fault == u"colour off") { // each channel by 40
        const auto off = [](int channel) {
            return channel < 128 ? channel + 40 : channel - 40;
        };
        stroke.color = QColor(off(stroke.color.red()), off(stroke.color.green()), off(stroke.color.blue()), stroke.color.alpha());
        return true;
    }
    if (fault == u"15% thinner") {
        stroke.penWidth *= 0.85;
        return true;
    }
    if (fault == u"pressure ignored") { // a dot is as wide as its pen, whatever its pressure
        const bool differs = stroke.points.size() > 1 && std::any_of(stroke.pressures.cbegin(), stroke.pressures.cend(), [](qreal pressure) {
                                 return pressure != 1.0;
                             });
        stroke.pressures.fill(1.0);
        return differs;
    }
    if (fault == u"end lost") { // the last three points, or the last of a few
        if (stroke.points.size() < 2) {
            return false;
        }
        const int lost = stroke.points.size() > 10 ? 3 : 1;
        stroke.points.remove(stroke.points.size() - lost, lost);
        stroke.pressures.remove(stroke.pressures.size() - lost, lost);
        return true;
    }
    if (fault == u"more opaque") {
        if (stroke.color.alpha() == 255) {
            return false;
        }
        stroke.color.setAlpha(stroke.color.alpha() + 40);
        return true;
    }
    if (fault == u"fill more opaque") {
        if (stroke.fill < 0) {
            return false;
        }
        stroke.fill += 40;
        return true;
    }
    if (fault == u"round ends") {
        if (stroke.capStyle != Qt::FlatCap) {
            return false;
        }
        stroke.capStyle = Qt::RoundCap;
        return true;
    }
    if (fault == u"moved") {
        stroke.points.translate(0.5, 0.5);
        return true;
    }
    return false;
}

QString referencePath(const QString &name, qreal scale)
{
    return QStringLiteral(QINK_TEST_DATA_DIR "/look/%1@%2.png").arg(name, QString::number(scale));
}

// Strokes whose round ends and joints a drawing could lose: an arrow's barbs turn back exactly on
// themselves, pressure rises and falls over points close together as the pen goes down and up, a
// long stroke is cut into pieces.
Stroke coverageCase(const QString &name, qreal &scale)
{
    scale = 1.0;
    Stroke stroke = strokeOf(Qt::black, 2.0);
    const auto even = [&stroke]() {
        stroke.pressures = QVector<qreal>(stroke.points.size(), 1.0);
    };
    if (name == QLatin1String("arrow") || name == QLatin1String("double arrow")) {
        stroke.points = shapePoints(name == QLatin1String("arrow") ? Shape::Arrow : Shape::DoubleArrow, QPointF(60, 60), QPointF(300, 220), 2.0, false);
        even();
        scale = 3.0;
    } else if (name == QLatin1String("reversal")) {
        stroke.points = {QPointF(50, 150), QPointF(300, 150), QPointF(100, 150)};
        stroke.penWidth = 20.0;
        even();
    } else if (name.startsWith(QLatin1String("pen down and up"))) {
        // Pressure rising over 12 points, 0.02 to 0.15 apart, a line, and falling again.
        const QStringList parts = name.split(QLatin1Char(' '));
        stroke.penWidth = parts.at(4).toDouble();
        scale = parts.at(5).toDouble();
        QPointF at(80, 150);
        for (int i = 0; i < 12; ++i) {
            stroke.points.append(at);
            stroke.pressures.append(0.1 + 0.9 * i / 11.0);
            at += QPointF(0.02 + 0.13 * i / 11.0, 0.01 * i);
        }
        for (int i = 0; i < 20; ++i) {
            at += QPointF(4, 0.5);
            stroke.points.append(at);
            stroke.pressures.append(1.0);
        }
        for (int i = 11; i >= 0; --i) {
            at += QPointF(0.02 + 0.13 * i / 11.0, -0.01 * i);
            stroke.points.append(at);
            stroke.pressures.append(0.1 + 0.9 * i / 11.0);
        }
    } else if (name == QLatin1String("cut at a turn")) {
        for (int i = 0; i <= 64; ++i) {
            stroke.points.append(QPointF(40 + i * 4.0, 100));
        }
        stroke.points.append(QPointF(40 + 60 * 4.0, 103)); // turns back right where it is cut
        stroke.points.append(QPointF(40, 106));
        stroke.penWidth = 6.0;
        even();
        scale = 2.0;
    } else if (name == QLatin1String("tap")) {
        Numbers numbers(187);
        QPointF at(150, 150);
        for (int i = 0; i < 30; ++i) {
            stroke.points.append(at);
            stroke.pressures.append(0.2 + 0.8 * std::sin(M_PI * i / 29.0));
            at += QPointF(numbers.next(-0.08, 0.08), numbers.next(-0.08, 0.08));
        }
        stroke.penWidth = 8.0;
        scale = 3.0;
    }
    return stroke;
}

// A stroke as it was drawn before: a line per segment, each with round ends.
void paintAsSegments(QPainter &painter, const Stroke &stroke, qreal zoom)
{
    QPen pen(stroke.color);
    pen.setCapStyle(Qt::RoundCap);
    for (qsizetype j = 1; j < stroke.points.size(); ++j) {
        pen.setWidthF(zoom * stroke.penWidth * (stroke.pressures.at(j - 1) + stroke.pressures.at(j)) / 2.0);
        painter.setPen(pen);
        painter.drawLine(zoom * stroke.points.at(j - 1), zoom * stroke.points.at(j));
    }
}

// A page of handwriting on lined paper: strokes words long, from a seed.
std::shared_ptr<const QInkDoc::Page> pageOf(int strokes, quint64 seed = 1)
{
    auto page = std::make_shared<QInkDoc::Page>();
    page->setBackground(QInkDoc::PageBackground::fromXournal(u"lined", u""));
    Numbers numbers(seed);
    for (int i = 0; i < strokes; ++i) {
        Stroke stroke = hand(seed + static_cast<quint64>(i), 30, true);
        const QPointF shift(numbers.next(-80, 400), numbers.next(-100, 650));
        for (QPointF &point : stroke.points) {
            point += shift;
        }
        page->appendElement(std::make_unique<Stroke>(stroke));
    }
    return page;
}

// A picture standing in for a PDF page's, at the page's size in pixels.
QImage pdfPicture(QSize size)
{
    QImage picture(size, QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&picture);
    QLinearGradient gradient(0, 0, size.width(), size.height());
    gradient.setColorAt(0, QColor(250, 240, 220));
    gradient.setColorAt(1, QColor(220, 230, 250));
    painter.fillRect(picture.rect(), gradient);
    return picture;
}

PageDrawRequest requestOf(std::shared_ptr<const QInkDoc::Page> page, size_t pageNum = 0, QRectF region = QRectF())
{
    PageDrawRequest request;
    request.pageNum = pageNum;
    request.page = std::move(page);
    request.settings.zoom = 1.5;
    request.settings.devicePixelRatio = 1.25;
    request.region = region;
    return request;
}

// A page of handwriting on paper of a colour of its own.
QInkDoc::Page densePage(int strokes, quint64 seed, QColor paper = Qt::white)
{
    QInkDoc::Page page = *pageOf(strokes, seed);
    page.setBackgroundColor(paper);
    return page;
}

// A canvas as the window shows it, on a document of pages.
struct Canvas {
    QAbstractScrollArea area;
    Widget *widget;

    explicit Canvas(QInkDoc::Document document)
    {
        area.resize(800, 600);
        widget = new Widget(&area);
        area.show();
        widget->setDocument(std::move(document));
    }

    const PageRenderer &pictures() const
    {
        return widget->pageRenderer();
    }
    // The pages in view, as the canvas finds them.
    std::pair<size_t, size_t> visible() const
    {
        const QInkDoc::PageLayout layout = widget->pageLayout();
        const int top = area.verticalScrollBar()->value();
        return {layout.pageAt(top), layout.pageAt(top + area.viewport()->height())};
    }
    bool sharp(size_t pageNum) const
    {
        return pictures().pictureZoom(pageNum) == widget->zoom()
            && pictures().pictureRevision(pageNum) == widget->editor().document().pages.at(pageNum).revision();
    }
    bool visibleSharp() const
    {
        const auto [first, last] = visible();
        for (size_t i = first; i <= last; ++i) {
            if (!sharp(i)) {
                return false;
            }
        }
        return true;
    }
    // The mouse, at a canvas position: drawn with as the pen is.
    void mouse(QEvent::Type type, QPointF pos)
    {
        const Qt::MouseButton changed = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(Qt::LeftButton);
        QMouseEvent event(type, onWidget(*widget, pos), widget->toGlobal(pos), changed, buttons, Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    }
    QPointF middleOfView() const
    {
        return widget->fromView(QPointF(area.viewport()->rect().center()));
    }
    void scrollTo(size_t pageNum, int below = 0)
    {
        area.verticalScrollBar()->setValue(qRound(widget->pageLayout().toCanvas(QPointF(0, 0), pageNum).y()) + below);
        widget->updateAllPageBuffers(); // as the window does when it scrolls
    }
};

// The Pages tab's list of a canvas's document, in a scroll area of its own, as the side panel
// shows it.
struct Thumbnails {
    QScrollArea area;
    PageList *list;

    explicit Thumbnails(Canvas &canvas)
    {
        area.resize(240, 600);
        area.setWidgetResizable(true);
        list = new PageList(canvas.widget->editor());
        // Told when the canvas is busy, and when it is no longer, as the main window tells it.
        list->setCanvasBusy([widget = canvas.widget] {
            return widget->busy();
        });
        for (auto signal : {&Widget::settled, &Widget::stateChanged, &Widget::zoomSettled}) {
            QObject::connect(canvas.widget, signal, list, &PanelList::canvasSettled);
        }
        area.setWidget(list);
        area.show();
    }
};

QInkDoc::Document documentOf(int pages, int strokes, bool coloured = false)
{
    QInkDoc::Document document;
    document.pages.clear();
    for (int i = 0; i < pages; ++i) {
        document.pages.push_back(densePage(strokes, static_cast<quint64>(i + 1), coloured ? QColor::fromHsv(i * 37 % 360, 60, 250) : QColor(Qt::white)));
    }
    return document;
}

} // namespace

class TestDrawing : public QObject
{
    Q_OBJECT

private slots:
    void seeThroughShapeIsDrawnOnlyWhereAsked();
    void seeThroughShapeOnAWidgetIsBounded();
    void largePagesPictureIsBounded_data();
    void largePagesPictureIsBounded();
    void strokesLookAsBefore_data();
    void strokesLookAsBefore();
    void wrongStrokeIsNoticed_data();
    void wrongStrokeIsNoticed();
    void dotIsDrawn();
    void seeThroughStrokeIsAsSeeThroughAsItsColour_data();
    void seeThroughStrokeIsAsSeeThroughAsItsColour();
    void strokeDrawsAsOneShape();
    void noInkGoesMissing_data();
    void noInkGoesMissing();
    void strokeOfNoWidthIsAHairline();
    void queueDrawsAsTheRendererDoes();
    void queueGoesOnWithoutMemory();
    void queueDrawsRegions();
    void queueDropsRequestsNoLongerWanted();
    void queueStopsAStaleJob();
    void queueNeverDrawsOnTheMainThread();
    void queueDrawsAtOnceWhenNotThreaded();
    void queueHasOneThreadOnOneCore();
    void pageComingIntoViewIsDrawnOnAThread();
    void pageWithAPictureNeverGoesBlank();
    void newPageShowsItsPaperAtOnce();
    void pagesNearTheViewAreKept();
    void keptPicturesStayWithinTheBudget();
    void staleResultIsNotShown();
    void resultForAPageMovedMeanwhileIsDropped();
    void newDocumentDropsPicturesOfTheOld();
    void closingWhileAPageIsDrawnIsQuick();
    void otherDisplayScaleDrawsAgain();
    void pictureIsLaidInWithoutACopy();
    void pictureOfAnOpaquePageNeedsNoScan();
    void handDragShowsPagesScrolledIntoView();
    void resultsHeldWhileWritingAreLaidInAtPenLift();
    void pictureWithItsPdfIsNotDrawnAgainWithout();
    void pictureOfAnotherScaleIsNotCurrent();
    void thumbnailIsDrawnOnAThread();
    void thumbnailShowsTheSelection();
    void penIsNotHeldByAThumbnail();
    void thumbnailOverAStretchedPdfPictureIsDrawnAgain();
    void pageListSettlesAtEveryWidth();
    void strokesWrittenWhileARegionIsRedrawnStay();
    void regionResultAfterAnEraseIsShownAndAskedAgain();
    void olderRegionNeverCoversANewerOne();
    void dirtyRegionsAreNotDrawnOnTheMainThread();
    void penLiftDrawsNothingOnTheMainThread();
    void erasingShowsWhileTheEraserMoves();
    void manyEraserMovesAtOnceAskForOneDrawing();
    void undoAndRedoDrawNothingOnTheMainThread();
    void shapeLineDrawsNothingOnTheMainThread();
    void regionUntouchedByAnEditElsewhereIsNotAskedAgain();
    void regionsFarApartAreNotMerged();
    void penDownAfterAZoomDoesNotWait();
    void inkTurnsSharpWithThePage();
    void zoomDuringAStrokeDoesNotWait();
    void highlighterAndShapesAfterAZoomLandWhereDrawn();
    void highlighterShowsAtOnceWhenLifted();
    void selectionLetGoStaysWhileThePenWrites();
    void erasingRightAfterAZoomTurnsThePageSharp();
    void olderResultNeverCoversInkPaintedOnThePage();
    void penOnAPlaceholderInksWhereItWrites();
    void canvasMovedToAnotherScaleDrawsAgain();
    void penMovedOntoAFarPageHoldsItsResults();
    void heldRegionIsNotDrawnAgainAtResend();
    void manyStrokesWrittenMeanwhileAreDrawnNotPainted();
    void bufferOfAnotherPageSizeIsNotPaintedOn();
    void inkStaysPutWhileDrawing_data();
    void dashedPenLooksAsItWillWhileItDraws();
    void penIsNotSlowerInALongDocument();
    void inkStaysPutWhileDrawing();
    void smallRepaintsAtAPagesEdgeMeetTheWhole();
    void inkStaysPutAsTheViewScrolls();
    void deskIsPaintedOnlyWhereThePagesWere();
    void penRepaintsAllItPaints_data();
    void penRepaintsAllItPaints();
    void shapeLineAsksForItsRegionOnce();
    void heldResultsLaidInAskForNoPageTwice();
    void regionResultAfterAPageMoveIsNotLaid();
    void wholePageResultAfterThePagesChangeIsNotLaid_data();
    void wholePageResultAfterThePagesChangeIsNotLaid();
};

void TestDrawing::strokesLookAsBefore_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<qreal>("scale");
    for (const QString &name : caseNames) {
        for (const qreal scale : {1.0, 3.125, 6.0}) {
            QTest::addRow("%s at %g", qPrintable(name), scale) << name << scale;
        }
    }
}

// Each kind of stroke looks as it did before strokes were drawn faster: averaged over any small
// block of the picture, no colour channel is further from the reference than lookLimit().
// QINK_WRITE_LOOK_REFERENCES names a folder the pictures drawn are written to, to look at them or
// to make them the references; they are compared all the same.
void TestDrawing::strokesLookAsBefore()
{
    QFETCH(QString, name);
    QFETCH(qreal, scale);
    const QImage drawn = lookCase(strokeCase(name), scale);
    const QImage reference(referencePath(name, scale));
    if (qEnvironmentVariableIsSet("QINK_WRITE_LOOK_REFERENCES")) {
        const QDir folder(qEnvironmentVariable("QINK_WRITE_LOOK_REFERENCES"));
        QVERIFY(folder.mkpath(QStringLiteral(".")));
        QVERIFY(drawn.save(folder.filePath(QFileInfo(referencePath(name, scale)).fileName())));
    }
    QVERIFY2(!reference.isNull(), qPrintable(referencePath(name, scale)));
    const double apart = largestBlockDifference(drawn, reference, lookBlock(scale));
    QVERIFY2(apart <= lookLimit(name, scale), qPrintable(QStringLiteral("%1 apart, %2 allowed").arg(apart).arg(lookLimit(name, scale))));
}

void TestDrawing::wrongStrokeIsNoticed_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<qreal>("scale");
    QTest::addColumn<QString>("fault");
    for (const QString &name : caseNames) {
        for (const qreal scale : {1.0, 3.125, 6.0}) {
            for (const QString &fault : faultNames) {
                if (Stroke stroke = strokeCase(name); spoil(stroke, fault)) {
                    QTest::addRow("%s at %g, %s", qPrintable(name), scale, qPrintable(fault)) << name << scale << fault;
                }
            }
        }
    }
}

// The comparison above tells a stroke drawn wrong from one drawn a little differently: with one
// thing wrong in it, each kind of stroke is further from its reference than is allowed.
void TestDrawing::wrongStrokeIsNoticed()
{
    QFETCH(QString, name);
    QFETCH(qreal, scale);
    QFETCH(QString, fault);
    Stroke stroke = strokeCase(name);
    QVERIFY(spoil(stroke, fault));
    const double apart = largestBlockDifference(lookCase(stroke, scale), QImage(referencePath(name, scale)), lookBlock(scale));
    QVERIFY2(apart > lookLimit(name, scale), qPrintable(QStringLiteral("%1 apart, %2 allowed").arg(apart).arg(lookLimit(name, scale))));
}

// A dot, a stroke of one point, as every pen tap becomes (Stroke::finalize), is drawn, as wide as
// its pen.
void TestDrawing::dotIsDrawn()
{
    QImage image(100, 100, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    Stroke stroke = strokeOf(Qt::black, 6.0);
    stroke.points.append(QPointF(50, 50));
    stroke.pressures.append(1.0);
    QPainter painter(&image);
    painter.setRenderHints(PageRenderer::RenderHints);
    stroke.paint(painter, 1.0);
    painter.end();
    QVERIFY2(qGray(image.pixel(50, 50)) < 16, "no ink at the middle of the dot");
    QVERIFY(qGray(image.pixel(50, 51)) < 16); // 6 wide: beside its middle is ink
    QVERIFY(qGray(image.pixel(50, 55)) > 239); // and 5 from it is paper
}

void TestDrawing::seeThroughStrokeIsAsSeeThroughAsItsColour_data()
{
    QTest::addColumn<Qt::PenCapStyle>("ends");
    QTest::newRow("round ends") << Qt::RoundCap; // the highlighter's own
    QTest::newRow("flat ends") << Qt::FlatCap; // from a Xournal++ file, drawn another way
}

// A see-through stroke of one width shows as much of the paper as its colour says: half, for an
// alpha of 0x7f.
void TestDrawing::seeThroughStrokeIsAsSeeThroughAsItsColour()
{
    QFETCH(Qt::PenCapStyle, ends);
    QImage image(200, 100, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    Stroke stroke = strokeOf(QColor(255, 230, 0, 0x7f), 10.0);
    stroke.points = QPolygonF({QPointF(20, 50), QPointF(180, 50)});
    stroke.pressures = {1.0, 1.0};
    stroke.capStyle = ends;
    QPainter painter(&image);
    painter.setRenderHints(PageRenderer::RenderHints);
    stroke.paint(painter, 1.0);
    painter.end();
    const QColor shown = image.pixelColor(100, 50);
    // Yellow has no blue: the blue left is the paper's share, 255 * (1 - 127 / 255).
    QVERIFY2(qAbs(shown.blue() - 128) <= 2, qPrintable(QStringLiteral("blue %1, 128 expected").arg(shown.blue())));
}

// A solid stroke with round ends reaches the paint engine as one shape, not a line per segment.
void TestDrawing::strokeDrawsAsOneShape()
{
    // Opaque: its outline's pieces, filled one by one; no line per segment.
    CallCounter opaque;
    QPainter painter(&opaque);
    painter.setRenderHints(PageRenderer::RenderHints);
    hand(7, 50, true).paint(painter, 3.0);
    painter.end();
    QCOMPARE(opaque.lines, 0);
    QCOMPARE(opaque.paths, 0);
    QVERIFY(opaque.polygons >= 1);

    // See-through: one path, so that no piece lies over another.
    CallCounter seeThrough;
    painter.begin(&seeThrough);
    painter.setRenderHints(PageRenderer::RenderHints);
    Stroke stroke = hand(7, 50, true);
    stroke.color.setAlpha(128);
    stroke.paint(painter, 3.0);
    painter.end();
    QCOMPARE(seeThrough.lines, 0);
    QCOMPARE(seeThrough.polygons, 0);
    QCOMPARE(seeThrough.paths, 1);
}

void TestDrawing::noInkGoesMissing_data()
{
    QTest::addColumn<QString>("name");
    for (const char *name :
         {"arrow", "double arrow", "reversal", "pen down and up 12 1", "pen down and up 5 2", "pen down and up 2.5 3.125", "cut at a turn", "tap"}) {
        QTest::newRow(name) << QString::fromLatin1(name);
    }
}

// Where a line per segment, as strokes were drawn before, inked a pixel fully, the stroke drawn now
// inks it too: no round end, joint or turn left out.
void TestDrawing::noInkGoesMissing()
{
    QFETCH(QString, name);
    qreal scale = 1.0;
    const Stroke stroke = coverageCase(name, scale);
    QImage before(QSize(400, 300) * scale, QImage::Format_ARGB32_Premultiplied);
    before.fill(Qt::white);
    QImage now = before;
    QPainter painter(&before);
    painter.setRenderHints(PageRenderer::RenderHints);
    paintAsSegments(painter, stroke, scale);
    painter.end();
    painter.begin(&now);
    painter.setRenderHints(PageRenderer::RenderHints);
    stroke.paint(painter, scale);
    painter.end();
    int missing = 0;
    for (int y = 0; y < now.height(); ++y) {
        for (int x = 0; x < now.width(); ++x) {
            missing += qGray(before.pixel(x, y)) <= 55 && qGray(now.pixel(x, y)) > 205 ? 1 : 0;
        }
    }
    QCOMPARE(missing, 0);
}

// A stroke of no width, or pressed with none, shows as the thinnest line, as it always has and as
// it does in a PDF: not invisible yet still there to select and erase.
void TestDrawing::strokeOfNoWidthIsAHairline()
{
    Stroke stroke = strokeOf(Qt::black, 2.0);
    stroke.points = {QPointF(20, 20), QPointF(120, 60), QPointF(200, 30)};
    stroke.pressures = {0.0, 0.0, 0.0};
    QImage image(QSize(240, 100), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setRenderHints(PageRenderer::RenderHints);
    stroke.paint(painter, 1.0);
    painter.end();
    QVERIFY(qGray(image.pixel(70, 40)) < 200); // halfway along the first segment
}

// A page drawn on a worker is the picture the renderer draws on the main thread: paper, lines, the
// PDF page's picture and the ink.
void TestDrawing::queueDrawsAsTheRendererDoes()
{
    PageDrawRequest request = requestOf(pageOf(300));
    request.pdf = pdfPicture(QSize(request.page->pixelWidth(1.5, 1.25), request.page->pixelHeight(1.5, 1.25)));
    PageDrawQueue queue;
    QList<PageDrawResult> results;
    connect(&queue, &PageDrawQueue::drawn, this, [&results](const PageDrawResult &result) {
        results.append(result);
    });
    queue.request({request});
    QTRY_COMPARE(results.size(), 1);
    const QImage expected = PageRenderer::draw(*request.page, request.settings, QRectF(), request.pdf);
    QCOMPARE(results.first().image.size(), QSize(request.page->pixelWidth(1.5, 1.25), request.page->pixelHeight(1.5, 1.25)));
    QCOMPARE(results.first().image, expected);
    QCOMPARE(results.first().request.pageNum, size_t(0));
}

// A page there is no memory to draw is not drawn; the pages after it are, and the queue does not
// wait for it.
void TestDrawing::queueGoesOnWithoutMemory()
{
    auto page = std::make_shared<QInkDoc::Page>();
    page->appendElement(std::make_unique<NoMemory>());
    PageDrawRequest without = requestOf(page);
    PageDrawRequest with = requestOf(pageOf(300));
    with.pageNum = 1;
    PageDrawQueue queue;
    QList<size_t> drawn;
    connect(&queue, &PageDrawQueue::drawn, this, [&drawn](const PageDrawResult &result) {
        drawn.append(result.request.pageNum);
    });
    const auto enough = qScopeGuard([] {
        NoMemory::fails = false;
    });
    NoMemory::fails = true;
    queue.request({without, with});
    QTRY_COMPARE(drawn, QList<size_t>{1});
    QTRY_VERIFY(!queue.started(without)); // reported, and let go of
    NoMemory::fails = false;
    queue.request({without});
    QTRY_COMPARE(drawn, (QList<size_t>{1, 0}));
}

// A region of a page is drawn alone, on whole device pixels, as the renderer draws it.
void TestDrawing::queueDrawsRegions()
{
    const QRectF region(100.3, 200.6, 150, 90);
    const PageDrawRequest request = requestOf(pageOf(300), 2, region);
    PageDrawQueue queue;
    QList<PageDrawResult> results;
    connect(&queue, &PageDrawQueue::drawn, this, [&results](const PageDrawResult &result) {
        results.append(result);
    });
    queue.request({request});
    QTRY_COMPARE(results.size(), 1);
    const QRect pixels = QRectF(region.topLeft() * 1.25, region.bottomRight() * 1.25).toAlignedRect();
    QCOMPARE(results.first().image.size(), pixels.size());
    QCOMPARE(results.first().image, PageRenderer::draw(*request.page, request.settings, region, QImage()));
    QCOMPARE(results.first().request.region, region);
}

// Requests no longer wanted are dropped: those waiting are never drawn.
void TestDrawing::queueDropsRequestsNoLongerWanted()
{
    PageDrawQueue queue;
    int drawn = 0;
    connect(&queue, &PageDrawQueue::drawn, this, [&drawn](const PageDrawResult &) {
        ++drawn;
    });
    std::vector<PageDrawRequest> wanted;
    for (size_t i = 0; i < 10; ++i) {
        wanted.push_back(requestOf(pageOf(3000, i), i));
    }
    queue.request(wanted);
    queue.request({});
    QCOMPARE(queue.waiting(), 0);
    QTRY_COMPARE(queue.running(), 0);
    QCoreApplication::processEvents();
    QVERIFY2(drawn <= PageDrawQueue::threadsFor(QThread::idealThreadCount()), qPrintable(QString::number(drawn)));
}

// A page being drawn that is no longer wanted stops between its elements: its picture never comes,
// and its copy of the page is let go.
void TestDrawing::queueStopsAStaleJob()
{
    PageDrawQueue queue;
    int drawn = 0;
    connect(&queue, &PageDrawQueue::drawn, this, [&drawn](const PageDrawResult &) {
        ++drawn;
    });
    PageDrawRequest request = requestOf(pageOf(40000));
    request.settings.zoom = 4.0;
    std::weak_ptr<const QInkDoc::Page> page = request.page;
    queue.request({request});
    request = PageDrawRequest();
    QTRY_COMPARE(queue.running(), 1);
    queue.request({});
    QTRY_VERIFY(page.expired());
    QCOMPARE(queue.running(), 0);
    QCoreApplication::processEvents();
    QCOMPARE(drawn, 0);
}

void TestDrawing::queueNeverDrawsOnTheMainThread()
{
    PageDrawQueue queue;
    int drawn = 0;
    connect(&queue, &PageDrawQueue::drawn, this, [&drawn](const PageDrawResult &) {
        ++drawn;
    });
    queue.request({requestOf(pageOf(200, 1), 0), requestOf(pageOf(200, 2), 1), requestOf(pageOf(200, 3), 2)});
    QTRY_COMPARE(drawn, 3);
    QCOMPARE(queue.drawnOnMainThread(), 0);
}

// Not threaded (tests that need pictures at once, the benchmark): drawn before request() returns.
void TestDrawing::queueDrawsAtOnceWhenNotThreaded()
{
    PageDrawQueue::setThreaded(false);
    PageDrawQueue queue;
    int drawn = 0;
    connect(&queue, &PageDrawQueue::drawn, this, [&drawn](const PageDrawResult &) {
        ++drawn;
    });
    queue.request({requestOf(pageOf(50))});
    PageDrawQueue::setThreaded(true);
    QCOMPARE(drawn, 1);
    QCOMPARE(queue.waiting(), 0);
}

// One core left to the main thread and the pen, and at least one worker on a machine of one core.
void TestDrawing::queueHasOneThreadOnOneCore()
{
    QCOMPARE(PageDrawQueue::threadsFor(1), 1);
    QCOMPARE(PageDrawQueue::threadsFor(2), 1);
    QCOMPARE(PageDrawQueue::threadsFor(8), 7);
}

// A page scrolled into view shows its paper at once and its ink once a worker has drawn it: the
// main thread never draws it.
void TestDrawing::pageComingIntoViewIsDrawnOnAThread()
{
    Canvas canvas(documentOf(8, 3000));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.scrollTo(5);
    const auto [first, last] = canvas.visible();
    for (size_t i = first; i <= last; ++i) {
        const QPixmap &buffer = canvas.widget->pageBuffers().at(i);
        QVERIFY(!buffer.isNull());
        QCOMPARE(buffer.width(), canvas.widget->editor().document().pages.at(i).pixelWidth(canvas.widget->zoom(), canvas.widget->devicePixelRatio()));
    }
    QTRY_VERIFY(canvas.visibleSharp());
    QCOMPARE(canvas.widget->drawQueue().drawnOnMainThread(), 0);
}

// While a zoom is drawn sharp, every page in view shows something: its old picture stretched,
// never nothing.
void TestDrawing::pageWithAPictureNeverGoesBlank()
{
    Canvas canvas(documentOf(4, 2000));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->zoomTo(canvas.widget->zoom() * 1.3);
    QElapsedTimer timer;
    timer.start();
    while (!canvas.visibleSharp() && timer.elapsed() < 20000) {
        const auto [first, last] = canvas.visible();
        for (size_t i = first; i <= last; ++i) {
            QVERIFY(!canvas.widget->pageBuffers().at(i).isNull());
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    QVERIFY(canvas.visibleSharp());
}

// A page inserted in view shows its paper at once.
void TestDrawing::newPageShowsItsPaperAtOnce()
{
    Canvas canvas(documentOf(2, 100));
    QTRY_VERIFY(canvas.visibleSharp());
    QInkDoc::Page page;
    page.setWidth(595);
    page.setHeight(842);
    page.setBackgroundColor(QColor(200, 230, 255));
    canvas.widget->editor().undoStack().push(new InsertPageCommand(&canvas.widget->editor(), 0, page));
    const QPixmap &buffer = canvas.widget->pageBuffers().at(0);
    QVERIFY(!buffer.isNull());
    QCOMPARE(buffer.toImage().pixelColor(5, 5), QColor(200, 230, 255));
}

// Pages within a screen's height of the view are drawn after it and kept; farther ones are not.
void TestDrawing::pagesNearTheViewAreKept()
{
    Canvas canvas(documentOf(10, 200));
    canvas.scrollTo(4, 100); // page 4 alone in view: 3 and 5 are each within a screen's height
    QCOMPARE(canvas.visible(), std::make_pair(size_t(4), size_t(4)));
    QTRY_VERIFY(canvas.sharp(3) && canvas.sharp(5));
    QVERIFY(canvas.widget->pageBuffers().at(9).isNull());
    QCOMPARE(canvas.pictures().pictureZoom(9), 0.0);
}

// The kept pictures beyond the view take no more than their budget.
void TestDrawing::keptPicturesStayWithinTheBudget()
{
    Canvas canvas(documentOf(10, 200));
    const QInkDoc::Page &page = canvas.widget->editor().document().pages.at(0);
    const qint64 onePage = qint64(page.pixelWidth(canvas.widget->zoom(), canvas.widget->devicePixelRatio()))
        * page.pixelHeight(canvas.widget->zoom(), canvas.widget->devicePixelRatio()) * 4;
    canvas.widget->pageRenderer().setKeptBudget(onePage + onePage / 2);
    canvas.scrollTo(4);
    const auto [first, last] = canvas.visible();
    QTRY_VERIFY(canvas.visibleSharp());
    QTest::qWait(200);
    int kept = 0;
    for (size_t i = 0; i < 10; ++i) {
        if ((i < first || i > last) && !canvas.widget->pageBuffers().at(i).isNull()) {
            ++kept;
        }
    }
    QCOMPARE(kept, 1);
}

// Two zooms back to back: what was drawn for the first never shows.
void TestDrawing::staleResultIsNotShown()
{
    Canvas canvas(documentOf(4, 3000));
    QTRY_VERIFY(canvas.visibleSharp());
    const qreal start = canvas.widget->zoom();
    canvas.widget->zoomTo(start * 1.5);
    canvas.widget->zoomTo(start * 0.8);
    QElapsedTimer timer;
    timer.start();
    while (!canvas.visibleSharp() && timer.elapsed() < 20000) {
        for (size_t i = 0; i < 4; ++i) {
            QVERIFY(canvas.pictures().pictureZoom(i) != start * 1.5);
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    QVERIFY(canvas.visibleSharp());
}

// A page moved while pages are drawn: each page shows its own picture, not that of the page that
// was at its place.
void TestDrawing::resultForAPageMovedMeanwhileIsDropped()
{
    Canvas canvas(documentOf(3, 3000, true));
    canvas.widget->editor().undoStack().push(new MovePageCommand(&canvas.widget->editor(), 0, 1));
    QTRY_VERIFY(canvas.sharp(0) && canvas.sharp(1));
    QTest::qWait(300);
    for (size_t i = 0; i < 2; ++i) {
        QCOMPARE(canvas.widget->pageBuffers().at(i).toImage().pixelColor(2, 2).rgba(), canvas.widget->editor().document().pages.at(i).backgroundColor().rgba());
    }
}

// Another document opened while pages of the first are drawn: they never show.
void TestDrawing::newDocumentDropsPicturesOfTheOld()
{
    Canvas canvas(documentOf(3, 3000, true));
    QInkDoc::Document other = documentOf(3, 10);
    for (size_t i = 0; i < 3; ++i) {
        other.pages.edit(i).setBackgroundColor(QColor(10, 20, 30));
    }
    canvas.widget->setDocument(std::move(other));
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 1500) {
        const QPixmap &buffer = canvas.widget->pageBuffers().at(0);
        if (!buffer.isNull()) {
            QCOMPARE(buffer.toImage().pixelColor(2, 2), QColor(10, 20, 30));
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    QVERIFY(canvas.visibleSharp());
}

// Closing a window while dense pages are drawn does not wait for them.
void TestDrawing::closingWhileAPageIsDrawnIsQuick()
{
    auto canvas = std::make_unique<Canvas>(documentOf(4, 40000));
    canvas->widget->zoomTo(3.0);
    QTRY_VERIFY(canvas->widget->drawQueue().running() > 0);
    const int drawn = PageDrawQueue::drawnToTheEnd();
    canvas.reset();
    QCOMPARE(PageDrawQueue::drawnToTheEnd(), drawn); // stopped part way
}

// Pages asked for at another display scale (the window moved to another screen) are drawn again,
// and what was drawn at the old one is not laid in.
void TestDrawing::otherDisplayScaleDrawsAgain()
{
    QInkDoc::Document document = documentOf(2, 3000);
    PageRenderer renderer(document);
    PageDrawQueue queue;
    renderer.setQueue(&queue);
    connect(&queue, &PageDrawQueue::drawn, this, [&renderer](const PageDrawResult &result) {
        renderer.take(result);
    });
    renderer.requestPages({1.0, 1.0}, 0, 1, 0, 1);
    renderer.requestPages({1.0, 2.0}, 0, 1, 0, 1);
    QTRY_VERIFY(renderer.pictureZoom(0) == 1.0 && renderer.pictureZoom(1) == 1.0 && renderer.buffers().at(1).devicePixelRatio() == 2.0);
    QCOMPARE(renderer.buffers().at(0).width(), document.pages.at(0).pixelWidth(1.0, 2.0));
    QCOMPARE(renderer.buffers().at(0).devicePixelRatio(), 2.0);
}

// A picture drawn becomes the page's buffer as it is: copying it would take the GUI thread some
// milliseconds a page, and freeing the copy makes glibc keep later large blocks on the heap,
// where they must be cleared (see PageRenderer::emptyOverlay).
void TestDrawing::pictureIsLaidInWithoutACopy()
{
    QInkDoc::Document document = documentOf(1, 50);
    PageRenderer renderer(document);
    PageDrawQueue queue;
    renderer.setQueue(&queue);
    const uchar *drawn = nullptr;
    connect(&queue, &PageDrawQueue::drawn, this, [&renderer, &drawn](PageDrawResult &result) {
        drawn = result.image.constBits();
        renderer.take(std::move(result));
    });
    renderer.requestPages({1.0, 1.0}, 0, 0, 0, 0);
    QTRY_VERIFY(renderer.pictureZoom(0) == 1.0);
    QVERIFY(drawn != nullptr);
    QCOMPARE(renderer.buffers().at(0).toImage().constBits(), drawn);
}

// A page's picture is drawn in an opaque format when its paper is opaque: of one that may have
// alpha, QPixmap first reads every pixel to find whether it has, some milliseconds on the GUI
// thread for a large page. Paper that is see-through keeps its alpha.
void TestDrawing::pictureOfAnOpaquePageNeedsNoScan()
{
    QInkDoc::Page page = densePage(20, 1, QColor(Qt::white));
    QVERIFY(!PageRenderer::draw(page, {1.0, 1.0}, QRectF(), QImage()).hasAlphaChannel());
    page.setBackgroundColor(QColor(255, 255, 255, 128));
    QVERIFY(PageRenderer::draw(page, {1.0, 1.0}, QRectF(), QImage()).hasAlphaChannel());
}

// Scrolling with the hand tool, the pages coming into view are laid in as they are drawn: the hand
// paints nothing on them, so nothing is held back until it lets go.
void TestDrawing::handDragShowsPagesScrolledIntoView()
{
    Canvas canvas(documentOf(8, 3000));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->setCurrentTool(Tool::HAND);
    const QPointF at = canvas.middleOfView();
    canvas.mouse(QEvent::MouseButtonPress, at);
    canvas.mouse(QEvent::MouseMove, at - QPointF(0, 5));
    canvas.scrollTo(5, 100);
    QTRY_VERIFY(canvas.visibleSharp()); // the mouse still down
    canvas.mouse(QEvent::MouseButtonRelease, at - QPointF(0, 5));
}

// Pages drawn while the pen writes wait, and are laid in once it is up: none is lost.
void TestDrawing::resultsHeldWhileWritingAreLaidInAtPenLift()
{
    Canvas canvas(documentOf(3, 2000));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->setCurrentTool(Tool::PEN);
    const QPointF at = canvas.middleOfView();
    canvas.mouse(QEvent::MouseButtonPress, at);
    canvas.mouse(QEvent::MouseMove, at + QPointF(10, 0));
    canvas.widget->updateAllPageBuffers(true); // every page asked for again, as after a change of colour
    QTRY_COMPARE(canvas.widget->drawQueue().waiting() + canvas.widget->drawQueue().running(), 0);
    QCoreApplication::processEvents();
    QVERIFY(!canvas.visibleSharp()); // held
    canvas.mouse(QEvent::MouseButtonRelease, at + QPointF(10, 0));
    QTRY_VERIFY(canvas.visibleSharp());
}

// A page's picture with its PDF page is not drawn again without it, as when the PDF pictures are
// not there yet in a new window: it would show without its PDF until they come.
void TestDrawing::pictureWithItsPdfIsNotDrawnAgainWithout()
{
    PageDrawQueue::setThreaded(false);
    QInkDoc::Document document = documentOf(1, 10);
    auto source = std::make_shared<QInkDoc::PdfSource>();
    source->entryName = QStringLiteral("pdfs/test.pdf");
    document.pages.edit(0).setPdf(source, 0);
    PageRenderer renderer(document);
    PageDrawQueue queue;
    renderer.setQueue(&queue);
    const PageRenderer::Settings settings{1.0, 1.0};
    renderer.requestPages(settings, 0, 0, 0, 0); // drawn, but not laid in: nothing takes it
    QImage pdf(document.pages.at(0).pixelWidth(1.0), document.pages.at(0).pixelHeight(1.0), QImage::Format_RGB32);
    pdf.fill(Qt::gray);
    PageDrawRequest request;
    request.page = document.pages.share(0);
    request.settings = settings;
    request.pdf = pdf;
    QVERIFY(renderer.take(PageDrawResult{request, PageRenderer::draw(*request.page, settings, QRectF(), pdf)}));
    int asked = 0;
    connect(&queue, &PageDrawQueue::drawn, this, [&asked](const PageDrawResult &) {
        ++asked;
    });
    renderer.requestPages(settings, 0, 0, 0, 0);
    PageDrawQueue::setThreaded(true);
    QCOMPARE(asked, 0);
}

// A picture of another display scale is not current: the pen is not put down on it.
void TestDrawing::pictureOfAnotherScaleIsNotCurrent()
{
    QInkDoc::Document document = documentOf(1, 10);
    PageRenderer renderer(document);
    renderer.requestPages({1.0, 1.0}, 0, 0, 0, 0); // without a queue: drawn at once
    QVERIFY(renderer.current(0, {1.0, 1.0}));
    QVERIFY(!renderer.current(0, {1.0, 2.0}));
    QVERIFY(!renderer.current(0, {2.0, 1.0}));
}

namespace
{
// A straight stroke from a to b, in page points.
std::unique_ptr<Stroke> lineOf(QPointF a, QPointF b, QColor color, qreal width = 4.0)
{
    auto stroke = std::make_unique<Stroke>(strokeOf(color, width));
    stroke->points = {a, b};
    stroke->pressures = {1.0, 1.0};
    stroke->finalize();
    return stroke;
}

// A renderer over a page of a few strokes, its queue drawing at once; its results taken, or kept
// to be delivered by the test.
struct Regions {
    QInkDoc::Document document = documentOf(1, 20);
    PageRenderer renderer{document};
    PageDrawQueue queue;
    const PageRenderer::Settings settings{2.0, 1.0};
    bool taking = true;
    std::vector<PageDrawResult> kept;

    Regions()
    {
        PageDrawQueue::setThreaded(false);
        renderer.setQueue(&queue);
        QObject::connect(&queue, &PageDrawQueue::drawn, &queue, [this](PageDrawResult &result) {
            if (taking) {
                renderer.take(std::move(result));
            } else {
                kept.push_back(result);
            }
        });
        renderer.requestPages(settings, 0, 0, 0, 0);
        taking = false;
    }
    ~Regions()
    {
        PageDrawQueue::setThreaded(true);
    }
    QInkDoc::Page &page()
    {
        return document.pages.edit(0);
    }
    // The colour of the picture at a page position.
    QColor at(QPointF pagePos) const
    {
        return renderer.buffers().at(0).toImage().pixelColor((pagePos * settings.zoom).toPoint());
    }
    // The result kept last of those of the page as it is now.
    PageDrawResult current() const
    {
        for (auto it = kept.rbegin(); it != kept.rend(); ++it) {
            if (it->request.page->revision() == document.pages.at(0).revision()) {
                return *it;
            }
        }
        return {};
    }
};
}

// Strokes written while a region is redrawn are painted over its result when it comes: none of
// them goes missing from the picture.
void TestDrawing::strokesWrittenWhileARegionIsRedrawnStay()
{
    Regions regions;
    regions.page().appendElement(lineOf({50, 300}, {400, 300}, Qt::black));
    regions.renderer.renderDirty(regions.settings);
    QCOMPARE(regions.kept.size(), size_t(1));
    const PageDrawResult asked = regions.kept.back();
    regions.page().appendElement(lineOf({100, 280}, {100, 320}, Qt::red));
    regions.page().appendElement(lineOf({200, 280}, {200, 320}, Qt::blue));
    QVERIFY(regions.renderer.take(asked));
    QCOMPARE(regions.at({100, 300}).rgb(), QColor(Qt::red).rgb());
    QCOMPARE(regions.at({200, 300}).rgb(), QColor(Qt::blue).rgb());
    QCOMPARE(regions.at({300, 300}).rgb(), QColor(Qt::black).rgb());
}

// A region's result out of date by an erase is laid in all the same, being closer to the page
// than the picture, and the region is asked for again.
void TestDrawing::regionResultAfterAnEraseIsShownAndAskedAgain()
{
    Regions regions;
    regions.page().appendElement(lineOf({50, 300}, {400, 300}, Qt::black));
    regions.renderer.renderDirty(regions.settings);
    QCOMPARE(regions.kept.size(), size_t(1));
    const PageDrawResult asked = regions.kept.back();
    QVERIFY(regions.at({300, 300}).rgb() != QColor(Qt::black).rgb()); // not drawn on the main thread
    regions.page().removeElementAt(regions.page().elements().size() - 1); // erased again
    regions.renderer.renderDirty(regions.settings);
    regions.kept.clear();
    QVERIFY(regions.renderer.take(asked));
    QCOMPARE(regions.at({300, 300}).rgb(), QColor(Qt::black).rgb());
    QCOMPARE(regions.kept.size(), size_t(1));
    QCOMPARE(regions.kept.back().request.page->revision(), regions.document.pages.at(0).revision());
}

// Results for one area arriving out of order: an older one out of date never covers a newer one.
void TestDrawing::olderRegionNeverCoversANewerOne()
{
    Regions regions;
    regions.page().appendElement(lineOf({50, 300}, {400, 300}, Qt::black));
    regions.renderer.renderDirty(regions.settings);
    QCOMPARE(regions.kept.size(), size_t(1));
    const PageDrawResult older = regions.kept.back();
    regions.page().removeElementAt(0);
    regions.page().appendElement(lineOf({50, 300}, {400, 300}, Qt::red));
    regions.renderer.renderDirty(regions.settings);
    const PageDrawResult newer = regions.current();
    QVERIFY(newer.request.page);
    QVERIFY(newer.request.sequence > older.request.sequence);
    QVERIFY(regions.renderer.take(newer));
    QCOMPARE(regions.at({300, 300}).rgb(), QColor(Qt::red).rgb());
    QVERIFY(!regions.renderer.take(older));
    QCOMPARE(regions.at({300, 300}).rgb(), QColor(Qt::red).rgb());
}

// An edit's region is drawn on a worker thread: the picture shows it once the result comes.
void TestDrawing::dirtyRegionsAreNotDrawnOnTheMainThread()
{
    QInkDoc::Document document = documentOf(1, 2000);
    PageRenderer renderer(document);
    PageDrawQueue queue;
    renderer.setQueue(&queue);
    connect(&queue, &PageDrawQueue::drawn, this, [&renderer](PageDrawResult &result) {
        renderer.take(std::move(result));
    });
    const PageRenderer::Settings settings{1.0, 1.0};
    renderer.requestPages(settings, 0, 0, 0, 0);
    QTRY_VERIFY(renderer.current(0, settings));
    document.pages.edit(0).appendElement(lineOf({20, 820}, {500, 820}, Qt::red, 6.0));
    renderer.renderDirty(settings);
    QVERIFY(renderer.buffers().at(0).toImage().pixelColor(300, 820).rgb() != QColor(Qt::red).rgb());
    QTRY_COMPARE(renderer.buffers().at(0).toImage().pixelColor(300, 820).rgb(), QColor(Qt::red).rgb());
    QCOMPARE(queue.drawnOnMainThread(), 0);
}

namespace
{
// A document of one page with these strokes on blank paper, and many more far below them.
QInkDoc::Document documentWith(std::vector<std::unique_ptr<Stroke>> strokes, int dense = 3000)
{
    QInkDoc::Document document;
    document.pages.clear();
    QInkDoc::Page page;
    const auto far = pageOf(dense);
    for (const auto &element : far->elements()) {
        auto moved = element->clone();
        moved->transform(QTransform::fromTranslate(0, 600)); // in the page's lower part
        page.appendElement(std::move(moved));
    }
    for (auto &stroke : strokes) {
        page.appendElement(std::move(stroke));
    }
    document.pages.push_back(page);
    return document;
}

bool reddish(QColor colour)
{
    return colour.red() > 200 && colour.green() < 140 && colour.blue() < 140;
}

QColor colourAt(Canvas &canvas, QPointF pagePos)
{
    // At the buffer's own scale, which is another zoom's while a picture is stretched.
    const QPixmap &buffer = canvas.widget->pageBuffers().at(0);
    const qreal scale = buffer.width() / canvas.widget->editor().document().pages.at(0).width();
    return buffer.toImage().pixelColor((pagePos * scale).toPoint());
}

// The pen dragged through page positions on page 0, as the canvas lays it out now.
void drag(Canvas &canvas, QPointF from, QPointF to, int steps = 40)
{
    for (int i = 1; i <= steps; ++i) {
        canvas.mouse(QEvent::MouseMove, canvas.widget->pageLayout().toCanvas(from + (to - from) * (qreal(i) / steps), 0));
    }
}
}

// The pen lifted after a long stroke on a dense page: nothing is drawn on the main thread, and the
// stroke shows all along, as the pen drew it and then as drawn again.
void TestDrawing::penLiftDrawsNothingOnTheMainThread()
{
    Canvas canvas(documentWith({}));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->setCurrentTool(Tool::PEN);
    canvas.widget->setPenColor(Qt::red);
    const QInkDoc::PageLayout layout = canvas.widget->pageLayout();
    const int draws = canvas.widget->pageRenderer().mainThreadDraws();
    canvas.mouse(QEvent::MouseButtonPress, layout.toCanvas({60, 100}, 0));
    for (int x = 62; x <= 500; x += 2) {
        canvas.mouse(QEvent::MouseMove, layout.toCanvas({qreal(x), 100 + 30 * std::sin(x / 20.0)}, 0));
    }
    canvas.mouse(QEvent::MouseButtonRelease, layout.toCanvas({500, 100 + 30 * std::sin(25.0)}, 0));
    QCOMPARE(canvas.widget->pageRenderer().mainThreadDraws(), draws);
    const QPointF onStroke(200, 100 + 30 * std::sin(10.0));
    QElapsedTimer timer;
    timer.start();
    do {
        QVERIFY(reddish(colourAt(canvas, onStroke)));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    } while ((canvas.widget->drawQueue().waiting() + canvas.widget->drawQueue().running() > 0 || !canvas.visibleSharp()) && timer.elapsed() < 10000);
    QVERIFY(canvas.visibleSharp());
    QVERIFY(reddish(colourAt(canvas, onStroke)));
    QCOMPARE(canvas.widget->pageRenderer().mainThreadDraws(), draws);
}

// The stroke eraser moved across five strokes: each is gone from the picture within two results
// of its erasing, the eraser still down.
void TestDrawing::erasingShowsWhileTheEraserMoves()
{
    std::vector<std::unique_ptr<Stroke>> strokes;
    for (int i = 0; i < 5; ++i) {
        strokes.push_back(lineOf({100.0 + 60 * i, 80}, {100.0 + 60 * i, 200}, Qt::blue, 6.0));
    }
    Canvas canvas(documentWith(std::move(strokes)));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->setCurrentTool(Tool::STROKE_ERASER);
    int results = 0;
    connect(&canvas.widget->drawQueue(), &PageDrawQueue::drawn, this, [&results](const PageDrawResult &) {
        ++results;
    });
    const QInkDoc::PageLayout layout = canvas.widget->pageLayout();
    const int draws = canvas.widget->pageRenderer().mainThreadDraws();
    canvas.mouse(QEvent::MouseButtonPress, layout.toCanvas({70, 140}, 0));
    for (int i = 0; i < 5; ++i) {
        const QPointF stroke(100.0 + 60 * i, 140);
        QCOMPARE(colourAt(canvas, stroke).rgb(), QColor(Qt::blue).rgb());
        const int before = results;
        canvas.mouse(QEvent::MouseMove, layout.toCanvas(stroke + QPointF(0, 30), 0)); // onto it, below where it is looked at
        QTRY_VERIFY(colourAt(canvas, stroke).rgb() != QColor(Qt::blue).rgb() || results - before > 2);
        QVERIFY2(results - before <= 2, qPrintable(QString("stroke %1 shown erased after %2 results").arg(i).arg(results - before)));
    }
    canvas.mouse(QEvent::MouseButtonRelease, layout.toCanvas({420, 140}, 0));
    QCOMPARE(canvas.widget->pageRenderer().mainThreadDraws(), draws);
}

// Each drawing asked for holds the page as it was until its result is taken: moves that come all at
// once, as when QInk falls behind the pen, must not each leave a copy of the page behind.
void TestDrawing::manyEraserMovesAtOnceAskForOneDrawing()
{
    std::vector<std::unique_ptr<Stroke>> strokes;
    for (int i = 0; i < 60; ++i) {
        strokes.push_back(lineOf({100.0 + 5 * i, 80}, {100.0 + 5 * i, 200}, Qt::blue, 2.0));
    }
    Canvas canvas(documentWith(std::move(strokes)));
    QTRY_VERIFY(canvas.visibleSharp());
    QTRY_COMPARE(canvas.widget->drawQueue().unfinished(), 0);
    canvas.widget->setCurrentTool(Tool::ERASER);
    const QInkDoc::PageLayout layout = canvas.widget->pageLayout();
    const quint64 sequence = canvas.widget->drawQueue().nextSequence();
    canvas.mouse(QEvent::MouseButtonPress, layout.toCanvas({90, 140}, 0));
    for (int i = 0; i < 60; ++i) {
        canvas.mouse(QEvent::MouseMove, layout.toCanvas({100.0 + 5 * i, 140}, 0));
    }
    // The events were handled one after another, with no return to the event loop.
    QVERIFY2(canvas.widget->drawQueue().unfinished() <= 1, qPrintable(QString::number(canvas.widget->drawQueue().unfinished())));
    QVERIFY(canvas.widget->drawQueue().nextSequence() - sequence <= 1);

    // The eraser still down, all of it shows.
    for (const int i : {0, 30, 59}) {
        QTRY_VERIFY(colourAt(canvas, {100.0 + 5 * i, 140}).rgb() == colourAt(canvas, {60, 140}).rgb());
        QVERIFY(colourAt(canvas, {100.0 + 5 * i, 100}).rgb() != colourAt(canvas, {60, 100}).rgb());
    }
    canvas.mouse(QEvent::MouseButtonRelease, layout.toCanvas({395, 140}, 0));
    QTRY_COMPARE(canvas.widget->drawQueue().unfinished(), 0);
}

void TestDrawing::undoAndRedoDrawNothingOnTheMainThread()
{
    std::vector<std::unique_ptr<Stroke>> strokes;
    strokes.push_back(lineOf({100, 140}, {400, 140}, Qt::blue, 6.0));
    Canvas canvas(documentWith({}));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->editor().undoStack().push(new AddElementCommand(&canvas.widget->editor(), 0, std::move(strokes.front())));
    canvas.widget->updateAllPageBuffers();
    QTRY_COMPARE(colourAt(canvas, {250, 140}).rgb(), QColor(Qt::blue).rgb());
    const int draws = canvas.widget->pageRenderer().mainThreadDraws();
    canvas.widget->undo();
    QTRY_VERIFY(colourAt(canvas, {250, 140}).rgb() != QColor(Qt::blue).rgb());
    canvas.widget->redo();
    QTRY_COMPARE(colourAt(canvas, {250, 140}).rgb(), QColor(Qt::blue).rgb());
    QCOMPARE(canvas.widget->pageRenderer().mainThreadDraws(), draws);
}

void TestDrawing::shapeLineDrawsNothingOnTheMainThread()
{
    Canvas canvas(documentWith({}));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->setCurrentTool(Tool::LINE);
    canvas.widget->setPenColor(Qt::red);
    const QInkDoc::PageLayout layout = canvas.widget->pageLayout();
    const int draws = canvas.widget->pageRenderer().mainThreadDraws();
    canvas.mouse(QEvent::MouseButtonPress, layout.toCanvas({100, 150}, 0));
    canvas.mouse(QEvent::MouseMove, layout.toCanvas({300, 150}, 0));
    canvas.mouse(QEvent::MouseMove, layout.toCanvas({450, 150}, 0));
    canvas.mouse(QEvent::MouseButtonRelease, layout.toCanvas({450, 150}, 0));
    QVERIFY(reddish(colourAt(canvas, {300, 150}))); // shown at once
    QCOMPARE(canvas.widget->pageRenderer().mainThreadDraws(), draws);
}

// A region's result out of date only by an edit elsewhere on the page is as the page is over its
// area: laid in, and not drawn again.
void TestDrawing::regionUntouchedByAnEditElsewhereIsNotAskedAgain()
{
    Regions regions;
    regions.page().appendElement(lineOf({50, 100}, {400, 100}, Qt::black));
    regions.renderer.renderDirty(regions.settings);
    QCOMPARE(regions.kept.size(), size_t(1));
    const PageDrawResult asked = regions.kept.back();
    regions.page().appendElement(lineOf({50, 700}, {80, 700}, Qt::red));
    regions.page().removeElementAt(regions.page().elements().size() - 1); // erased, far below
    regions.renderer.renderDirty(regions.settings);
    regions.kept.clear();
    QVERIFY(regions.renderer.take(asked));
    QCOMPARE(regions.at({300, 100}).rgb(), QColor(Qt::black).rgb());
    // Re-sent, the requests hold the erase's region, if still waiting, but not this one again.
    regions.renderer.requestPages(regions.settings, 0, 0, 0, 0);
    for (const PageDrawResult &result : regions.kept) {
        QVERIFY(!result.request.region.intersects(asked.request.region));
    }
}

// Regions near each other are asked for as one; far apart, as two: one spanning both would draw
// all between them.
void TestDrawing::regionsFarApartAreNotMerged()
{
    QVERIFY(PageRenderer::mergeable(QRectF(0, 0, 100, 40), QRectF(0, 30, 100, 40)));
    QVERIFY(PageRenderer::mergeable(QRectF(0, 0, 100, 40), QRectF(10, 10, 20, 20))); // inside
    QVERIFY(!PageRenderer::mergeable(QRectF(0, 0, 40, 10), QRectF(500, 800, 40, 10)));
    QVERIFY(!PageRenderer::mergeable(QRectF(0, 0, 600, 40), QRectF(0, 400, 40, 40)));
}

// The pen put down right after a zoom, its page still the old picture stretched: it writes at once,
// on that picture, nothing drawn on the main thread.
void TestDrawing::penDownAfterAZoomDoesNotWait()
{
    Canvas canvas(documentWith({}));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->setCurrentTool(Tool::PEN);
    canvas.widget->setPenColor(Qt::red);
    const int draws = canvas.widget->pageRenderer().mainThreadDraws();
    canvas.widget->zoomTo(canvas.widget->zoom() * 1.3);
    canvas.mouse(QEvent::MouseButtonPress, canvas.widget->pageLayout().toCanvas({100, 150}, 0));
    drag(canvas, {100, 150}, {300, 150});
    QCOMPARE(canvas.widget->pageRenderer().mainThreadDraws(), draws);
    QVERIFY(canvas.widget->pageRenderer().pictureZoom(0) != canvas.widget->zoom()); // still stretched
    QVERIFY(reddish(colourAt(canvas, {200, 150})));
    canvas.mouse(QEvent::MouseButtonRelease, canvas.widget->pageLayout().toCanvas({300, 150}, 0));
}

// Once the pen is up, the page turns sharp with the stroke in it, where it was written.
void TestDrawing::inkTurnsSharpWithThePage()
{
    Canvas canvas(documentWith({}));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->setCurrentTool(Tool::PEN);
    canvas.widget->setPenColor(Qt::red);
    canvas.widget->zoomTo(canvas.widget->zoom() * 1.3);
    canvas.mouse(QEvent::MouseButtonPress, canvas.widget->pageLayout().toCanvas({100, 150}, 0));
    drag(canvas, {100, 150}, {300, 150});
    canvas.mouse(QEvent::MouseButtonRelease, canvas.widget->pageLayout().toCanvas({300, 150}, 0));
    QTRY_VERIFY(canvas.visibleSharp());
    QCOMPARE(canvas.widget->pageRenderer().pictureZoom(0), canvas.widget->zoom());
    QVERIFY(reddish(colourAt(canvas, {200, 150})));
}

// A zoom while the pen writes: it writes on, nothing drawn on the main thread, and both parts of
// the stroke are in the sharp page after.
void TestDrawing::zoomDuringAStrokeDoesNotWait()
{
    Canvas canvas(documentWith({}));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->setCurrentTool(Tool::PEN);
    canvas.widget->setPenColor(Qt::red);
    const int draws = canvas.widget->pageRenderer().mainThreadDraws();
    canvas.mouse(QEvent::MouseButtonPress, canvas.widget->pageLayout().toCanvas({100, 150}, 0));
    drag(canvas, {100, 150}, {250, 150});
    canvas.widget->zoomTo(canvas.widget->zoom() * 1.3);
    drag(canvas, {250, 150}, {450, 150});
    QCOMPARE(canvas.widget->pageRenderer().mainThreadDraws(), draws);
    QVERIFY(reddish(colourAt(canvas, {380, 150}))); // on the picture shown meanwhile
    canvas.mouse(QEvent::MouseButtonRelease, canvas.widget->pageLayout().toCanvas({450, 150}, 0));
    QTRY_VERIFY(canvas.visibleSharp());
    QVERIFY(reddish(colourAt(canvas, {150, 150})));
    QVERIFY(reddish(colourAt(canvas, {380, 150})));
    QCOMPARE(canvas.widget->pageRenderer().mainThreadDraws(), draws);
}

// The highlighter and a shape drawn right after a zoom, on the stretched picture: what lands in
// the document is where the pen went on the page.
void TestDrawing::highlighterAndShapesAfterAZoomLandWhereDrawn()
{
    for (const Tool tool : {Tool::HIGHLIGHTER, Tool::RECT}) {
        Canvas canvas(documentWith({}));
        QTRY_VERIFY(canvas.visibleSharp());
        canvas.widget->setCurrentTool(tool);
        const int draws = canvas.widget->pageRenderer().mainThreadDraws();
        canvas.widget->zoomTo(canvas.widget->zoom() * 1.3);
        canvas.mouse(QEvent::MouseButtonPress, canvas.widget->pageLayout().toCanvas({100, 100}, 0));
        drag(canvas, {100, 100}, {300, 200});
        canvas.mouse(QEvent::MouseButtonRelease, canvas.widget->pageLayout().toCanvas({300, 200}, 0));
        QCOMPARE(canvas.widget->pageRenderer().mainThreadDraws(), draws);
        const auto elements = canvas.widget->editor().document().pages.at(0).elements();
        const auto *stroke = dynamic_cast<const Stroke *>(elements.back().get());
        QVERIFY(stroke);
        const QRectF box = stroke->points.boundingRect();
        QVERIFY2(std::abs(box.left() - 100) < 2 && std::abs(box.top() - 100) < 2 && std::abs(box.right() - 300) < 2 && std::abs(box.bottom() - 200) < 2,
                 qPrintable(QString("drawn from %1,%2 to %3,%4").arg(box.left()).arg(box.top()).arg(box.right()).arg(box.bottom())));
        QTRY_VERIFY(canvas.visibleSharp());
    }
}

// The highlighter lifted: its stroke is on the page at once, before its region is drawn again.
void TestDrawing::highlighterShowsAtOnceWhenLifted()
{
    Canvas canvas(documentWith({}));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->setCurrentTool(Tool::HIGHLIGHTER);
    const QColor paper = colourAt(canvas, {200, 150});
    canvas.mouse(QEvent::MouseButtonPress, canvas.widget->pageLayout().toCanvas({100, 150}, 0));
    drag(canvas, {100, 150}, {300, 150});
    canvas.mouse(QEvent::MouseButtonRelease, canvas.widget->pageLayout().toCanvas({300, 150}, 0));
    QVERIFY(colourAt(canvas, {200, 150}).rgb() != paper.rgb());
}

// Strokes let go of as the selection, as the pen goes down elsewhere, show while it writes: they
// are painted onto the page at once, not when their region comes after the pen is up.
void TestDrawing::selectionLetGoStaysWhileThePenWrites()
{
    std::vector<std::unique_ptr<Stroke>> strokes;
    strokes.push_back(lineOf({100, 150}, {300, 150}, Qt::red, 8.0));
    Canvas canvas(documentWith(std::move(strokes), 0));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->selectAll();
    QCOMPARE(canvas.widget->currentState(), Widget::State::SELECTED);
    QTRY_VERIFY(canvas.visibleSharp() && !reddish(colourAt(canvas, {200, 150}))); // off the page while selected
    canvas.widget->setCurrentTool(Tool::PEN);
    const QInkDoc::PageLayout layout = canvas.widget->pageLayout();
    canvas.mouse(QEvent::MouseButtonPress, layout.toCanvas({100, 400}, 0));
    drag(canvas, {100, 400}, {300, 400});
    QVERIFY(reddish(colourAt(canvas, {200, 150})));
    QTRY_COMPARE(canvas.widget->drawQueue().waiting() + canvas.widget->drawQueue().running(), 0);
    QCoreApplication::processEvents();
    QVERIFY(reddish(colourAt(canvas, {200, 150})));
    canvas.mouse(QEvent::MouseButtonRelease, layout.toCanvas({300, 400}, 0));
    QTRY_VERIFY(canvas.visibleSharp());
    QVERIFY(reddish(colourAt(canvas, {200, 150})));
}

// Erasing at once after a zoom, a stroke at each move: the page still turns sharp while the
// eraser goes on, its draw not begun again at every erase.
void TestDrawing::erasingRightAfterAZoomTurnsThePageSharp()
{
    std::vector<std::unique_ptr<Stroke>> strokes;
    for (int i = 0; i < 300; ++i) {
        strokes.push_back(lineOf({60.0 + i, 80}, {60.0 + i, 200}, Qt::blue, 0.5));
    }
    Canvas canvas(documentWith(std::move(strokes), 20000));
    QElapsedTimer drawing;
    drawing.start();
    QTRY_VERIFY_WITH_TIMEOUT(canvas.visibleSharp(), 30000);
    // Moves come several times while the page is drawn once, and go on for many times as long, on a
    // machine of any speed.
    const int interval = std::max(4, static_cast<int>(drawing.elapsed() / 20));
    canvas.widget->setCurrentTool(Tool::STROKE_ERASER);
    canvas.widget->zoomTo(canvas.widget->zoom() * 1.3);
    const QInkDoc::PageLayout layout = canvas.widget->pageLayout();
    canvas.mouse(QEvent::MouseButtonPress, layout.toCanvas({55, 140}, 0));
    bool sharpened = false;
    for (int i = 0; i < 300 && !sharpened; ++i) {
        canvas.mouse(QEvent::MouseMove, layout.toCanvas({60.0 + i, 140}, 0));
        QTest::qWait(interval);
        sharpened = canvas.widget->pageRenderer().pictureZoom(0) == canvas.widget->zoom();
    }
    canvas.mouse(QEvent::MouseButtonRelease, layout.toCanvas({370, 140}, 0));
    QVERIFY(sharpened);
}

// Ink painted straight onto a picture is newer than any result asked for before it: an older
// result over its area, out of date by more than strokes written, is not laid over it.
void TestDrawing::olderResultNeverCoversInkPaintedOnThePage()
{
    Regions regions;
    regions.page().appendElement(lineOf({50, 700}, {100, 700}, Qt::black)); // to erase, far away
    regions.renderer.renderDirty(regions.settings);
    regions.kept.clear();
    regions.page().appendElement(lineOf({50, 300}, {400, 300}, Qt::black));
    regions.renderer.renderDirty(regions.settings);
    const PageDrawResult older = regions.kept.back(); // the line's region, asked last
    QVERIFY(older.request.region.contains(QPointF(200, 300) * regions.settings.zoom));
    regions.page().removeElementAt(regions.page().elements().size() - 2); // erased: appends not known
    regions.renderer.renderDirty(regions.settings);
    auto red = lineOf({200, 280}, {200, 320}, Qt::red);
    regions.renderer.paintStroke(0, *red); // as the pen paints it
    regions.page().appendElement(std::move(red));
    regions.renderer.renderDirty(regions.settings);
    regions.renderer.take(older);
    QCOMPARE(regions.at({200, 300}).rgb(), QColor(Qt::red).rgb());
}

// The pen put down beside the pages and moved onto one far from where it went down: the results
// for the page it writes on wait until it is up, as they would wipe its ink.
// The pen writing on a page whose picture has not come yet, on the plain page shown meanwhile, inks
// where it writes, at any display scale.
void TestDrawing::penOnAPlaceholderInksWhereItWrites()
{
    Canvas canvas(documentOf(1, 20));
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->setCurrentTool(Tool::PEN);
    canvas.widget->setPenColor(Qt::red);
    canvas.widget->setPenWidth(4.0);
    canvas.widget->setDocument(documentOf(1, 0));
    // From here on no event is handled, so the new page's picture cannot come.
    QVERIFY(!canvas.sharp(0));
    const QInkDoc::PageLayout layout = canvas.widget->pageLayout();
    canvas.mouse(QEvent::MouseButtonPress, layout.toCanvas({100, 200}, 0));
    for (int x = 110; x <= 300; x += 10) {
        canvas.mouse(QEvent::MouseMove, layout.toCanvas({qreal(x), 200}, 0));
    }
    QVERIFY(!canvas.sharp(0));
    const QPixmap &buffer = canvas.widget->pageBuffers().at(0);
    QVERIFY(!buffer.isNull());
    const qreal scale = buffer.width() / canvas.widget->editor().document().pages.at(0).width();
    const QColor ink = buffer.toImage().pixelColor(static_cast<int>(200 * scale), static_cast<int>(200 * scale));
    canvas.mouse(QEvent::MouseButtonRelease, layout.toCanvas({300, 200}, 0));
    QVERIFY2(reddish(ink), qPrintable(ink.name()));
}

// Moved to a screen of another scale, the canvas asks for its pages again.
void TestDrawing::canvasMovedToAnotherScaleDrawsAgain()
{
    Canvas canvas(documentOf(1, 20));
    QTRY_VERIFY(canvas.visibleSharp());
    // A change nobody told the canvas of stands for the other scale, which the platform cannot give
    // it here: only asking for the pages again shows it.
    canvas.widget->editor().document().pages.edit(0).appendElement(lineOf({50, 300}, {400, 300}, Qt::red));
    QTest::qWait(100);
    QVERIFY(!canvas.visibleSharp());
    QEvent change(QEvent::DevicePixelRatioChange);
    QApplication::sendEvent(canvas.widget, &change);
    QTRY_VERIFY(canvas.visibleSharp());
}

void TestDrawing::penMovedOntoAFarPageHoldsItsResults()
{
    QInkDoc::Document document = documentOf(5, 0);
    for (size_t i = 0; i < 5; ++i) {
        document.pages.edit(i).setHeight(100);
    }
    Canvas canvas(std::move(document));
    canvas.widget->zoomTo(1.0);
    QTRY_VERIFY(canvas.visibleSharp());
    QCOMPARE(canvas.visible().second, size_t(4));
    canvas.widget->setCurrentTool(Tool::PEN);
    canvas.widget->setPenColor(Qt::red);
    const QInkDoc::PageLayout layout = canvas.widget->pageLayout();
    // Put down between two pages, it draws nothing until it reaches one.
    const QPointF between = layout.toCanvas({100, 100}, 0) + QPointF(0, QInkDoc::PageLayout::PageGap / 2.0);
    canvas.mouse(QEvent::MouseButtonPress, between);
    canvas.mouse(QEvent::MouseMove, between - QPointF(110, 0)); // out beside the pages, meeting none
    canvas.mouse(QEvent::MouseMove, layout.toCanvas({-10, 50}, 3));
    for (int x = 20; x <= 300; x += 10) {
        canvas.mouse(QEvent::MouseMove, layout.toCanvas({qreal(x), 50}, 3));
    }
    const auto onPage3 = [&canvas] {
        const QPixmap &buffer = canvas.widget->pageBuffers().at(3);
        const qreal scale = buffer.width() / canvas.widget->editor().document().pages.at(3).width();
        // The pixel the line's middle lies in: rounded, it can be the softened edge beside it.
        return buffer.toImage().pixelColor(static_cast<int>(150 * scale), static_cast<int>(50 * scale));
    };
    QVERIFY(reddish(onPage3()));
    canvas.widget->updateAllPageBuffers(true); // every page asked for again
    QTRY_COMPARE(canvas.widget->drawQueue().waiting() + canvas.widget->drawQueue().running(), 0);
    QCoreApplication::processEvents();
    QVERIFY(reddish(onPage3()));
    canvas.mouse(QEvent::MouseButtonRelease, layout.toCanvas({300, 50}, 3));
}

// A region's result held while the pen writes is not drawn again when the requests are sent again
// meanwhile.
void TestDrawing::heldRegionIsNotDrawnAgainAtResend()
{
    Canvas canvas(documentWith({}));
    QTRY_VERIFY(canvas.visibleSharp());
    std::vector<QRectF> regions;
    connect(&canvas.widget->drawQueue(), &PageDrawQueue::drawn, this, [&regions](const PageDrawResult &result) {
        if (!result.request.region.isEmpty()) {
            regions.push_back(result.request.region);
        }
    });
    canvas.widget->setCurrentTool(Tool::PEN);
    const QInkDoc::PageLayout layout = canvas.widget->pageLayout();
    canvas.mouse(QEvent::MouseButtonPress, layout.toCanvas({100, 150}, 0));
    drag(canvas, {100, 150}, {300, 150});
    PageRenderer &renderer = canvas.widget->pageRenderer();
    const PageRenderer::Settings settings{canvas.widget->zoom(), canvas.widget->devicePixelRatioF()};
    renderer.requestRegion(0, QRectF(40, 40, 30, 30), settings);
    QTRY_COMPARE(regions.size(), size_t(1));
    canvas.widget->updateAllPageBuffers(); // the requests sent again, as at a scroll
    QTest::qWait(100);
    QCOMPARE(regions.size(), size_t(1));
    canvas.mouse(QEvent::MouseButtonRelease, layout.toCanvas({300, 150}, 0));
}

// Strokes appended by the hundred while a region is drawn (a paste) are not painted on the main
// thread over its result: the region is asked for again.
void TestDrawing::manyStrokesWrittenMeanwhileAreDrawnNotPainted()
{
    Regions regions;
    regions.page().appendElement(lineOf({50, 300}, {400, 300}, Qt::black));
    regions.renderer.renderDirty(regions.settings);
    const PageDrawResult asked = regions.kept.back();
    for (int i = 0; i < 300; ++i) {
        regions.page().appendElement(lineOf({200, 280}, {200, 320}, Qt::red));
    }
    regions.renderer.renderDirty(regions.settings); // as every edit is told
    regions.kept.clear();
    regions.renderer.take(asked);
    QVERIFY(regions.at({200, 300}).rgb() != QColor(Qt::red).rgb());
    QVERIFY(!regions.kept.empty()); // asked for again
    QCOMPARE(regions.kept.back().request.page->revision(), regions.document.pages.at(0).revision());
}

// A page's buffer of its size before a change is not painted on: a stroke would land elsewhere
// than written, the buffer being stretched to the page's new size.
void TestDrawing::bufferOfAnotherPageSizeIsNotPaintedOn()
{
    Regions regions;
    QVERIFY(regions.renderer.bufferZoom(0) > 0.0);
    regions.page().setHeight(regions.page().height() / 2);
    regions.renderer.pageChangedWhole(0);
    QCOMPARE(regions.renderer.bufferZoom(0), 0.0);
}

// A straight line, painted at once, has its region drawn again once, not twice.
namespace
{

// One page of short, thin strokes all over: a pixel off, each of them shows it.
QInkDoc::Document pageOfThinStrokes()
{
    QInkDoc::Document document;
    QInkDoc::Page &page = document.pages.edit(0);
    for (int s = 0; s < 600; ++s) {
        Stroke stroke;
        stroke.penWidth = 0.42;
        stroke.color = Qt::darkBlue;
        for (int i = 0; i < 30; ++i) {
            stroke.points.append(QPointF(20 + (s % 40) * 13.7 + i * 0.4, 20 + (s / 40) * 9.3 + 3 * std::sin(i * 0.5)));
            stroke.pressures.append(1.0);
        }
        page.appendElement(stroke.clone());
    }
    return document;
}

// What the screen shows of the canvas, as its repaints left it: not grab(), which paints it anew.
QImage onScreen(Canvas &canvas)
{
    QCoreApplication::processEvents();
    return QGuiApplication::primaryScreen()->grabWindow(canvas.area.winId()).toImage().convertToFormat(QImage::Format_RGB32);
}

int apart(QRgb a, QRgb b)
{
    return std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))});
}

// Pixels of a and b more than limit apart, of those where c and d, if given, are the same.
int screenApart(const QImage &a, const QImage &b, int limit, const QImage &c = {}, const QImage &d = {})
{
    int count = 0;
    for (int y = 0; y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x) {
            count += apart(a.pixel(x, y), b.pixel(x, y)) > limit && (c.isNull() || c.pixel(x, y) == d.pixel(x, y)) ? 1 : 0;
        }
    }
    return count;
}

}

void TestDrawing::penIsNotSlowerInALongDocument()
{
    // A pen move and the repaint under it: the pages out of view cost next to nothing. With 3,000
    // pages it took 20 ms, longer than the screen shows a frame.
    QInkDoc::Document document;
    document.pages.clear();
    for (int i = 0; i < 3000; ++i) {
        document.pages.push_back(QInkDoc::Page());
    }
    Canvas canvas(std::move(document));
    canvas.widget->zoomTo(1.0);
    canvas.scrollTo(1500);
    QTRY_VERIFY(canvas.visibleSharp());
    QCoreApplication::processEvents();
    const QPointF from = canvas.middleOfView();
    canvas.mouse(QEvent::MouseButtonPress, from);
    qint64 best = std::numeric_limits<qint64>::max();
    for (int i = 1; i <= 30; ++i) {
        QElapsedTimer timer;
        timer.start();
        const QPointF pos = from + QPointF(5 * i, 2 * i);
        canvas.mouse(QEvent::MouseMove, pos);
        canvas.widget->repaint(QRect(pos.toPoint() - QPoint(20, 20), QSize(41, 41)));
        best = std::min(best, timer.nsecsElapsed());
    }
    canvas.mouse(QEvent::MouseButtonRelease, from + QPointF(150, 60));
    QVERIFY2(best < 5000000, qPrintable(QStringLiteral("%1 ms").arg(best / 1e6)));
}

void TestDrawing::dashedPenLooksAsItWillWhileItDraws()
{
    // The dashes run on from one move of the pen to the next, as they do in the finished stroke,
    // and start afresh with the next stroke. Nor does lifting the pen show them otherwise for a
    // moment, darker at their edges, until the page is drawn again.
    Canvas canvas((QInkDoc::Document()));
    canvas.widget->zoomTo(1.0);
    canvas.widget->setPenPattern(QInkDoc::dashLinePattern);
    canvas.widget->setPenWidth(3.0);
    QTRY_VERIFY(canvas.visibleSharp());
    for (const int y : {100, 200}) {
        canvas.mouse(QEvent::MouseButtonPress, QPointF(100, y));
        for (int i = 1; i <= 40; ++i) {
            canvas.mouse(QEvent::MouseMove, QPointF(100 + 7 * i, y));
        }
        const QImage during = onScreen(canvas);
        const quint64 sequence = canvas.widget->drawQueue().nextSequence();
        canvas.mouse(QEvent::MouseButtonRelease, QPointF(380, y));
        QCOMPARE(screenApart(during, onScreen(canvas), 48), 0);
        // The same once the page is drawn again, with the whole stroke.
        QTRY_VERIFY(canvas.widget->drawQueue().nextSequence() > sequence);
        QTRY_COMPARE(canvas.widget->drawQueue().unfinished(), 0);
        QCOMPARE(screenApart(during, onScreen(canvas), 48), 0);
    }
}

void TestDrawing::inkStaysPutWhileDrawing_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<qreal>("zoom");
    QTest::addColumn<int>("movesAPaint"); // several give the paint event several rectangles
    QTest::newRow("pen") << Tool::PEN << 1.7 << 1;
    QTest::newRow("pen, zoom 1") << Tool::PEN << 1.0 << 1;
    QTest::newRow("pen, 3 moves a paint") << Tool::PEN << 1.7 << 3;
    QTest::newRow("highlighter") << Tool::HIGHLIGHTER << 1.7 << 1;
    QTest::newRow("line") << Tool::LINE << 1.7 << 1;
    QTest::newRow("rectangle") << Tool::RECT << 1.7 << 1;
    QTest::newRow("ellipse") << Tool::ELLIPSE << 1.7 << 1;
    QTest::newRow("lasso") << Tool::SELECT << 1.7 << 1;
}

void TestDrawing::inkStaysPutWhileDrawing()
{
    // What is on the page stays on its pixels in the small areas repainted under the pen, at every
    // display scale: at 125 % and the like it jumped by one.
    QFETCH(Tool, tool);
    QFETCH(qreal, zoom);
    QFETCH(int, movesAPaint);
    Canvas canvas(pageOfThinStrokes());
    canvas.widget->zoomTo(zoom);
    canvas.widget->setCurrentTool(tool);
    canvas.widget->setPenWidth(1.41);
    // An odd way from the window's corner: between two pixels at 125 %, 150 % and 175 %.
    canvas.area.horizontalScrollBar()->setValue(57);
    canvas.area.verticalScrollBar()->setValue(87);
    const QPoint corner = canvas.area.viewport()->mapToParent(canvas.widget->canvasRect().topLeft());
    canvas.area.horizontalScrollBar()->setValue(57 + (corner.x() % 2 == 0 ? 1 : 0));
    canvas.area.verticalScrollBar()->setValue(87 + (corner.y() % 2 == 0 ? 1 : 0));
    canvas.widget->updateAllPageBuffers();
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->update();
    const QImage before = onScreen(canvas);
    const QPointF middle = canvas.middleOfView();
    const auto at = [&](int i) {
        return middle + QPointF(200 * std::sin(0.13 * i), 150 * std::sin(0.09 * i + 0.5));
    };
    canvas.mouse(QEvent::MouseButtonPress, at(0));
    for (int i = 1; i <= 60; ++i) {
        canvas.mouse(QEvent::MouseMove, at(i));
        if (i % movesAPaint == 0) {
            QCoreApplication::processEvents();
        }
    }
    const QImage during = onScreen(canvas);
    canvas.widget->update();
    const QImage duringWhole = onScreen(canvas);
    // Where nothing was drawn, the screen shows what it did. Faint differences are the edge of
    // what is drawn.
    QCOMPARE(screenApart(during, before, 48, duringWhole, before), 0);
    QCOMPARE(screenApart(during, duringWhole, 0), 0);
    canvas.mouse(QEvent::MouseButtonRelease, at(60));
}

// A small part painted by itself, across a page's edge with its shadow and the desk beside it, is
// what painting the whole view shows there: nothing jumps by a pixel and no seam stays.
void TestDrawing::smallRepaintsAtAPagesEdgeMeetTheWhole()
{
    Canvas canvas(documentOf(3, 40));
    canvas.widget->zoomTo(0.7);
    QTRY_VERIFY(canvas.visibleSharp());
    const QInkDoc::PageLayout layout = canvas.widget->pageLayout();
    const qreal width = canvas.widget->editor().document().pages.at(0).width();
    const qreal height = canvas.widget->editor().document().pages.at(0).height();
    for (const int scrolled : {331, 332, 333}) {
        canvas.area.verticalScrollBar()->setValue(scrolled);
        canvas.widget->update();
        const QImage whole = onScreen(canvas);
        for (const QPointF corner : {layout.toCanvas({0, height}, 0), layout.toCanvas({width, height}, 0), layout.toCanvas({width, 0}, 1)}) {
            const QPoint at = canvas.widget->toView(corner).toPoint();
            QVERIFY(canvas.widget->rect().contains(at));
            for (int step = -12; step <= 12; step += 3) {
                canvas.widget->update(QRect(at + QPoint(step, step / 2), QSize(7, 5)));
                QCoreApplication::processEvents();
            }
        }
        QCOMPARE(screenApart(onScreen(canvas), whole, 0), 0);
    }
}

namespace
{

// What of a widget is painted.
class PaintedRegion : public QObject
{
public:
    explicit PaintedRegion(QWidget *widget)
    {
        widget->installEventFilter(this);
    }
    QRegion region;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Paint) {
            region += static_cast<QPaintEvent *>(event)->region();
        }
        return QObject::eventFilter(watched, event);
    }
};

}

// Beside narrow pages most of the view is the plain desk: scrolling and zooming paint the pages and
// their shadows, where they were and where they are, and leave the rest. Nothing stays behind.
void TestDrawing::deskIsPaintedOnlyWhereThePagesWere()
{
    Canvas canvas(documentOf(4, 30));
    Widget &widget = *canvas.widget;
    widget.zoomTo(0.4);
    QTRY_VERIFY(canvas.visibleSharp());
    widget.update();
    onScreen(canvas);
    const QPoint farOnTheDesk(20, 300);
    QVERIFY(widget.canvasRect().left() > 100);

    PaintedRegion painted(&widget);
    const auto shownAsWhole = [&] {
        const QImage shown = onScreen(canvas);
        const QRegion region = std::exchange(painted.region, QRegion());
        widget.update();
        const bool same = screenApart(shown, onScreen(canvas), 0) == 0;
        painted.region = QRegion();
        return std::pair(same, region);
    };
    for (const int scrolled : {40, 41, 300, 0}) {
        canvas.area.verticalScrollBar()->setValue(scrolled);
        const auto [same, region] = shownAsWhole();
        QVERIFY(same);
        QVERIFY(region.contains(widget.rect().center()));
        QVERIFY(!region.contains(farOnTheDesk));
    }
    // Smaller, larger, and wider than the view, by steps.
    for (int i = 0; i < 12; ++i) {
        i < 3 || i > 8 ? widget.zoomOut() : widget.zoomIn();
        const auto [same, region] = shownAsWhole();
        QVERIFY(same);
        QVERIFY(region.contains(widget.rect().center()));
        QVERIFY(i > 3 || !region.contains(farOnTheDesk));
    }
}

void TestDrawing::inkStaysPutAsTheViewScrolls()
{
    // The view scrolls what it shows, and paints only what comes in: the same as painted whole.
    Canvas canvas(pageOfThinStrokes());
    canvas.widget->zoomTo(1.7);
    canvas.widget->updateAllPageBuffers();
    QTRY_VERIFY(canvas.visibleSharp());
    for (const int step : {1, 2, 3, 5, 8, 13}) {
        canvas.area.verticalScrollBar()->setValue(canvas.area.verticalScrollBar()->value() + step);
        canvas.area.horizontalScrollBar()->setValue(canvas.area.horizontalScrollBar()->value() + step);
        const QImage scrolled = onScreen(canvas);
        canvas.widget->update();
        QCOMPARE(screenApart(scrolled, onScreen(canvas), 0), 0);
    }
}

void TestDrawing::penRepaintsAllItPaints_data()
{
    QTest::addColumn<qreal>("zoom");
    QTest::addColumn<qreal>("width");
    QTest::addColumn<qreal>("pressure");
    QTest::newRow("very thick pen, zoomed in, pressed hard") << 5.0 << 5.67 << 1.0;
    QTest::newRow("off the page and back") << 1.0 << 1.41 << 0.5;
    QTest::newRow("thin pen") << 2.0 << 0.42 << 0.3;
}

void TestDrawing::penRepaintsAllItPaints()
{
    // The areas repainted under the pen hold all of the ink it paints there, and of the part of a
    // stroke painted again as the pen leaves the page.
    QFETCH(qreal, zoom);
    QFETCH(qreal, width);
    QFETCH(qreal, pressure);
    Canvas canvas((QInkDoc::Document()));
    canvas.widget->zoomTo(zoom);
    canvas.widget->setPenWidth(width);
    canvas.widget->updateAllPageBuffers();
    QTRY_VERIFY(canvas.visibleSharp());
    canvas.widget->update();
    QCoreApplication::processEvents();
    static const QPointingDevice pen(QStringLiteral("test pen"),
                                     2001,
                                     QInputDevice::DeviceType::Stylus,
                                     QPointingDevice::PointerType::Pen,
                                     QInputDevice::Capability::Position | QInputDevice::Capability::Pressure,
                                     1,
                                     3);
    const auto tablet = [&](QEvent::Type type, QPointF pos) {
        const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        QTabletEvent
            event(type, &pen, onWidget(*canvas.widget, pos), canvas.widget->toGlobal(pos), pressure, 0, 0, 0, 0, 0, Qt::NoModifier, changed, Qt::LeftButton);
        QApplication::sendEvent(canvas.widget, &event);
    };
    // At zoom 1 the page's right edge is within reach.
    const QPointF middle = zoom > 1.0 ? canvas.middleOfView() : canvas.widget->pageLayout().toCanvas({500, 250}, 0);
    const auto at = [&](int i) {
        return middle + QPointF(250 * std::sin(0.13 * i), 180 * std::sin(0.09 * i + 0.5));
    };
    tablet(QEvent::TabletPress, at(0));
    for (int i = 1; i <= 60; ++i) {
        tablet(QEvent::TabletMove, at(i));
        QCoreApplication::processEvents();
    }
    const QImage during = onScreen(canvas);
    canvas.widget->update();
    QCOMPARE(screenApart(during, onScreen(canvas), 0), 0);
    tablet(QEvent::TabletRelease, at(60));
}

void TestDrawing::shapeLineAsksForItsRegionOnce()
{
    Canvas canvas(documentWith({}));
    QTRY_VERIFY(canvas.visibleSharp());
    std::vector<QRectF> regions;
    connect(&canvas.widget->drawQueue(), &PageDrawQueue::drawn, this, [&regions](const PageDrawResult &result) {
        if (!result.request.region.isEmpty()) {
            regions.push_back(result.request.region);
        }
    });
    canvas.widget->setCurrentTool(Tool::LINE);
    const QInkDoc::PageLayout layout = canvas.widget->pageLayout();
    canvas.mouse(QEvent::MouseButtonPress, layout.toCanvas({100, 150}, 0));
    canvas.mouse(QEvent::MouseMove, layout.toCanvas({450, 150}, 0));
    canvas.mouse(QEvent::MouseButtonRelease, layout.toCanvas({450, 150}, 0));
    QTRY_VERIFY(canvas.visibleSharp() && canvas.widget->drawQueue().waiting() + canvas.widget->drawQueue().running() == 0);
    QTest::qWait(50);
    QCOMPARE(regions.size(), size_t(1));
}

// Results held while the pen wrote, laid in at once when it is up: one asked for again on the way
// asks for no page whose result is still to be laid in.
void TestDrawing::heldResultsLaidInAskForNoPageTwice()
{
    QInkDoc::Document document = documentOf(3, 20);
    PageRenderer renderer(document);
    PageDrawQueue queue;
    PageDrawQueue::setThreaded(false);
    renderer.setQueue(&queue);
    bool holding = true;
    renderer.setHold([&holding](size_t) {
        return holding;
    });
    std::vector<PageDrawResult> asked;
    QObject::connect(&queue, &PageDrawQueue::drawn, &queue, [&](PageDrawResult &result) {
        if (holding) {
            renderer.take(std::move(result));
        } else {
            asked.push_back(result);
        }
    });
    const PageRenderer::Settings settings{1.0, 1.0};
    renderer.requestPages(settings, 0, 2, 0, 2); // all three held
    document.pages.edit(0).removeElementAt(0); // page 0's result out of date by an erase
    holding = false;
    renderer.releaseHeld();
    PageDrawQueue::setThreaded(true);
    QCOMPARE(asked.size(), size_t(1));
    QCOMPARE(asked.front().request.pageNum, size_t(0));
}

// A region's result asked for before a page was moved is not laid in: its page number is
// another page's now.
void TestDrawing::regionResultAfterAPageMoveIsNotLaid()
{
    Regions regions;
    regions.page().appendElement(lineOf({50, 300}, {400, 300}, Qt::red));
    regions.renderer.renderDirty(regions.settings);
    const PageDrawResult asked = regions.kept.back();
    regions.document.pages.insert(0, QInkDoc::Page());
    regions.renderer.insertPage(0);
    QVERIFY(!regions.renderer.take(asked));
}

void TestDrawing::wholePageResultAfterThePagesChangeIsNotLaid_data()
{
    QTest::addColumn<QString>("change");
    for (const char *change : {"inserted", "removed", "moved"}) {
        QTest::newRow(change) << QString::fromLatin1(change);
    }
}

// A whole page's picture asked for before a page was inserted, removed or moved is not laid in as
// that of the page now at its number. The buffer's size does not refuse it, as it does a region's:
// only that the pages have changed since does.
void TestDrawing::wholePageResultAfterThePagesChangeIsNotLaid()
{
    QFETCH(QString, change);
    Regions regions;
    auto &pages = regions.document.pages;
    if (change != u"inserted") {
        pages.insert(1, QInkDoc::Page()); // empty, after the one drawn
        regions.renderer.insertPage(1);
    }
    regions.page().appendElement(lineOf({50, 300}, {400, 300}, Qt::red, 30));
    regions.kept.clear();
    regions.renderer.forgetPictures();
    regions.renderer.requestPages(regions.settings, 0, 0, 0, 0);
    const auto whole = std::find_if(regions.kept.crbegin(), regions.kept.crend(), [](const PageDrawResult &result) {
        return result.request.region.isEmpty() && result.request.pageNum == 0;
    });
    QVERIFY(whole != regions.kept.crend());
    const PageDrawResult old = *whole;
    if (change == u"inserted") {
        pages.insert(0, QInkDoc::Page());
        regions.renderer.insertPage(0);
    } else if (change == u"removed") {
        pages.erase(0);
        regions.renderer.removePage(0);
    } else {
        pages.move(0, 1);
        regions.renderer.movePage(0, 1);
    }
    QVERIFY(pages.at(0).elements().empty()); // now at its number
    QVERIFY(!regions.renderer.take(old));
    const QImage shown = regions.renderer.buffers().at(0).toImage();
    QVERIFY(shown.isNull() || !reddish(shown.pixelColor((QPointF(200, 300) * regions.settings.zoom).toPoint())));
}

// A thumbnail is drawn by the list's queue, on a worker thread: never on the GUI thread.
void TestDrawing::thumbnailIsDrawnOnAThread()
{
    Canvas canvas(documentOf(1, 3000));
    Thumbnails thumbnails(canvas);
    QSignalSpy drawn(&thumbnails.list->drawQueue(), &PageDrawQueue::drawn);
    QTRY_VERIFY(thumbnails.list->isThumbnailCurrent(0));
    QVERIFY(drawn.count() >= 1);
    QCOMPARE(thumbnails.list->drawQueue().drawnOnMainThread(), 0);
}

// The selection shown is drawn on its page's thumbnail, as the page's still.
void TestDrawing::thumbnailShowsTheSelection()
{
    Canvas canvas(documentOf(1, 0));
    Thumbnails thumbnails(canvas);
    QTRY_VERIFY(thumbnails.list->isThumbnailCurrent(0));
    QInkDoc::Selection selection;
    selection.appendElement(lineOf({100, 100}, {500, 700}, Qt::red, 30));
    canvas.widget->editor().paste(selection, 0, QPointF());
    QVERIFY(canvas.widget->editor().isSelectionShown());
    QTRY_VERIFY(thumbnails.list->isThumbnailCurrent(0));
    const QImage image = thumbnails.list->thumbnail(0).toImage();
    const qreal scale = image.width() / canvas.widget->editor().document().pages.at(0).width();
    QVERIFY(reddish(image.pixelColor((QPointF(300, 400) * scale).toPoint())));
}

// The pen put down while a dense page's thumbnail is drawn goes down at once, and the draw is
// stopped: it holds a copy of the page, which the stroke would then copy whole at pen lift. The
// thumbnail is drawn once the pen is up.
void TestDrawing::penIsNotHeldByAThumbnail()
{
    Canvas canvas(documentOf(1, 40000));
    QTRY_VERIFY_WITH_TIMEOUT(canvas.visibleSharp(), 60000);
    Thumbnails thumbnails(canvas);
    QTRY_COMPARE(thumbnails.list->drawQueue().running(), 1);
    const QInkDoc::Element *first = canvas.widget->editor().document().pages.at(0).elements().front().get();
    QSignalSpy drawn(&thumbnails.list->drawQueue(), &PageDrawQueue::drawn);
    canvas.widget->setCurrentTool(Tool::PEN);
    canvas.mouse(QEvent::MouseButtonPress, canvas.middleOfView());
    QVERIFY(canvas.widget->penGestureUnderway());
    QTRY_COMPARE(thumbnails.list->drawQueue().unfinished(), 0); // the stopped draw reported, its page let go
    QCOMPARE(drawn.count(), 0); // stopped, not drawn to the end
    canvas.mouse(QEvent::MouseMove, canvas.middleOfView() + QPointF(30, 0));
    canvas.mouse(QEvent::MouseButtonRelease, canvas.middleOfView() + QPointF(30, 0));
    QCOMPARE(canvas.widget->editor().document().pages.at(0).elements().front().get(), first); // not copied
    QTRY_VERIFY_WITH_TIMEOUT(thumbnails.list->isThumbnailCurrent(0), 60000);
}

// A PDF page's thumbnail drawn over its picture of another size (stretched, after the list is
// widened) is drawn again once the picture of its size has come, even when it came first.
void TestDrawing::thumbnailOverAStretchedPdfPictureIsDrawnAgain()
{
    QInkDoc::Document document = documentWith({}, 20000); // slow to draw: the PDF picture comes first
    auto source = std::make_shared<QInkDoc::PdfSource>();
    source->entryName = QStringLiteral("pdfs/made-up.pdf");
    document.pages.edit(0).setPdf(source, 0);
    Canvas canvas(std::move(document));
    canvas.widget->pdfQueue().setRenderFunction([](const QInkDoc::PdfRef &, int, QSize size, const std::atomic<bool> &) {
        QImage image(size, QImage::Format_RGB32);
        image.fill(Qt::blue);
        return image;
    });
    Thumbnails thumbnails(canvas);
    // Blue at the list's width now, green at any other.
    QSize firstSize;
    thumbnails.list->pdfQueue().setRenderFunction([&firstSize](const QInkDoc::PdfRef &, int, QSize size, const std::atomic<bool> &) {
        QImage image(size, QImage::Format_RGB32);
        image.fill(firstSize.isEmpty() || size == firstSize ? Qt::blue : Qt::green);
        return image;
    });
    const auto colour = [&thumbnails] {
        const QImage image = thumbnails.list->thumbnail(0).toImage();
        const qreal scale = image.width() / 595.0;
        return image.pixelColor((QPointF(300, 100) * scale).toPoint()).rgb();
    };
    QTRY_VERIFY_WITH_TIMEOUT(thumbnails.list->isThumbnailCurrent(0) && colour() == QColor(Qt::blue).rgb(), 10000);
    firstSize = thumbnails.list->thumbnail(0).size();
    thumbnails.area.resize(340, 600); // the page still fits the view: no scroll bar
    QTRY_VERIFY(thumbnails.list->thumbnail(0).size() != firstSize || !thumbnails.list->isThumbnailCurrent(0));
    QTRY_VERIFY_WITH_TIMEOUT(thumbnails.list->isThumbnailCurrent(0) && thumbnails.list->thumbnail(0).size() != firstSize, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(thumbnails.list->isThumbnailCurrent(0) && colour() == QColor(Qt::green).rgb(), 10000);
}

// The page list in the side panel settles at every width: a scroll bar that comes as its
// thumbnails outgrow the view, and makes them small enough to fit without it, never resizes it on
// and on (its thumbnails would never be drawn, waiting for it to keep still).
void TestDrawing::pageListSettlesAtEveryWidth()
{
    Canvas canvas(documentOf(1, 0));
    SidePanel panel;
    auto *list = new PageList(canvas.widget->editor());
    panel.addTab(list, QStringLiteral("Pages"));
    panel.resize(200, 600);
    panel.show();
    struct Resizes : QObject {
        int count = 0;
        bool eventFilter(QObject *, QEvent *event) override
        {
            count += event->type() == QEvent::Resize;
            return false;
        }
    } resizes;
    list->installEventFilter(&resizes);
    for (int width = 150; width <= 600; width += 2) {
        panel.resize(width, 600);
        for (int i = 0; i < 10; ++i) {
            QCoreApplication::processEvents();
        }
        resizes.count = 0;
        for (int i = 0; i < 10; ++i) {
            QCoreApplication::processEvents();
        }
        QVERIFY2(resizes.count == 0, qPrintable(QStringLiteral("panel %1 px wide: resized %2 times more").arg(width).arg(resizes.count)));
    }
}

namespace
{

// Half the side of a square with more bytes a row than a QImage can have: asking for one fails, and
// takes no memory.
constexpr qreal TooWide = 3e8;

// A see-through filled square from the page's corner out, as Xournal++ marks an area.
Stroke seeThroughSquare(qreal side)
{
    Stroke stroke = strokeOf(QColor(255, 0, 0, 128), 2.0);
    stroke.points = QPolygonF({QPointF(-side, -side), QPointF(side, -side), QPointF(side, side), QPointF(-side, side), QPointF(-side, -side)});
    stroke.pressures = QVector<qreal>(5, 1.0);
    stroke.fill = 255;
    return stroke;
}

}

void TestDrawing::seeThroughShapeIsDrawnOnlyWhereAsked()
{
    // A region drawn again costs the region, not the whole shape (F-143). This one is wider than a
    // picture can be, so that whole it could not be drawn, whatever memory there is.
    QInkDoc::Page page;
    page.appendElement(seeThroughSquare(TooWide).clone());
    const PageRenderer::Settings settings{1.0, 1.0};
    const QImage region = PageRenderer::draw(page, settings, QRectF(300, 300, 60, 60), QImage());
    QCOMPARE(region.size(), QSize(60, 60));
    const QColor marked = region.pixelColor(30, 30);
    QVERIFY2(marked.red() > 250 && qAbs(marked.green() - 127) < 3, qPrintable(marked.name()));
    QCOMPARE(region.pixelColor(0, 0), marked);
    QCOMPARE(region.pixelColor(59, 59), marked);
    // As fine as the page: a corner cut out of it is sharp.
    Stroke notched = seeThroughSquare(TooWide);
    notched.points = QPolygonF({QPointF(-TooWide, -TooWide),
                                QPointF(TooWide, -TooWide),
                                QPointF(TooWide, 330),
                                QPointF(330, 330),
                                QPointF(330, TooWide),
                                QPointF(-TooWide, TooWide),
                                QPointF(-TooWide, -TooWide)});
    notched.pressures = QVector<qreal>(7, 1.0);
    QInkDoc::Page notchedPage;
    notchedPage.appendElement(notched.clone());
    const QImage atNotch = PageRenderer::draw(notchedPage, settings, QRectF(300, 300, 60, 60), QImage());
    QCOMPARE(atNotch.pixelColor(27, 27), marked);
    QCOMPARE(atNotch.pixelColor(33, 27), marked);
    QCOMPARE(atNotch.pixelColor(33, 33), QColor(Qt::white));
    // Turned, as on a canvas's selection.
    QImage turned(60, 60, QImage::Format_ARGB32_Premultiplied);
    turned.fill(Qt::white);
    QPainter painter(&turned);
    painter.setRenderHints(PageRenderer::RenderHints);
    painter.rotate(30);
    seeThroughSquare(TooWide).paint(painter, 1.0);
    painter.end();
    QCOMPARE(turned.pixelColor(30, 30), marked);
    QCOMPARE(turned.pixelColor(1, 58), marked);
}

void TestDrawing::seeThroughShapeOnAWidgetIsBounded()
{
    // Where the device does not tell what part of it is drawn, the shape's picture is made coarser.
    if (qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) {
        QSKIP("256 MB: once is enough");
    }
    class Canvas : public QWidget
    {
        void paintEvent(QPaintEvent *) override
        {
            QPainter painter(this);
            painter.fillRect(rect(), Qt::white);
            seeThroughSquare(TooWide).paint(painter, 1.0);
        }
    };
    Canvas canvas;
    canvas.resize(50, 50);
    const QColor marked = canvas.grab().toImage().pixelColor(25, 25);
    QVERIFY2(marked.red() > 250 && qAbs(marked.green() - 127) < 3, qPrintable(marked.name()));
}

void TestDrawing::largePagesPictureIsBounded_data()
{
    QTest::addColumn<QSizeF>("page");
    QTest::addColumn<qreal>("zoom");
    QTest::addColumn<qreal>("dpr");
    QTest::addColumn<bool>("bounded");
    const QSizeF a4(595, 842);
    QTest::newRow("A4 at 100%") << a4 << 1.0 << 1.0 << false;
    QTest::newRow("A4 at 260% on a 200% display") << a4 << 2.6 << 2.0 << false;
    QTest::newRow("A4 at 1000%") << a4 << 10.0 << 1.0 << false;
    QTest::newRow("A4 at 1000% on a 200% display") << a4 << 10.0 << 2.0 << true; // 801 MB (F-059)
    QTest::newRow("A4 at 1000% on a 250% display") << a4 << 10.0 << 2.5 << true;
    QTest::newRow("the largest page") << QSizeF(14400, 14400) << 1.0 << 1.0 << true;
    QTest::newRow("a banner") << QSizeF(14400, 300) << 10.0 << 1.25 << true;
}

void TestDrawing::largePagesPictureIsBounded()
{
    QFETCH(QSizeF, page);
    QFETCH(qreal, zoom);
    QFETCH(qreal, dpr);
    QFETCH(bool, bounded);
    QInkDoc::Page drawn;
    drawn.setWidth(page.width());
    drawn.setHeight(page.height());
    const PageRenderer::Settings settings{zoom, dpr};
    const PageRenderer::Settings own = PageRenderer::pictureSettings(drawn, settings);
    const QSize size = PageRenderer::pictureSize(drawn, settings);
    const qint64 pixels = qint64(size.width()) * size.height();
    QCOMPARE(own.devicePixelRatio, dpr);
    QVERIFY(pixels <= PageRenderer::MaxPicturePixels);
    if (bounded) {
        QVERIFY(own.zoom < zoom);
        QVERIFY(pixels > PageRenderer::MaxPicturePixels * 99 / 100);
    } else {
        QCOMPARE(own.zoom, zoom);
        QCOMPARE(size, QSize(qCeil(page.width() * zoom * dpr), qCeil(page.height() * zoom * dpr)));
    }
}

QTEST_MAIN(TestDrawing)
#include "tst_drawing.moc"
