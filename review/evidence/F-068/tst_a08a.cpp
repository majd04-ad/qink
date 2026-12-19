// Review evidence, area 08 (UI: main window and settings). Qt6::Test, links QInkApp.
#include "app/appsettings.h"
#include "app/canvas/widget.h"
#include "app/ui/autosave.h"
#include "app/ui/mainwindow.h"
#include "core/formats/recovery.h"

#include <QAction>
#include <QApplication>
#include <QLabel>
#include <QMessageBox>
#include <QScreen>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QWindow>

#include <cmath>
#include <limits>

class TestA08a : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase();
    void init();
    void penCursorChoiceIsKeptWhenTheWindowIsRestored();
    void toolbarActionFollowsTheRestoredToolbars();
    void titleShowsAFileNameWithThePlaceholder();
    void fileNameInAMessageIsPlainText();
    void damagedSettingsAreSurvived();
    void geometryFromAScreenThatIsGone();

private:
    static QAction *actionNamed(MainWindow &window, const QString &text)
    {
        for (QAction *action : window.findChildren<QAction *>()) {
            if (action->text() == text) {
                return action;
            }
        }
        return nullptr;
    }
};

void TestA08a::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    QCoreApplication::setApplicationName(QStringLiteral("QInk"));
    QVERIFY2(AppSettings::path().contains(QStringLiteral("qttest/")), qPrintable(AppSettings::path()));
}

void TestA08a::init()
{
    QFile::remove(AppSettings::path());
}

// View > Pen Cursor > Dot Cursor, then the window is minimized and brought back.
void TestA08a::penCursorChoiceIsKeptWhenTheWindowIsRestored()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *canvas = window.findChild<Widget *>();
    QAction *dot = actionNamed(window, QStringLiteral("Dot Cursor"));
    QVERIFY(dot);
    dot->trigger();
    QCOMPARE(canvas->penCursor(), Widget::Cursor::DOT);
    QVERIFY(dot->isChecked());

    window.showMinimized();
    QTest::qWait(50);
    window.showNormal();
    QTest::qWait(50);
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QCOMPARE(canvas->penCursor(), Widget::Cursor::DOT); // FAILS: PENCIL again
    QVERIFY(dot->isChecked());
}

// T hides the toolbars; the window is closed; the next window restores them hidden.
void TestA08a::toolbarActionFollowsTheRestoredToolbars()
{
    {
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QAction *show = actionNamed(window, QStringLiteral("show Toolbar"));
        QVERIFY(show);
        QVERIFY(window.findChild<QToolBar *>(QStringLiteral("fileToolBar"))->isVisible());
        show->trigger();
        QVERIFY(!window.findChild<QToolBar *>(QStringLiteral("fileToolBar"))->isVisible());
        QVERIFY(window.close()); // keeps the window's state
    }
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *toolBar = window.findChild<QToolBar *>(QStringLiteral("fileToolBar"));
    QAction *show = actionNamed(window, QStringLiteral("show Toolbar"));
    QVERIFY(!toolBar->isVisible()); // restored hidden, as the user left them
    const bool checkedWhileHidden = show->isChecked();
    show->trigger(); // the user presses T to get the toolbars back
    const bool visibleAfterOnePress = toolBar->isVisible();
    show->trigger();
    const bool visibleAfterTwoPresses = toolBar->isVisible();
    // leave the test settings as they were
    QFile::remove(AppSettings::path());
    qInfo() << "checked while hidden:" << checkedWhileHidden << "visible after one press:" << visibleAfterOnePress << "after two:" << visibleAfterTwoPresses;
    QVERIFY2(!checkedWhileHidden, "View > show Toolbar is checked although the toolbars are hidden"); // FAILS
    QVERIFY2(visibleAfterOnePress, "the first T after a restart does nothing"); // FAILS
}

// A document called "a[*]b": Qt takes every "[*]" of a window title for the modified mark.
void TestA08a::titleShowsAFileNameWithThePlaceholder()
{
    QTemporaryDir dir;
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.saveAs(dir.filePath(QStringLiteral("a[*]b.qink")), MainWindow::SaveWait::Yes));
    QVERIFY(QFile::exists(dir.filePath(QStringLiteral("a[*]b.qink"))));
    QVERIFY(!window.isWindowModified());
    qInfo() << "title set:" << window.windowTitle() << "title shown:" << window.windowHandle()->title();
    QVERIFY2(window.windowHandle()->title().contains(QStringLiteral("a[*]b")), qPrintable(window.windowHandle()->title())); // FAILS: "QInk - ab"
}

