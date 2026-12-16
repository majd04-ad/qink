// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// How strokes look, and how pages are drawn: compared with pictures of how they looked before
// they were drawn faster.

#include "app/canvas/pagerenderer.h"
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

} // namespace

class TestDrawing : public QObject
{
    Q_OBJECT

private slots:
    void strokesLookAsBefore_data();
    void strokesLookAsBefore();
    void strokeDrawsAsOneShape();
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

QTEST_MAIN(TestDrawing)
#include "tst_drawing.moc"
