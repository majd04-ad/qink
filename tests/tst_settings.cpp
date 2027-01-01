// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for where QInk keeps its settings, and for moving the settings of MrWriter (this
// project's earlier name) and of upstream MrWriter there. Test mode puts every settings file in a qttest folder, never the real ones.

#include "app/appsettings.h"
#include "app/input/penbuttons.h"
#include "app/panels/snippetstore.h"
#include "core/formats/clipboardformat.h"
#include "core/formats/gzip.h"
#include "core/formats/recovery.h"
#include "core/model/document.h"
#include "core/model/stroke.h"
#include "failedwrites.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace
{

// Upstream MrWriter's settings as they are on Linux, a file in a folder of its own, but in test
// mode's folder on every platform: on macOS and Windows the real ones are not files, and test mode
// does not move them.
QSettings upstreamSettings()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return QSettings(dir + QStringLiteral("/unruhschuh/MrWriter.conf"), QSettings::IniFormat);
}

}

class TestSettings : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void snippetsKeptNewestFirst();
    void snippetKeepsItsTurn();
    void snippetRemoved();
    void snippetsKeptAtOnceStayInOrder();
    void snippetKeptAfterAClockSetBackIsNewest();
    void anotherStoreSeesChanges();
    void storeOnAMissingFolderSeesAnothersFirstDrawing();
    void storeFollowsItsFolderRemovedAndPutBack();
    void damagedSnippetSkipped();
    void unwritableFolderAddFails();
    void savedItemOpensAsADocument();
    void savedItemIsAContainer();
    void olderSavedItemStillShows();
    void init();
    void cleanup();
    void settingsFileIsInAppConfigLocation();
    void migrationMovesUpstreamSettings();
    void migrationKeepsExistingSettings();
    void migrationWithoutUpstreamSettings();
    void migrationMovesMrWriterSettings();
    void migrationTakesNoOtherSettings();
    void penButtonActionsRoundTrip();
    void penButtonsDefaultToTodaysBehaviour();
    void unknownPenButtonSettingFallsBackToDefault();
    void penButtonsAreSaved();

private:
    void removeAll();
};

void TestSettings::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    // Recovery copies of the windows made here go into a folder of this run's own.
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    QCoreApplication::setApplicationName(QStringLiteral("QInk"));

    // These tests delete settings files: make sure they are the test ones, in test mode's folder
    // (~/.qttest, or AppData/Local/qttest on Windows).
    const auto inTestFolder = [](const QString &path) {
        return QDir::fromNativeSeparators(path).contains(QStringLiteral("qttest/"));
    };
    QVERIFY2(inTestFolder(AppSettings::path()), qPrintable(AppSettings::path()));
    QVERIFY2(inTestFolder(upstreamSettings().fileName()), qPrintable(upstreamSettings().fileName()));
    QVERIFY2(inTestFolder(AppSettings::mrWriterPath()), qPrintable(AppSettings::mrWriterPath()));
}

void TestSettings::init()
{
    removeAll();
}

void TestSettings::cleanup()
{
    removeAll();
}

void TestSettings::removeAll()
{
    QFile::remove(AppSettings::path());
    for (const QFileInfo &old : {QFileInfo(upstreamSettings().fileName()), QFileInfo(AppSettings::mrWriterPath())}) {
        QFile::remove(old.filePath());
        QDir().rmdir(old.path());
    }
}

void TestSettings::settingsFileIsInAppConfigLocation()
{
    AppSettings settings;
    QCOMPARE(settings.fileName(), QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + QStringLiteral("/QInk.conf"));
    QCOMPARE(settings.format(), QSettings::IniFormat);
}

void TestSettings::migrationMovesUpstreamSettings()
{
    const QByteArray geometry("\x01\xd9\xd0\xcb\x00\x03", 6);
    {
        QSettings upstream = upstreamSettings();
        upstream.setValue(QStringLiteral("cursorIcon"), 2);
        upstream.setValue(QStringLiteral("MainWindow/geometry"), geometry);
    }
    const QFileInfo upstreamFile(upstreamSettings().fileName());
    QVERIFY(upstreamFile.isFile());

    QSettings upstream = upstreamSettings();
    AppSettings::migrateFrom(upstream);

    AppSettings settings;
    QCOMPARE(settings.value(QStringLiteral("cursorIcon")).toInt(), 2);
    QCOMPARE(settings.value(QStringLiteral("MainWindow/geometry")).toByteArray(), geometry);
    // The upstream file and its folder are gone.
    QVERIFY(!QFileInfo::exists(upstreamFile.filePath()));
    QVERIFY(!QFileInfo::exists(upstreamFile.path()));
}