// Export PDF fails for a file whose name holds "<b>": the box shows the name and the reason.
void TestA08a::fileNameInAMessageIsPlainText()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QString text;
    Qt::TextFormat format = Qt::PlainText;
    QTimer answer;
    connect(&answer, &QTimer::timeout, &window, [&] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            text = box->text();
            format = box->textFormat();
            answer.stop();
            box->button(QMessageBox::Ok)->click();
        }
    });
    answer.start(20);
    QVERIFY(!window.exportPdfTo(QStringLiteral("/no-such-folder/<b>notes <img src=x>.pdf")));
    answer.stop();
    qInfo().noquote() << "text of the box:" << text;
    QVERIFY(!text.isEmpty());
    QVERIFY(text.contains(QLatin1Char('\n'))); // the reason is on a line of its own
    // FAILS: the label is AutoText and the text passes for rich text, so "<b>" and "<img>" are
    // markup, and the line break before the reason is white space.
    QVERIFY2(format == Qt::PlainText || !Qt::mightBeRichText(text), "a file name is shown as rich text");
}

// Every key the window reads, with values of the wrong type, out of range, huge, negative, NaN.
void TestA08a::damagedSettingsAreSurvived()
{
    const QList<QVariant> junk{QVariant(QStringLiteral("junk")),
                               QVariant(-1),
                               QVariant(99),
                               QVariant(std::numeric_limits<int>::max()),
                               QVariant(std::numeric_limits<int>::min()),
                               QVariant(std::numeric_limits<double>::quiet_NaN()),
                               QVariant(std::numeric_limits<double>::infinity()),
                               QVariant(0.0),
                               QVariant(-3.5),
                               QVariant(1e308),
                               QVariant(QByteArray(100000, '\xff')),
                               QVariant(QByteArray()),
                               QVariant(QByteArray("\x00\x00\x00\xff\x00\x00\x00\x00\xfd\x00\x00\x00\x7f\xff\xff\xff", 16)),
                               QVariant(QStringList{QStringLiteral("a"), QStringLiteral("b")}),
                               QVariant(QString(100000, QLatin1Char('x')))};
    const QString screenKey = QStringLiteral("realSizeCalibration/") + QGuiApplication::primaryScreen()->name();
    QStringList keys{QStringLiteral("cursorIcon"),
                     QStringLiteral("shapeFill"),
                     QStringLiteral("pressure"),
                     QStringLiteral("MainWindow/geometry"),
                     QStringLiteral("MainWindow/windowState"),
                     QStringLiteral("MainWindow/sidePanelTab"),
                     QStringLiteral("penButtons/eraserEnd"),
                     QStringLiteral("penButtons/first"),
                     QStringLiteral("penButtons/second"),
                     QStringLiteral("penButtons/pressAndHold"),
                     screenKey,
                     QStringLiteral("realSizeCalibration/Unnamed")};
    for (const QVariant &value : junk) {
        {
            AppSettings settings;
            for (const QString &key : keys) {
                settings.setValue(key, value);
            }
        }
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *canvas = window.findChild<Widget *>();
        QVERIFY(canvas->penCursor() == Widget::Cursor::PENCIL || canvas->penCursor() == Widget::Cursor::DOT);
        QVERIFY(std::isfinite(canvas->zoom()) && canvas->zoom() > 0);
        QVERIFY(!window.findChild<QLabel *>(QStringLiteral("pageStatus"))->text().contains(QStringLiteral("nan"), Qt::CaseInsensitive));
        QVERIFY(!window.findChild<QLabel *>(QStringLiteral("pageStatus"))->text().contains(QStringLiteral("inf"), Qt::CaseInsensitive));
        QVERIFY(window.width() > 50 && window.height() > 50);
        QVERIFY(window.close());
    }
    // A settings file that is no INI file at all, and one that cannot be read.
    {
        QFile file(AppSettings::path());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(5000, '\x01') + "[MainWindow\ngeometry=@ByteArray(\\x1\\xd9\n=\n[[[");
    }
    {
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.close());
    }
    QFile::setPermissions(AppSettings::path(), QFileDevice::Permissions());
    {
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(window.close());
    }
    QFile::setPermissions(AppSettings::path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    QFile::remove(AppSettings::path());
}

// The geometry kept by a window on a monitor that is no longer there, far larger than this one.
void TestA08a::geometryFromAScreenThatIsGone()
{
    {
        QWidget elsewhere;
        elsewhere.setGeometry(50000, 40000, 9000, 7000);
        AppSettings settings;
        settings.setValue(QStringLiteral("MainWindow/geometry"), elsewhere.saveGeometry());
    }
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
    qInfo() << "screen" << screen << "window" << window.frameGeometry();
    QVERIFY2(screen.intersects(window.frameGeometry()), "the window is restored off every screen");
    QFile::remove(AppSettings::path());
}

QTEST_MAIN(TestA08a)
#include "tst_a08a.moc"
