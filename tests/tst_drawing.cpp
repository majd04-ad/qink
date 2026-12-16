// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// How strokes look, and how pages are drawn: compared with pictures of how they looked before
// they were drawn faster.

#include "app/canvas/pagerenderer.h"
#include "app/canvas/tools/shapegeometry.h"
#include "core/model/stroke.h"
#include "lookcompare.h"

#include <QDir>
#include <QPainter>
#include <QtTest>

#include <cmath>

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

// One case drawn on white, 400 x 300 points at this scale (zoom times display scale).
QImage lookCase(const QString &name, qreal scale)
{
    QImage image(QSize(400, 300) * scale, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setRenderHints(PageRenderer::RenderHints);
    strokeCase(name).paint(painter, scale);
    return image;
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

} // namespace

class TestDrawing : public QObject
{
    Q_OBJECT

private slots:
    void strokesLookAsBefore_data();
    void strokesLookAsBefore();
    void strokeDrawsAsOneShape();
    void noInkGoesMissing_data();
    void noInkGoesMissing();
    void strokeOfNoWidthIsAHairline();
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

// Each kind of stroke looks as it did before strokes were drawn faster, within a tolerance: the
// mean difference at most 1 in 255, and no more than 0.1 % of pixels more than 48 apart.
void TestDrawing::strokesLookAsBefore()
{
    QFETCH(QString, name);
    QFETCH(qreal, scale);
    const QImage drawn = lookCase(name, scale);
    if (qEnvironmentVariableIsSet("QINK_WRITE_LOOK_REFERENCES")) {
        QDir().mkpath(QStringLiteral(QINK_TEST_DATA_DIR "/look"));
        QVERIFY(drawn.save(referencePath(name, scale)));
        QSKIP("reference written");
    }
    const QImage reference(referencePath(name, scale));
    QVERIFY2(!reference.isNull(), qPrintable(referencePath(name, scale)));
    const LookDifference difference = lookDifference(drawn, reference);
    QVERIFY2(difference.mean <= 1.0 && difference.overFraction <= 0.001,
             qPrintable(QStringLiteral("mean %1, %2 % of pixels over").arg(difference.mean).arg(difference.overFraction * 100)));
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
// inks it too: no round end, joint or turn left out. (The look tests above allow a few pixels
// anywhere, which a lost round end fits within.)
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

QTEST_MAIN(TestDrawing)
#include "tst_drawing.moc"
