// Review evidence (area 3, Threads), F-041: two windows showing one document (File > Clone Window,
// Widget::cloneFrom: the pages are shared) each have a writer thread. Both write the same Stroke
// objects, and Stroke::toXml changes them (it detaches their lists), so two threads change one
// list at once.
//
// Qt Test; links QInkCore:  qink_add_test(tst_two_windows_write QInkCore)
// A stress test: rounds until AddressSanitizer or the comparison reports, or the time is up.

#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QElapsedTimer>
#include <QTest>

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

using namespace QInkDoc;

class TestTwoWindowsWrite : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void bothWindowsWriteTheSharedPages();
};

void TestTwoWindowsWrite::bothWindowsWriteTheSharedPages()
{
    const int seconds = qEnvironmentVariableIntValue("QINK_STRESS_SECONDS") > 0 ? qEnvironmentVariableIntValue("QINK_STRESS_SECONDS") : 30;
    QElapsedTimer timer;
    timer.start();
    int rounds = 0;
    while (timer.elapsed() < seconds * 1000) {
        ++rounds;
        // The first window's document, as after drawing: each stroke shares its lists with the
        // one its undo command keeps (AddElementCommand::redo appends a clone).
        Document first;
        first.pages.push_back(Page());
        std::vector<std::unique_ptr<Element>> undoStack;
        for (int i = 0; i < 500; ++i) {
            Stroke stroke;
            stroke.penWidth = 1.5;
            stroke.color = Qt::black;
            stroke.pattern = QInkDoc::solidLinePattern;
            for (int k = 0; k < 4; ++k) {
                stroke.points.append(QPointF(i, k));
                stroke.pressures.append(0.5);
            }
            undoStack.push_back(stroke.clone());
            first.pages.edit(0).appendElement(undoStack.back()->clone());
        }
        const QByteArray expected = Document(first).toQInkXml(); // (this copy's page is shared too; written alone)
        // Lists shared again, as for strokes drawn since the last copy was written.
        std::vector<std::unique_ptr<Element>> again;
        for (const auto &element : first.pages[0].elements()) {
            again.push_back(element->clone());
        }
        const Document second = first; // Clone Window: Widget::cloneFrom()
        const Document firstSnapshot = first; // Widget::snapshot() of each window
        const Document secondSnapshot = second;
        std::atomic_int ready = 0;
        QByteArray written[2];
        const auto write = [&ready](const Document &snapshot, QByteArray &out) {
            ++ready;
            while (ready < 2) {
            }
            out = snapshot.toQInkXml(); // Recovery::Copy::write / Writer::save on each window's thread
        };
        std::thread one(write, std::cref(firstSnapshot), std::ref(written[0]));
        std::thread two(write, std::cref(secondSnapshot), std::ref(written[1]));
        one.join();
        two.join();
        if (written[0] != expected || written[1] != expected) {
            QFAIL(qPrintable(QStringLiteral("round %1: a window wrote other numbers than the document holds").arg(rounds)));
        }
    }
    qInfo("%d rounds, nothing seen", rounds);
}

QTEST_GUILESS_MAIN(TestTwoWindowsWrite)
#include "tst_two_windows_write.moc"
