// Review evidence for F-041 (added by the verifier, v03): the race in the application's own
// order and count. Each round is one write and one edit, as one recovery copy and one pen lift:
//   - a page of strokes as drawing leaves them (each shares its lists with the clone its undo
//     command keeps, AddElementCommand::redo);
//   - a snapshot of the document (Widget::snapshot(): a copy of the Document, pages shared);
//   - the writer thread calls Document::toQInkXml() on the snapshot ONCE
//     (Recovery::Copy::write, Writer::save);
//   - the window's thread calls PageList::edit() ONCE while that runs (the next pen lift).
// Nothing is repeated within a round, and nothing is called that the application does not call.
// A round is lost when a stroke of the window's new page has the header of one buffer and the
// data pointer of another. The test then frees the snapshot (as the writer does when it is done),
// and has the writer thread write the window's document again, as the next recovery copy or save
// does: the XML is compared with what the user drew.
//
// Qt Test; links QInkCore. QINK_STRESS_SECONDS (default 60) bounds the run. After the fix
// (Element::toXml const) it must report 0 lost rounds.

#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QTest>

#include <atomic>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

using namespace QInkDoc;

namespace
{
template<typename T>
struct Parts {
    QTypedArrayData<T> *header;
    const T *data;
    qsizetype size;
};

template<typename T>
Parts<T> partsOf(const QList<T> &list)
{
    static_assert(sizeof(Parts<T>) == sizeof(QList<T>));
    Parts<T> parts;
    std::memcpy(&parts, static_cast<const void *>(&list), sizeof(parts));
    return parts;
}

// Whether the list's data pointer lies in the block its header describes.
template<typename T>
bool whole(const QList<T> &list)
{
    const Parts<T> parts = partsOf(list);
    if (!parts.header) {
        return true;
    }
    const T *begin = QTypedArrayData<T>::dataStart(parts.header, alignof(typename QTypedArrayData<T>::AlignmentDummy));
    return parts.data >= begin && parts.data + parts.size <= begin + parts.header->allocatedCapacity();
}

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
}

class TestOneWriteOneEdit : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void oneWriteAndOneEditPerRound();
};

void TestOneWriteOneEdit::oneWriteAndOneEditPerRound()
{
    const int seconds = qEnvironmentVariableIntValue("QINK_STRESS_SECONDS") > 0 ? qEnvironmentVariableIntValue("QINK_STRESS_SECONDS") : 60;
    const int strokes = 200;
    const int points = 20;

    // The writer thread, as Recovery::Writer's: it waits for a snapshot and writes it once.
    std::atomic<const Document *> job = nullptr;
    std::atomic_bool writing = false;
    std::atomic_bool quit = false;
    std::atomic_bool asFile = true;
    QByteArray written;
    std::thread writer([&] {
        while (!quit) {
            if (const Document *snapshot = job.exchange(nullptr)) {
                if (asFile) {
                    // As Recovery::Copy::write and Writer::save: the XML, then the archive.
                    written = snapshot->qinkFileData().value_or(QByteArray());
                } else {
                    written = snapshot->toQInkXml(); // the XML alone, to compare
                }
                writing = false;
            }
        }
    });

    QElapsedTimer timer;
    timer.start();
    quint64 rounds = 0;
    quint64 lost = 0;
    quint64 filesWrong = 0;
    QByteArray example;
    auto *random = QRandomGenerator::global();
    while (timer.elapsed() < seconds * 1000) {
        // The window's document and undo stack after drawing.
        auto document = std::make_unique<Document>();
        std::vector<std::unique_ptr<Element>> undoStack;
        document->pages.push_back(Page());
        for (int i = 0; i < strokes; ++i) {
            undoStack.push_back(strokeOf(points + (i * 7) % 40, 10 + i).clone());
            document->pages.edit(0).appendElement(undoStack.back()->clone());
        }
        auto snapshot = std::make_unique<Document>(*document); // Widget::snapshot()
        QVERIFY(document->pages.shares(0, snapshot->pages));

        asFile = true;
        writing = true;
        job = snapshot.get(); // Writer::write(snapshot, ...)
        // The pen lifts some time into the write.
        for (int spin = int(random->bounded(40000)); spin > 0; --spin) {
            if (!writing) {
                break;
            }
        }
        const bool duringWrite = writing;
        const Page &page = document->pages.edit(0); // the page is shared with the snapshot: copied
        while (writing) {
            std::this_thread::yield();
        }
        ++rounds;
        if (!duringWrite) {
            continue;
        }
        bool torn = false;
        bool undoHeader = false; // the header of the undo command's buffer, the data of another
        for (size_t i = 0; i < page.elements().size(); ++i) {
            const auto *stroke = dynamic_cast<const Stroke *>(page.elements()[i].get());
            const auto *kept = dynamic_cast<const Stroke *>(undoStack[i].get());
            if (!whole(stroke->points)) {
                torn = true;
                undoHeader = undoHeader || partsOf(stroke->points).header == partsOf(kept->points).header;
            }
            if (!whole(stroke->pressures)) {
                torn = true;
                undoHeader = undoHeader || partsOf(stroke->pressures).header == partsOf(kept->pressures).header;
            }
        }
        if (!torn) {
            continue;
        }
        ++lost;
        qInfo("round %llu lost: a stroke of the window's page has the header of %s and the data of another; writing the document again",
              rounds,
              undoHeader ? "its undo command's buffer" : "the snapshot's new buffer");
        // What the user drew: the strokes the undo commands keep, which nothing changed.
        Document asDrawn;
        asDrawn.pages.push_back(Page());
        for (const auto &element : undoStack) {
            asDrawn.pages.edit(0).appendElement(element->clone());
        }
        const QByteArray drawn = std::as_const(asDrawn).toQInkXml();
        // The writer is done: its snapshot is freed on the window's thread
        // (recoverywriter.cpp:113-118).
        snapshot.reset();
        // The next recovery copy or save of the window's document, written by the same writer
        // thread from a new snapshot.
        snapshot = std::make_unique<Document>(*document);
        asFile = false;
        writing = true;
        job = snapshot.get();
        while (writing) {
            std::this_thread::yield();
        }
        const QByteArray saved = written;
        if (saved != drawn) {
            ++filesWrong;
            if (example.isEmpty()) {
                qsizetype at = 0;
                while (at < saved.size() && at < drawn.size() && saved.at(at) == drawn.at(at)) {
                    ++at;
                }
                const qsizetype from = std::max<qsizetype>(0, at - 60);
                example = "drawn: ..." + drawn.mid(from, 160) + "...\n   saved: ..." + saved.mid(from, 160) + "...";
            }
        }
    }
    quit = true;
    writer.join();
    qInfo("%llu rounds (one write, one edit each) in %lld ms: %llu lost the race (a stroke of the window's page torn), %llu of those "
          "then saved other numbers than were drawn",
          rounds,
          timer.elapsed(),
          lost,
          filesWrong);
    if (!example.isEmpty()) {
        qInfo("first difference in the saved XML:\n   %s", example.constData());
    }
    QCOMPARE(lost, quint64(0));
}

QTEST_GUILESS_MAIN(TestOneWriteOneEdit)
#include "tst_one_write_one_edit.moc"