void TestSettings::migrationKeepsExistingSettings()
{
    // Once QInk has its own settings, the upstream ones are left alone.
    {
        AppSettings settings;
        settings.setValue(QStringLiteral("cursorIcon"), 1);
        QSettings upstream = upstreamSettings();
        upstream.setValue(QStringLiteral("cursorIcon"), 2);
    }

    QSettings upstream = upstreamSettings();
    AppSettings::migrateFrom(upstream);

    QCOMPARE(AppSettings().value(QStringLiteral("cursorIcon")).toInt(), 1);
    QCOMPARE(upstreamSettings().value(QStringLiteral("cursorIcon")).toInt(), 2);
}

void TestSettings::migrationWithoutUpstreamSettings()
{
    QSettings upstream = upstreamSettings();
    AppSettings::migrateFrom(upstream);
    QVERIFY(!QFileInfo::exists(AppSettings::path()));
}

void TestSettings::migrationMovesMrWriterSettings()
{
    // This project's MrWriter versions kept their settings in MrWriter.conf, in the configuration
    // folder named after MrWriter. They are newer than any upstream settings, so they win.
    {
        QSettings old(AppSettings::mrWriterPath(), QSettings::IniFormat);
        old.setValue(QStringLiteral("cursorIcon"), 1);
        QSettings upstream = upstreamSettings();
        upstream.setValue(QStringLiteral("cursorIcon"), 2);
    }
    const QFileInfo oldFile(AppSettings::mrWriterPath());
    QVERIFY(oldFile.isFile());
    QCOMPARE(oldFile.dir().dirName(), QStringLiteral("MrWriter"));

    AppSettings::migrateFromMrWriter();

    QCOMPARE(AppSettings().value(QStringLiteral("cursorIcon")).toInt(), 1);
    QVERIFY(!QFileInfo::exists(oldFile.filePath()));
    QVERIFY(!QFileInfo::exists(oldFile.path()));
}

void TestSettings::migrationTakesNoOtherSettings()
{
    // QSettings also shows an application what is set for all of an organization's, and on macOS for
    // the whole system: none of that is upstream's.
    QTemporaryDir dir;
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    QSettings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("unruhschuh")).setValue(QStringLiteral("AppleLocale"), "en");
    {
        QSettings old(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("unruhschuh"), QStringLiteral("MrWriter"));
        QVERIFY(old.contains(QStringLiteral("AppleLocale")));
        AppSettings::migrateFrom(old);
    }
    QVERIFY(!QFileInfo::exists(AppSettings::path()));

    QSettings old(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("unruhschuh"), QStringLiteral("MrWriter"));
    old.setValue(QStringLiteral("cursorIcon"), 1);
    AppSettings::migrateFrom(old);
    QCOMPARE(AppSettings().allKeys(), QStringList(QStringLiteral("cursorIcon")));
}

void TestSettings::penButtonActionsRoundTrip()
{
    using PenButtons::Action;
    QList<Action> actions{Action{Action::Kind::QuickMenu}, Action{Action::Kind::Undo}, Action{Action::Kind::Nothing}};
    for (const Tool tool : {Tool::PEN,
                            Tool::HIGHLIGHTER,
                            Tool::LINE,
                            Tool::ARROW,
                            Tool::DOUBLE_ARROW,
                            Tool::RECT,
                            Tool::SQUARE,
                            Tool::ELLIPSE,
                            Tool::CIRCLE,
                            Tool::TRIANGLE,
                            Tool::RIGHT_TRIANGLE,
                            Tool::AXES,
                            Tool::TEXT,
                            Tool::ERASER,
                            Tool::STROKE_ERASER,
                            Tool::SELECT,
                            Tool::RECT_SELECT,
                            Tool::HAND}) {
        actions.append(Action{Action::Kind::LendTool, tool});
    }
    for (const Action &action : actions) {
        const QString text = PenButtons::toText(action);
        QVERIFY2(PenButtons::fromText(text) == action, qPrintable(text));
    }
    // The polygon keeps its corners between taps for the chosen tool only: no button lends it.
    QVERIFY(!PenButtons::fromText(u"tool:polygon"));
}

