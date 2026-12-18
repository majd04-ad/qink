// Evidence for F-032 (QInk review, area 01 "Saving and loading", commit 263abef).
// A Qt6::Test case on QInkCore alone: it states what should hold, and FAILS at the reviewed commit.
#include "core/formats/gzip.h"
#include "core/formats/recovery.h"
#include "core/formats/xopp.h"
#include "core/model/document.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include <QDir>
#include <QFile>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

using namespace QInkDoc;

namespace
{

[[maybe_unused]] Stroke line(qreal y, qreal width = 2.0)
{
    Stroke stroke;
    stroke.points = QPolygonF({QPointF(10, y), QPointF(60, y + 5), QPointF(100, y)});
    stroke.pressures = {1.0, 1.0, 1.0};
    stroke.color = QColor(0, 0, 255);
    stroke.penWidth = width;
    stroke.pattern = solidLinePattern;
    return stroke;
}

[[maybe_unused]] QByteArray bytesOf(const QString &fileName)
{
    QFile file(fileName);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

[[maybe_unused]] const Stroke *strokeOf(const Document &document, size_t index)
{
    return dynamic_cast<const Stroke *>(document.pages.at(0).elements().at(index).get());
}

// A Xournal++ document of one page with these strokes, as Xournal++ 1.2 writes it.
[[maybe_unused]] QByteArray xournalpp(const QByteArray &strokes)
{
    return "<?xml version=\"1.0\" standalone=\"no\"?>\n<xournal creator=\"xournalpp 1.2.3\" fileversion=\"4\">\n<title>t</title>\n"
           "<page width=\"595\" height=\"842\">\n<background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/>\n<layer>\n"
           + strokes + "</layer>\n</page>\n</xournal>\n";
}

}

class TestF032 : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void exportTellsWhatItChanges();
};

// Belongs in tst_xopp.
void TestF032::exportTellsWhatItChanges()
{
    Document document;
    Stroke faint = line(10);
    faint.color = QColor(255, 0, 0, 40); // see-through, but not the highlighter's 0x7f
    document.pages.edit(0).appendElement(faint.clone());
    Text text;
    text.m_text = QStringLiteral("Hello");
    text.m_color = QColor(0, 0, 255, 128);
    text.m_font = QFont(QStringLiteral("DejaVu Sans"), 14);
    text.m_font.setUnderline(true);
    text.m_font.setWeight(QFont::DemiBold);
    text.m_transform = QTransform::fromTranslate(100, 200);
    document.pages.edit(0).appendElement(text.clone());

    QTemporaryDir dir;
    const QString xopp = dir.filePath(QStringLiteral("out.xopp"));
    XoppLosses told;
    QVERIFY(saveXopp(document, xopp, told));
    Document back;
    XoppLosses onImport;
    QVERIFY(loadXopp(back, xopp, onImport));
    const Stroke *stroke = strokeOf(back, 0);
    const auto *read = dynamic_cast<const Text *>(back.pages.at(0).elements().at(1).get());
    QVERIFY(stroke && read);
    qInfo() << "losses told on export:" << told.size();
    qInfo() << "stroke colour" << faint.color.name(QColor::HexArgb) << "->" << stroke->color.name(QColor::HexArgb);
    qInfo() << "text colour" << text.m_color.name(QColor::HexArgb) << "->" << read->m_color.name(QColor::HexArgb) << "underline" << text.m_font.underline()
            << "->" << read->m_font.underline() << "weight" << text.m_font.weight() << "->" << read->m_font.weight();
    const bool same = stroke->color == faint.color && read->m_color == text.m_color && read->m_font.underline() == text.m_font.underline()
        && read->m_font.weight() == text.m_font.weight();
    QVERIFY2(same || !told.empty(), "the export changed how the document looks and reported no loss");
}

QTEST_MAIN(TestF032)
#include "tst_f032_xopp_silent.moc"
