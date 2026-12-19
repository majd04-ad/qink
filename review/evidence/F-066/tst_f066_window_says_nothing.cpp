// F-066 (found by the verifier v02f), in a real window: an older .qink (gzip-compressed XML,
// docversion 5) with a sound picture of 8200 x 8200 pixels inline is opened by MainWindow::loadFile
// and saved by MainWindow::saveFile. No message is shown at any point, and the file on disk no
// longer holds the picture. Links QInkApp. Add to tests/CMakeLists.txt with:
//   qink_add_test(tst_f066_window_says_nothing QInkApp)
#include "app/canvas/pagedrawqueue.h"
#include "app/ui/mainwindow.h"
#include "core/formats/container.h"
#include "core/formats/gzip.h"
#include "core/formats/recovery.h"

#include <QApplication>
#include <QBuffer>
#include <QImage>
#include <QMessageBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

class TstF066Window : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void openedAndSavedWithoutAWord();
};

void TstF066Window::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    PageDrawQueue::setThreaded(false);
}

void TstF066Window::openedAndSavedWithoutAWord()
{
    QByteArray png;
    {
        QImage large(8200, 8200, QImage::Format_RGB32);
        large.fill(Qt::white);
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        QVERIFY(large.save(&buffer, "PNG"));
    }
    const QByteArray xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<QInk version=\"0.9\" docversion=\"5\">\n"
                           "<page width=\"595\" height=\"842\">\n"
                           "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"1\" pressures=\"1 1\">10 10 20 20</stroke>\n"
                           "<image matrix=\"1 0 0 1 0 0 100 100 1\">"
        + png.toBase64() + "</image>\n</page>\n</QInk>\n";
    QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("notes.qink"));
    const QByteArray original = QInkDoc::gzipCompress(xml);
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(original) == original.size());
    }

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    // Any message box that shows is counted and answered, so that nothing waits for it.
    QStringList messages;
    QTimer probe;
    probe.setInterval(20);
    QObject::connect(&probe, &QTimer::timeout, &window, [&] {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *box = qobject_cast<QMessageBox *>(widget); box && box->isVisible()) {
                messages.append(box->text());
                box->accept();
            }
        }
    });
    probe.start();

    QVERIFY(window.loadFile(path));
    QTest::qWait(300);
    const QString statusAfterOpen = window.statusBar()->currentMessage();
    QVERIFY(window.saveFile(MainWindow::SaveWait::Yes));
    QTest::qWait(300);
    probe.stop();

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray saved = file.readAll();
    qsizetype pictureBytes = 0;
    const std::unique_ptr<QInkDoc::Container::Reader> reader = QInkDoc::Container::Reader::open(saved);
    QVERIFY(reader);
    for (const QString &name : reader->names()) {
        if (name.startsWith(QStringLiteral("images/"))) {
            pictureBytes += reader->read(name).value_or(QByteArray()).size();
        }
    }
    qInfo("file before: %lld bytes (picture: %lld bytes of PNG); message boxes shown: %lld; status bar after opening: \"%s\"; file after Save: %lld "
          "bytes, %lld of them picture",
          static_cast<long long>(original.size()), static_cast<long long>(png.size()), static_cast<long long>(messages.size()),
          qPrintable(statusAfterOpen), static_cast<long long>(saved.size()), static_cast<long long>(pictureBytes));
    // Either the user is told, or the picture's bytes are still in the file. Neither holds.
    QVERIFY2(!messages.isEmpty() || pictureBytes > 0, "nothing was said, and the saved file holds no picture");
}

QTEST_MAIN(TstF066Window)
#include "tst_f066_window_says_nothing.moc"