void TestSettings::penButtonsDefaultToTodaysBehaviour()
{
    using PenButtons::Action;
    using PenButtons::Button;
    AppSettings settings;
    QCOMPARE(PenButtons::load(settings, Button::EraserEnd), (Action{Action::Kind::LendTool, Tool::ERASER}));
    QCOMPARE(PenButtons::load(settings, Button::First), Action{Action::Kind::QuickMenu});
    QCOMPARE(PenButtons::load(settings, Button::Second), (Action{Action::Kind::LendTool, Tool::HAND}));
    QCOMPARE(PenButtons::load(settings, Button::PressAndHold), Action{Action::Kind::QuickMenu});
}

void TestSettings::unknownPenButtonSettingFallsBackToDefault()
{
    // A settings file written by a later QInk, with a tool or an action this one does not know.
    using PenButtons::Action;
    using PenButtons::Button;
    AppSettings settings;
    for (const QString &text : {QStringLiteral("tool:laser"), QStringLiteral("dance")}) {
        settings.setValue(PenButtons::settingsKey(Button::First), text);
        QCOMPARE(PenButtons::load(settings, Button::First), Action{Action::Kind::QuickMenu});
    }
}

void TestSettings::penButtonsAreSaved()
{
    using PenButtons::Action;
    using PenButtons::Button;
    const Action select{Action::Kind::LendTool, Tool::SELECT};
    {
        AppSettings settings;
        PenButtons::save(settings, Button::Second, select);
        PenButtons::save(settings, Button::PressAndHold, Action{Action::Kind::Nothing});
    }
    AppSettings settings;
    QCOMPARE(PenButtons::load(settings, Button::Second), select);
    QCOMPARE(PenButtons::load(settings, Button::PressAndHold), Action{Action::Kind::Nothing});
    QCOMPARE(settings.value(QStringLiteral("penButtons/second")).toString(), QStringLiteral("tool:select"));
}

namespace
{

// A selection of one stroke from (x, y), told apart by its colour.
QInkDoc::Selection strokeSelection(qreal x, qreal y, QColor color = Qt::black)
{
    QInkDoc::Stroke stroke;
    stroke.points = QPolygonF({QPointF(x, y), QPointF(x + 50, y + 40)});
    stroke.pressures = {1.0, 1.0};
    stroke.penWidth = 2;
    stroke.color = color;
    QInkDoc::Selection selection;
    selection.appendElement(stroke.clone());
    selection.finalize();
    return selection;
}

QColor colorOf(const Snippet &snippet)
{
    return static_cast<const QInkDoc::Stroke *>(snippet.elements.elements().front().get())->color;
}

}

void TestSettings::snippetsKeptNewestFirst()
{
    QTemporaryDir dir;
    const QString folder = dir.path() + QStringLiteral("/snippets");
    SnippetStore store(folder);
    QVERIFY(store.snippets().isEmpty());
    const std::optional<QString> a = store.add(strokeSelection(100, 100, Qt::red));
    const std::optional<QString> b = store.add(strokeSelection(200, 200, Qt::blue));
    QVERIFY(a && b);
    QCOMPARE(store.snippets().size(), 2);
    QCOMPARE(store.snippets().at(0).id, *b);
    QCOMPARE(store.snippets().at(1).id, *a);

    SnippetStore again(folder);
    QCOMPARE(again.snippets().size(), 2);
    QCOMPARE(again.snippets().at(0).id, *b);
    QCOMPARE(colorOf(again.snippets().at(0)), QColor(Qt::blue));
    QCOMPARE(colorOf(again.snippets().at(1)), QColor(Qt::red));
    // Kept as drawn, moved to the top left.
    QVERIFY(again.snippets().at(0).elements.elements().front()->boundingRect().topLeft().manhattanLength() < 0.01);
}

