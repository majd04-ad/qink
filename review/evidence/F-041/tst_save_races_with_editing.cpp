// Review evidence (area 3, Threads): writing a document (a save or a copy of unsaved work) on
// another thread changes Stroke objects of pages the window still uses.
//
// Qt Test; links QInkCore. Add to tests/CMakeLists.txt with
//   qink_add_test(tst_save_races_with_editing tst_save_races_with_editing.cpp)
// or paste the three test functions into tst_recovery.cpp (they need only what it includes).

#include "core/formats/recoverywriter.h"
#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

using namespace QInkDoc;

namespace
{
// A stroke as the pen tool makes one.
Stroke strokeOf(int points, qreal y)
{
    Stroke stroke;
    stroke.penWidth = 1.5;
    stroke.color = Qt::black;
    stroke.pattern = QInkDoc::solidLinePattern;
    for (int i = 0; i < points; ++i) {
        stroke.points.append(QPointF(10 + i, y));
        stroke.pressures.append(0.5);
    }
    return stroke;
}

// A document as it is after drawing: every stroke on the page is a clone of the one its undo
// command keeps (AddElementCommand::redo, commands.cpp:67), so the two share their point lists.
struct Drawn {
    Document document;
    std::vector<std::unique_ptr<Element>> undoStack;
};

void draw(Drawn &drawn, int strokes, int points)
{
    if (drawn.document.pages.empty()) {
        drawn.document.pages.push_back(Page());
    }
    for (int i = 0; i < strokes; ++i) {
        drawn.undoStack.push_back(strokeOf(points, 10 + i % 700).clone());
        drawn.document.pages.edit(0).appendElement(drawn.undoStack.back()->clone());
    }
}
}

class TestSaveRacesWithEditing : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void writingADocumentLeavesItsStrokesAlone();
    void editingWhileASnapshotIsWritten();
    void editingWhileTheWriterWritesACopy();
};

// No threads: Document::toQInkXml() is const, and ADR 0040 says a shared page is never changed.
// It changes every stroke whose lists are shared: they are detached (copied) to be read.
void TestSaveRacesWithEditing::writingADocumentLeavesItsStrokesAlone()
{
    Drawn drawn;
    draw(drawn, 3, 100);
    const Document snapshot = drawn.document; // as Widget::snapshot(): the pages are shared
    const auto *stroke = dynamic_cast<const Stroke *>(snapshot.pages[0].elements().at(0).get());
    QVERIFY(stroke);
    const QPointF *pointsBefore = stroke->points.constData();
    const qreal *pressuresBefore = stroke->pressures.constData();
    QVERIFY(!stroke->points.isDetached()); // shared with the undo command's stroke

    QVERIFY(!snapshot.toQInkXml().isEmpty());

    // The same Stroke object, in a page the window's document shares, now has other buffers.
    QCOMPARE(stroke->points.constData(), pointsBefore);
    QCOMPARE(stroke->pressures.constData(), pressuresBefore);
}

// What a save or a copy of unsaved work does (Recovery::Copy::write and Writer::save call
// Document::qinkFileData() on the writer's thread) while the window goes on: the next pen stroke
// copies the page (PageList::edit, as the snapshot shares it), reading every stroke the other
// thread is changing. ThreadSanitizer reports the race.
void TestSaveRacesWithEditing::editingWhileASnapshotIsWritten()
{
    for (int round = 0; round < 20; ++round) {
        Drawn drawn;
        draw(drawn, 2000, 20);
        const Document snapshot = drawn.document;
        std::atomic_bool started = false;
        std::thread writer([&snapshot, &started] {
            started = true;
            QVERIFY(snapshot.qinkFileData().has_value());
        });
        while (!started) {
            std::this_thread::yield();
        }
        // The window: one more stroke. The page is shared with the snapshot, so it is copied.
        drawn.document.pages.edit(0).appendElement(strokeOf(20, 5).clone());
        // And the window paints the page it showed until now (as a draw worker also does).
        QImage image(200, 200, QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        snapshot.pages[0].paint(painter, 1.0);
        painter.end();
        writer.join();
    }
}

// The same through the real Recovery::Writer, as Autosave::write() uses it.
void TestSaveRacesWithEditing::editingWhileTheWriterWritesACopy()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Recovery::Writer writer(dir.path());
    writer.begin(QStringLiteral("notes"), QString());
    Drawn drawn;
    draw(drawn, 20000, 20);
    for (quint64 stamp = 1; stamp <= 5; ++stamp) {
        draw(drawn, 2000, 20); // the user wrote some more
        writer.write(drawn.document, stamp); // Autosave::write(): m_writer->write(m_canvas.snapshot(), ...)
        QTest::qSleep(2);
        drawn.document.pages.edit(0).appendElement(strokeOf(20, 5).clone()); // the next pen stroke
        writer.finish();
    }
}

QTEST_GUILESS_MAIN(TestSaveRacesWithEditing)
#include "tst_save_races_with_editing.moc"
