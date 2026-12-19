// Review evidence (area 3, Threads): what the race between writing a snapshot and copying its
// page does to the copy. A stress test of the two calls the application makes on two threads:
//   writer thread: Document::toQInkXml() on the snapshot      (Recovery::Copy::write, Writer::save)
//   GUI thread:    the page's copy constructor                 (PageList::edit, at the next pen lift)
// It stops at the first copied stroke whose list has the header of one buffer and the data
// pointer of another, then frees the snapshot (as the writer does when it is done) and reads the
// copy: AddressSanitizer reports a heap-use-after-free there.
//
// Qt Test; links QInkCore. Not for the suite as it is (it runs until the race is lost or the
// time is up): after the fix it must find nothing.

#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QElapsedTimer>
#include <QTest>

#include <atomic>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

using namespace QInkDoc;

namespace
{
// Whether the list's data pointer lies in the block its header describes.
template<typename T>
bool whole(const QList<T> &list)
{
    // A QList is one QArrayDataPointer: the header, the data pointer and the size.
    struct Parts {
        QTypedArrayData<T> *header;
        const T *data;
        qsizetype size;
    };
    static_assert(sizeof(Parts) == sizeof(QList<T>));
    Parts parts;
    std::memcpy(&parts, static_cast<const void *>(&list), sizeof(parts));
    if (!parts.header) {
        return true;
    }
    const T *begin = QTypedArrayData<T>::dataStart(parts.header, alignof(typename QTypedArrayData<T>::AlignmentDummy));
    return parts.data >= begin && parts.data + parts.size <= begin + parts.header->allocatedCapacity();
}
}

class TestTornStrokeCopy : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void pageCopiedWhileItsSnapshotIsWritten();
};

void TestTornStrokeCopy::pageCopiedWhileItsSnapshotIsWritten()
{
    const int seconds = qEnvironmentVariableIntValue("QINK_STRESS_SECONDS") > 0 ? qEnvironmentVariableIntValue("QINK_STRESS_SECONDS") : 60;
    auto snapshot = std::make_unique<Document>();
    snapshot->pages.push_back(Page());
    for (int i = 0; i < 8; ++i) {
        Stroke stroke;
        stroke.penWidth = 1.5;
        stroke.color = Qt::black;
        stroke.pattern = QInkDoc::solidLinePattern;
        stroke.points = {QPointF(1, 2), QPointF(3, 4)};
        stroke.pressures = {0.5, 0.5};
        snapshot->pages.edit(0).appendElement(stroke.clone());
    }
    std::atomic_bool stop = false;
    std::thread writer([&snapshot, &stop] {
        while (!stop) {
            snapshot->toQInkXml(); // const: "the document stays as it is"
        }
    });

    QElapsedTimer timer;
    timer.start();
    quint64 copies = 0;
    std::unique_ptr<Page> torn;
    Stroke *tornStroke = nullptr;
    std::unique_ptr<Page> last; // one copy kept, as the window's document keeps its page
    while (!torn && timer.elapsed() < seconds * 1000) {
        auto copy = std::make_unique<Page>(std::as_const(snapshot->pages)[0]); // as PageList::edit
        ++copies;
        for (const auto &element : copy->elements()) {
            auto *stroke = dynamic_cast<Stroke *>(element.get());
            if (!whole(stroke->points) || !whole(stroke->pressures)) {
                tornStroke = stroke;
            }
        }
        if (tornStroke) {
            torn = std::move(copy);
        } else {
            last = std::move(copy);
        }
    }
    stop = true;
    writer.join();
    qInfo("%llu page copies in %lld ms", copies, timer.elapsed());
    if (!torn) {
        return; // the race was not lost this time
    }
    qWarning("copy %llu: a stroke's list has the header of one buffer and the data of another", copies);
    last.reset();
    snapshot.reset(); // the writer is done: the snapshot's page goes, and its strokes' buffers with it
    // The window's page now points into freed memory: painting or saving it reads there.
    qreal sum = 0;
    for (const QPointF &point : std::as_const(tornStroke->points)) {
        sum += point.x() + point.y();
    }
    for (const qreal pressure : std::as_const(tornStroke->pressures)) {
        sum += pressure;
    }
    QFAIL(qPrintable(QStringLiteral("the copied page kept a pointer into the snapshot's freed stroke (read %1, written 11)").arg(sum)));
}

QTEST_GUILESS_MAIN(TestTornStrokeCopy)
#include "tst_torn_stroke_copy.moc"