// Also in the QInk started next, which reads it from its file.
void TestSettings::snippetKeepsItsTurn()
{
    QTemporaryDir dir;
    QInkDoc::Selection turned = strokeSelection(100, 100);
    turned.transform(QTransform().rotate(30), 0);
    turned.finalize();
    SnippetStore store(dir.path());
    QVERIFY(store.add(turned));
    SnippetStore again(dir.path());
    QCOMPARE(again.snippets().size(), 1);
    for (const SnippetStore *from : {&store, &again}) {
        const qreal angle = from->snippets().front().elements.boxAngle();
        QVERIFY2(std::abs(angle - 30.0) < 0.01, qPrintable(QString::number(angle)));
    }
}

void TestSettings::snippetRemoved()
{
    QTemporaryDir dir;
    SnippetStore store(dir.path());
    const QString a = *store.add(strokeSelection(100, 100));
    const QString b = *store.add(strokeSelection(200, 200));
    QSignalSpy changed(&store, &SnippetStore::changed);
    QVERIFY(store.remove(a));
    QCOMPARE(changed.size(), 1);
    QCOMPARE(store.snippets().size(), 1);
    QCOMPARE(store.snippets().front().id, b);
    QVERIFY(!QFile::exists(dir.path() + u'/' + a + QStringLiteral(".qink")));
    QVERIFY(!store.remove(a));
    QTest::qWait(200); // the folder's watcher tells nothing new
    QCOMPARE(changed.size(), 1);
}

// Kept in the same millisecond (Windows' clock moves every 15 or so): still newest first.
void TestSettings::snippetsKeptAtOnceStayInOrder()
{
    QTemporaryDir dir;
    SnippetStore store(dir.path());
    QStringList added;
    for (int i = 0; i < 40; ++i) {
        added.prepend(*store.add(strokeSelection(100, 100)));
    }
    QStringList shown;
    for (const Snippet &snippet : store.snippets()) {
        shown << snippet.id;
    }
    QCOMPARE(shown, added);
}

// A drawing named later than now (a clock set back, or kept on a machine ahead): the next one kept
// is still the newest.
void TestSettings::snippetKeptAfterAClockSetBackIsNewest()
{
    QTemporaryDir dir;
    SnippetStore store(dir.path());
    const QString first = *store.add(strokeSelection(100, 100));
    const QString future = QStringLiteral("900000000000000-00000000");
    QVERIFY(QFile::rename(dir.path() + u'/' + first + QStringLiteral(".qink"), dir.path() + u'/' + future + QStringLiteral(".qink")));
    QTRY_COMPARE(store.snippets().front().id, future);
    const QString next = *store.add(strokeSelection(50, 50));
    QCOMPARE(store.snippets().size(), 2);
    QCOMPARE(store.snippets().front().id, next);
}

void TestSettings::anotherStoreSeesChanges()
{
    QTemporaryDir dir;
    SnippetStore first(dir.path());
    SnippetStore second(dir.path());
    const QString a = *first.add(strokeSelection(100, 100));
    QTRY_COMPARE(second.snippets().size(), 1);
    QCOMPARE(second.snippets().front().id, a);
    // The second deletes what the first still shows: the first follows.
    QVERIFY(second.remove(a));
    QTRY_COMPARE(first.snippets().size(), 0);
    QVERIFY(!first.remove(a));
}

// The folder is not there yet when two QInks start: the first drawing either keeps the other sees.
void TestSettings::storeOnAMissingFolderSeesAnothersFirstDrawing()
{
    QTemporaryDir dir;
    const QString folder = dir.path() + QStringLiteral("/snippets");
    SnippetStore first(folder);
    SnippetStore second(folder);
    QVERIFY(second.add(strokeSelection(100, 100)));
    QTRY_COMPARE(first.snippets().size(), 1);
}

