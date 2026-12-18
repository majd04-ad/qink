// Evidence for F-030 (QInk review, area 01 "Saving and loading", commit 263abef).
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

class TestF030 : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void longNamedDocumentGetsARecoveryCopy();
};

// Belongs in tst_recovery.
void TestF030::longNamedDocumentGetsARecoveryCopy()
{
    QTemporaryDir dir;
    // 75 CJK characters: 225 bytes in UTF-8, a legal file name (255 bytes at most on ext4, APFS, NTFS).
    const QString name = QString(75, QChar(0x8b1b));
    Document document;
    document.pages.edit(0).appendElement(line(10).clone());
    QVERIFY(document.saveQInk(dir.filePath(name + QStringLiteral(".qink")))); // the document itself saves
    Recovery::Copy copy(dir.filePath(QStringLiteral("recovery")), name, QDateTime::currentDateTime());
    const Recovery::Info info{name, QString(), std::nullopt, QDateTime::currentDateTimeUtc()};
    const bool copied = copy.write(document, info);
    qInfo() << "name of" << name.toUtf8().size() << "bytes; recovery copy written:" << copied << "; its file name would have"
            << QFileInfo(copy.path()).fileName().toUtf8().size() << "bytes";
    QVERIFY2(copied, "no copy of unsaved work can be written for this document");
}

QTEST_MAIN(TestF030)
#include "tst_f030_long_name.moc"
