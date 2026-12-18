// F-020: a file dropped on the canvas that cannot be decoded (not a picture, damaged, or a photo
// past the image reader's 256 MB limit, as a 108-megapixel phone photo is) still becomes an
// element: a picture with no pixels, selected, with an undo step "Drop image" and the document
// marked changed. The user sees nothing and is told nothing.
//
// Qt6::Test case for tests/tst_commands.cpp (links QInkApp). Fails at commit 263abef.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "app/ui/mainwindow.h"
#include "core/formats/recovery.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QMimeData>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUndoStack>
#include <QUrl>
#include <QtTest>

class TestF020 : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void aFileThatIsNoPictureAddsNothing();
};

void TestF020::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    PageDrawQueue::setThreaded(false);
}

void TestF020::aFileThatIsNoPictureAddsNothing()
{
    QTemporaryDir folder;
    const QString name = folder.filePath(QStringLiteral("holiday.png"));
    {
        QFile file(name);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("this is not a picture");
    }
    MainWindow window;
    window.resize(1000, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *canvas = window.findChild<Widget *>();
    QVERIFY(canvas);
    const size_t before = canvas->editor().document().pages.front().elements().size();

    QMimeData mimeData;
    mimeData.setUrls({QUrl::fromLocalFile(name)});
    QDragEnterEvent enter(QPoint(300, 300), Qt::CopyAction, &mimeData, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(canvas, &enter);
    QDropEvent drop(QPointF(300, 300), Qt::CopyAction, &mimeData, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(canvas, &drop);

    qInfo() << "undo steps:" << canvas->editor().undoStack().count() << canvas->editor().undoStack().undoText();
    qInfo() << "selection holds" << canvas->editor().selection().elements().size() << "element(s), bounds" << canvas->editor().selection().boundingRect();
    qInfo() << "elements on the page:" << canvas->editor().document().pages.front().elements().size() << "(before:" << before << ")";
    QCOMPARE(canvas->editor().undoStack().count(), 0);
    QVERIFY(canvas->editor().selection().elements().empty());
}

QTEST_MAIN(TestF020)
#include "tst_f020_drop_undecodable.moc"