void TestSettings::storeFollowsItsFolderRemovedAndPutBack()
{
    QTemporaryDir dir;
    const QString data = dir.path() + QStringLiteral("/data");
    const QString folder = data + QStringLiteral("/snippets");
    SnippetStore first(folder);
    SnippetStore second(folder);
    const QString kept = *first.add(strokeSelection(100, 100));
    QTRY_COMPARE(second.snippets().size(), 1);
    // Moved away, and a drawing kept anew by another QInk.
    const QString away = dir.path() + QStringLiteral("/away");
    QVERIFY(QDir().rename(folder, away));
    for (const SnippetStore *store : {&first, &second}) {
        QTRY_COMPARE(store->snippets().size(), 0);
    }
    const QString added = *second.add(strokeSelection(100, 100));
    QTRY_COMPARE(first.snippets().size(), 1);
    QCOMPARE(first.snippets().front().id, added);
    // The new folder is watched, not the one moved away.
    QVERIFY(second.add(strokeSelection(100, 100)));
    QTRY_COMPARE(first.snippets().size(), 2);
    // Gone with the folder it is in, and what was there put back by hand.
    QVERIFY(QDir(data).removeRecursively());
    for (const SnippetStore *store : {&first, &second}) {
        QTRY_COMPARE(store->snippets().size(), 0);
    }
    QVERIFY(QDir().mkpath(data));
    QVERIFY(QDir().rename(away, folder));
    for (const SnippetStore *store : {&first, &second}) {
        QTRY_COMPARE(store->snippets().size(), 1);
        QCOMPARE(store->snippets().front().id, kept);
    }
}

void TestSettings::damagedSnippetSkipped()
{
    QTemporaryDir dir;
    {
        SnippetStore store(dir.path());
        QVERIFY(store.add(strokeSelection(100, 100)));
    }
    QFile junk(dir.path() + QStringLiteral("/0000000000001-deadbeef.qink"));
    QVERIFY(junk.open(QIODevice::WriteOnly));
    junk.write("junk");
    junk.close();
    QFile other(dir.path() + QStringLiteral("/notes.txt"));
    QVERIFY(other.open(QIODevice::WriteOnly));
    other.close();
    SnippetStore store(dir.path());
    QCOMPARE(store.snippets().size(), 1);
}

void TestSettings::unwritableFolderAddFails()
{
#ifdef Q_OS_WIN
    QSKIP("folder permissions do not stop writing on Windows");
#else
    QTemporaryDir dir;
    const QString locked = dir.path() + QStringLiteral("/locked");
    QVERIFY(QDir().mkpath(locked));
    QVERIFY(QFile::setPermissions(locked, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    auto unlock = qScopeGuard([&locked] {
        QFile::setPermissions(locked, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    });
    if (canWriteInto(locked)) {
        QSKIP("folder permissions do not stop root from writing");
    }
    SnippetStore store(locked + QStringLiteral("/snippets"));
    QVERIFY(!store.add(strokeSelection(100, 100)));
    QVERIFY(store.snippets().isEmpty());
#endif
}

void TestSettings::savedItemOpensAsADocument()
{
    QTemporaryDir dir;
    SnippetStore store(dir.path());
    const QString id = *store.add(strokeSelection(100, 100));
    QInkDoc::Document document;
    QVERIFY(document.loadQInk(dir.path() + u'/' + id + QStringLiteral(".qink")));
    QCOMPARE(document.pages.size(), size_t(1));
    QCOMPARE(document.pages.front().elements().size(), size_t(1));
}

// A drawing is kept as a .qink file, which is a ZIP container.
void TestSettings::savedItemIsAContainer()
{
    QTemporaryDir dir;
    SnippetStore store(dir.path());
    const QString id = *store.add(strokeSelection(100, 100));
    QFile file(dir.path() + u'/' + id + QStringLiteral(".qink"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.read(4) == QByteArray("PK\x03\x04"));
}

// A drawing kept before, as gzipped XML, still shows.
void TestSettings::olderSavedItemStillShows()
{
    QTemporaryDir dir;
    QVERIFY(QInkDoc::writeGzipFile(dir.path() + QStringLiteral("/0000000000002-0000beef.qink"),
                                   QInkDoc::Clipboard::elementsXml(strokeSelection(100, 100, Qt::red))));
    SnippetStore store(dir.path());
    QCOMPARE(store.snippets().size(), 1);
    QCOMPARE(colorOf(store.snippets().front()), QColor(Qt::red));
}

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
