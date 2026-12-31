// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the icons (ADR 0015). The tests run with no icon theme, so every themed icon is
// QInk's own: each one the main window and the quick menu show must be found and drawn, in the
// palette's colours.

#include "app/canvas/widget.h"
#include "app/penpresets.h"
#include "app/ui/helpbrowser.h"
#include "app/ui/icons.h"
#include "app/ui/mainwindow.h"
#include "app/ui/quickmenu.h"
#include "core/formats/qinkdoc.h"
#include "core/formats/recovery.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>
#include <QToolBar>
#include <QToolButton>
#include <QWidgetAction>

namespace
{

QImage imageOf(const QIcon &icon, QIcon::Mode mode = QIcon::Normal, int size = 48)
{
    return icon.pixmap(QSize(size, size), 1.0, mode).toImage().convertToFormat(QImage::Format_ARGB32);
}

int opaquePixels(const QImage &image)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            count += qAlpha(image.pixel(x, y)) == 255 ? 1 : 0;
        }
    }
    return count;
}

// The pixels that are not transparent: a thin outline drawn small has none that is quite opaque.
int visiblePixels(const QImage &image)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            count += qAlpha(image.pixel(x, y)) > 0 ? 1 : 0;
        }
    }
    return count;
}

// The colours of the opaque pixels, which antialiasing leaves alone.
QSet<QRgb> opaqueColors(const QImage &image)
{
    QSet<QRgb> colors;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) == 255) {
                colors.insert(image.pixel(x, y) & RGB_MASK);
            }
        }
    }
    return colors;
}

QSet<QRgb> only(const QColor &color)
{
    return {color.rgb() & RGB_MASK};
}

// Sets the application's text colour for the Normal and Disabled modes, and puts it back after.
class TextColors
{
public:
    TextColors(const QColor &normal, const QColor &disabled)
        : m_saved(QApplication::palette())
    {
        QPalette palette = m_saved;
        palette.setColor(QPalette::Active, QPalette::WindowText, normal);
        palette.setColor(QPalette::Inactive, QPalette::WindowText, normal);
        palette.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
        QApplication::setPalette(palette);
    }
    ~TextColors()
    {
        QApplication::setPalette(m_saved);
    }

private:
    QPalette m_saved;
};

} // namespace

class TestIcons : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void everyBundledIconIsDrawn();
    void bundledIconsTakeThePaletteTextColor();
    void bundledIconsTakeThePaletteAccent();
    void redBundledIconsStayRed();
    void disabledIconsAreOfOneColor();
    void themedIconsFallBackToBundledOnes();
    void themedIconsAreTheThemesOnlyByTheirOwnName();
    void iconsAreSharpAtDisplayScales();

    void colorSwatchesShowTheirColor();
    void penWidthDotsGrowWithTheWidth();
    void linePatternsShowTheirDashes();
    void fillsShowHowFilledTheyAre();

    void everyMainWindowIconIsDrawn();
    void everyQuickMenuIconIsDrawn();
    void quickMenuShowsTheWindowsIcons();
    void quickMenuColorsNeedNoWindow();
    void helpShowsTheWindowsIcons();
    void helpSaysWhatTheManualDoes();
};

void TestIcons::initTestCase()
{
    // Keeps settings away from the user's real configuration.
    QStandardPaths::setTestModeEnabled(true);
    // Recovery copies of the windows made here go into a folder of this run's own.
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    // No icon theme, wherever the tests run.
    QIcon::setThemeSearchPaths({});
    QIcon::setFallbackSearchPaths({});
    QIcon::setThemeName(QStringLiteral("qink-test-no-theme"));
    QIcon::setFallbackThemeName(QStringLiteral("qink-test-no-theme"));
}

void TestIcons::everyBundledIconIsDrawn()
{
    const QStringList files = QDir(QStringLiteral(":/toolbar")).entryList({QStringLiteral("*.svg")});
    QVERIFY(files.size() >= 30);
    for (const QString &file : files) {
        const QString name = QFileInfo(file).completeBaseName();
        QVERIFY2(opaquePixels(imageOf(Icons::bundled(name))) > 20, qPrintable(name));
    }
}

void TestIcons::bundledIconsTakeThePaletteTextColor()
{
    {
        TextColors colors(QColor(0xff, 0x80, 0x00), QColor(0x40, 0x80, 0x40));
        QCOMPARE(opaqueColors(imageOf(Icons::bundled(QStringLiteral("draw-eraser")))), only(QColor(0xff, 0x80, 0x00)));
        QCOMPARE(opaqueColors(imageOf(Icons::bundled(QStringLiteral("draw-eraser")), QIcon::Disabled)), only(QColor(0x40, 0x80, 0x40)));
    }
    // A changed palette, as when the desktop goes from light to dark, draws the icon anew.
    TextColors colors(QColor(0xfc, 0xfc, 0xfc), QColor(0x80, 0x80, 0x80));
    QCOMPARE(opaqueColors(imageOf(Icons::bundled(QStringLiteral("draw-eraser")))), only(QColor(0xfc, 0xfc, 0xfc)));
}

// Breeze's accent (the square of snap to grid) takes the palette's highlight colour, as Breeze's
// own theme takes the desktop's accent colour.
void TestIcons::bundledIconsTakeThePaletteAccent()
{
    TextColors colors(QColor(0x10, 0x20, 0x30), QColor(0x80, 0x80, 0x80));
    QPalette palette = QApplication::palette();
    palette.setColor(QPalette::Active, QPalette::Highlight, QColor(0xc0, 0x40, 0x90));
    QApplication::setPalette(palette);
    const QIcon snap = Icons::bundled(QStringLiteral("snap-grid-guide-intersections"));
    QCOMPARE(opaqueColors(imageOf(snap)), (QSet<QRgb>{QColor(0x10, 0x20, 0x30).rgb() & RGB_MASK, QColor(0xc0, 0x40, 0x90).rgb() & RGB_MASK}));
    // Disabled, the whole icon is in the disabled text colour.
    QCOMPARE(opaqueColors(imageOf(snap, QIcon::Disabled)), only(QColor(0x80, 0x80, 0x80)));
}

void TestIcons::disabledIconsAreOfOneColor()
{
    const TextColors colors(QColor(0x10, 0x20, 0x30), QColor(0x80, 0x90, 0xa0));
    const QStringList files = QDir(QStringLiteral(":/toolbar")).entryList({QStringLiteral("*.svg")});
    for (const QString &file : files) {
        const QString name = QFileInfo(file).completeBaseName();
        const QSet<QRgb> shown = opaqueColors(imageOf(Icons::bundled(name), QIcon::Disabled));
        for (const QRgb color : shown) {
            // Where see-through parts lie over others, the colour is rounded.
            const bool same = std::abs(qRed(color) - 0x80) <= 2 && std::abs(qGreen(color) - 0x90) <= 2 && std::abs(qBlue(color) - 0xa0) <= 2;
            QVERIFY2(same, qPrintable(name + QLatin1Char(' ') + QColor(color).name()));
        }
    }
}

// Breeze draws delete and remove in its red, which no palette colour replaces. The stroke eraser
// is the eraser with a red X, so that it does not look like delete.
void TestIcons::redBundledIconsStayRed()
{
    TextColors colors(QColor(0xff, 0x80, 0x00), QColor(0x40, 0x80, 0x40));
    const QColor red(0xda, 0x44, 0x53);
    for (const char *name : {"edit-delete", "list-remove"}) {
        QVERIFY2(opaqueColors(imageOf(Icons::bundled(QLatin1String(name)))) == only(red), name);
    }
    QCOMPARE(opaqueColors(imageOf(Icons::bundled(QStringLiteral("draw-eraser-delete-objects")))),
             (QSet<QRgb>{QColor(0xff, 0x80, 0x00).rgb() & RGB_MASK, red.rgb() & RGB_MASK}));
}

void TestIcons::themedIconsFallBackToBundledOnes()
{
    QVERIFY(!QIcon::hasThemeIcon(QStringLiteral("draw-eraser")));
    QCOMPARE(imageOf(Icons::themed(QStringLiteral("draw-eraser"))), imageOf(Icons::bundled(QStringLiteral("draw-eraser"))));
}

void TestIcons::themedIconsAreTheThemesOnlyByTheirOwnName()
{
    // Qt looks for draw-arrow when a theme has no draw-arrow-double, and the single arrow would show
    // for the double one, as go-down for adding a page: QInk's own icon shows instead.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("qink-test-theme/actions/24")));
    QFile index(dir.filePath(QStringLiteral("qink-test-theme/index.theme")));
    QVERIFY(index.open(QIODevice::WriteOnly));
    index.write("[Icon Theme]\nName=qink-test-theme\nDirectories=actions/24\n\n[actions/24]\nSize=24\nType=Fixed\n");
    index.close();
    for (const char *name : {"draw-arrow", "go-down"}) {
        QFile icon(dir.filePath(QStringLiteral("qink-test-theme/actions/24/%1.svg").arg(QLatin1StringView(name))));
        QVERIFY(icon.open(QIODevice::WriteOnly));
        icon.write("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\"><rect width=\"24\" height=\"24\" fill=\"#00ff00\"/></svg>");
    }
    QIcon::setThemeSearchPaths({dir.path()});
    QIcon::setThemeName(QStringLiteral("qink-test-theme"));
    const auto noTheme = qScopeGuard([] {
        QIcon::setThemeSearchPaths({});
        QIcon::setThemeName(QStringLiteral("qink-test-no-theme"));
    });

    QVERIFY(QIcon::hasThemeIcon(QStringLiteral("draw-arrow")));
    QVERIFY(imageOf(Icons::themed(QStringLiteral("draw-arrow"))) != imageOf(Icons::bundled(QStringLiteral("draw-arrow"))));
    for (const char *name : {"draw-arrow-double", "go-down-add-page"}) {
        const QString own = QString::fromLatin1(name);
        QVERIFY2(imageOf(Icons::themed(own)) == imageOf(Icons::bundled(own)), name);
    }
}

// Icons are drawn for the display's pixels, not scaled up from a smaller picture.
void TestIcons::iconsAreSharpAtDisplayScales()
{
    for (const qreal scale : {1.25, 2.0}) {
        for (const QIcon &icon : {Icons::bundled(QStringLiteral("draw-eraser")), Icons::colorSwatch(QInkDoc::red)}) {
            const QPixmap pixmap = icon.pixmap(QSize(24, 24), scale);
            QCOMPARE(pixmap.size(), QSize(qRound(24 * scale), qRound(24 * scale)));
            QCOMPARE(pixmap.devicePixelRatio(), scale);
            QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
            image.setDevicePixelRatio(1.0);
            QCOMPARE(image, imageOf(icon, QIcon::Normal, qRound(24 * scale)));
        }
    }
}

void TestIcons::colorSwatchesShowTheirColor()
{
    TextColors colors(QColor(0x10, 0x20, 0x30), QColor(0x80, 0x80, 0x80));
    for (const QColor &color : QInkDoc::standardColors) {
        const QImage image = imageOf(Icons::colorSwatch(color));
        QCOMPARE(QColor(image.pixel(24, 24)), color);
        // Its ring is in the text colour, so that white shows on a light toolbar.
        QVERIFY(opaqueColors(image).contains(QColor(0x10, 0x20, 0x30).rgb() & RGB_MASK));
    }
}

void TestIcons::penWidthDotsGrowWithTheWidth()
{
    TextColors colors(QColor(0x10, 0x20, 0x30), QColor(0x80, 0x80, 0x80));
    int previous = 0;
    for (const PenPresets::Width &preset : PenPresets::widths()) {
        const QImage image = imageOf(Icons::penWidth(preset.width));
        QCOMPARE(opaqueColors(image), only(QColor(0x10, 0x20, 0x30)));
        QVERIFY(opaquePixels(image) > previous);
        previous = opaquePixels(image);
    }
    // The thickest fits.
    const QImage thickest = imageOf(Icons::penWidth(PenPresets::widths().back().width));
    QCOMPARE(qAlpha(thickest.pixel(0, 24)), 0);
    QCOMPARE(qAlpha(thickest.pixel(24, 0)), 0);
}

void TestIcons::linePatternsShowTheirDashes()
{
    TextColors colors(QColor(0x10, 0x20, 0x30), QColor(0x80, 0x80, 0x80));
    const int solid = opaquePixels(imageOf(Icons::linePattern(QInkDoc::solidLinePattern)));
    const int dash = opaquePixels(imageOf(Icons::linePattern(QInkDoc::dashLinePattern)));
    const int dashDot = opaquePixels(imageOf(Icons::linePattern(QInkDoc::dashDotLinePattern)));
    const int dot = opaquePixels(imageOf(Icons::linePattern(QInkDoc::dotLinePattern)));
    QVERIFY(dot > 0);
    QVERIFY(solid > dash);
    QVERIFY(dash > dot);
    QVERIFY(dashDot > dot);
    QVERIFY(dashDot != dash);
    QCOMPARE(opaqueColors(imageOf(Icons::linePattern(QInkDoc::dashLinePattern))), only(QColor(0x10, 0x20, 0x30)));
}

void TestIcons::fillsShowHowFilledTheyAre()
{
    // A square outline, empty, filled lightly or filled, in the palette's text colour.
    TextColors colors(QColor(0x10, 0x20, 0x30), QColor(0x80, 0x80, 0x80));
    const auto middle = [](int fill) {
        return imageOf(Icons::shapeFill(fill)).pixelColor(24, 24);
    };
    QCOMPARE(middle(-1).alpha(), 0);
    QVERIFY(middle(128).alpha() > 80 && middle(128).alpha() < 180);
    QCOMPARE(middle(255), QColor(0x10, 0x20, 0x30));
    QCOMPARE(imageOf(Icons::shapeFill(-1)).pixelColor(8, 24).rgb(), QColor(0x10, 0x20, 0x30).rgb()); // the outline
}

// Every action in the toolbars, including the eraser and select buttons' other tools, has an
// icon that is drawn. So does every other action with an icon, as the menus show them.
void TestIcons::everyMainWindowIconIsDrawn()
{
    MainWindow window;
    QList<QAction *> actions;
    for (QToolBar *toolBar : window.findChildren<QToolBar *>()) {
        actions += toolBar->actions();
    }
    for (QToolButton *button : window.findChildren<QToolButton *>()) {
        actions += button->actions();
        if (button->defaultAction()) {
            actions.append(button->defaultAction());
        }
        if (!button->icon().isNull()) {
            QVERIFY2(opaquePixels(imageOf(button->icon())) > 0, qPrintable(button->objectName()));
        }
    }
    int checked = 0;
    for (QAction *action : std::as_const(actions)) {
        // A button's menu adds the action that opens it, with no icon of its own.
        if (action->isSeparator() || action->menu<QMenu *>() || qobject_cast<QWidgetAction *>(action)) {
            continue;
        }
        QVERIFY2(!action->icon().isNull(), qPrintable(action->text()));
        QVERIFY2(opaquePixels(imageOf(action->icon())) > 0, qPrintable(action->text()));
        ++checked;
    }
    QVERIFY(checked >= 40);

    for (QAction *action : window.findChildren<QAction *>()) {
        if (!action->icon().isNull()) {
            QVERIFY2(opaquePixels(imageOf(action->icon())) > 0, qPrintable(action->text()));
        }
    }
}

void TestIcons::everyQuickMenuIconIsDrawn()
{
    MainWindow window;
    QuickMenu menu(&window);
    menu.setupSignalsAndSlots(&window);
    const QList<QToolButton *> buttons = menu.findChildren<QToolButton *>();
    QCOMPARE(buttons.size(), 26); // Show Grid is gone: the paper is the grid now
    for (QToolButton *button : buttons) {
        QVERIFY2(opaquePixels(imageOf(button->icon())) > 0, qPrintable(button->objectName()));
    }
}

void TestIcons::quickMenuShowsTheWindowsIcons()
{
    // Each of the quick menu's buttons but the colours shows the icon of the window's action it
    // stands for (the same icon, not one of the same name), and is enabled when its action is:
    // Cut, Copy and Delete not without a selection.
    MainWindow window;
    QuickMenu menu(&window);
    menu.setupSignalsAndSlots(&window);
    const MainWindow::QuickMenuActions actions = window.quickMenuActions();
    const std::pair<const char *, QAction *> buttons[] = {
        {"penButton", window.toolAction(Widget::Tool::PEN)},
        {"highlighterButton", window.toolAction(Widget::Tool::HIGHLIGHTER)},
        {"rulerButton", window.toolAction(Widget::Tool::LINE)},
        {"circleButton", window.toolAction(Widget::Tool::CIRCLE)},
        {"rectButton", window.toolAction(Widget::Tool::RECT)},
        {"textButton", window.toolAction(Widget::Tool::TEXT)},
        {"eraserButton", window.toolAction(Widget::Tool::ERASER)},
        {"strokeEraserButton", window.toolAction(Widget::Tool::STROKE_ERASER)},
        {"selectButton", window.toolAction(Widget::Tool::SELECT)},
        {"rectSelectButton", window.toolAction(Widget::Tool::RECT_SELECT)},
        {"handButton", window.toolAction(Widget::Tool::HAND)},
        {"undoButton", actions.undo},
        {"redoButton", actions.redo},
        {"cutButton", actions.cut},
        {"copyButton", actions.copy},
        {"pasteButton", actions.paste},
        {"deleteButton", actions.deleteSelection},
        {"snapToGridButton", actions.snapToGrid},
        {"fullscreenButton", actions.fullscreen},
        {"pressureButton", actions.pressure},
    };
    for (const auto &[name, action] : buttons) {
        auto button = menu.findChild<QToolButton *>(QString::fromLatin1(name));
        QVERIFY2(button && action, name);
        QVERIFY2(!action->icon().isNull(), name);
        QVERIFY2(button->icon().cacheKey() == action->icon().cacheKey(), name);
        QVERIFY2(button->isEnabled() == action->isEnabled(), name);
    }
    QVERIFY(!menu.findChild<QToolButton *>(QStringLiteral("cutButton"))->isEnabled());
    QCOMPARE(menu.findChildren<QToolButton *>().size(), int(std::size(buttons)) + 6); // and six colours
}

void TestIcons::quickMenuColorsNeedNoWindow()
{
    // The colour buttons show their colours from the start, before the menu is given a window.
    QuickMenu menu;
    int colors = 0;
    for (QToolButton *button : menu.findChildren<QToolButton *>()) {
        const QString name = button->objectName();
        if (name.endsWith(u"Button") && QInkDoc::standardColorNames.contains(name.chopped(6))) {
            ++colors;
            QVERIFY2(opaquePixels(imageOf(button->icon())) > 0, qPrintable(name));
        }
    }
    QCOMPARE(colors, 6);
}

QTEST_MAIN(TestIcons)
namespace
{

// The words of the manual, as Markdown or as HTML, and where its pictures are, in order.
QStringList wordsAndPictures(QString text)
{
    text.replace(QRegularExpression(QStringLiteral("<img src=\"([^\"]*)\"[^>]*>")), QStringLiteral(" \\1 "));
    text.remove(QRegularExpression(QStringLiteral("\\]\\([^)]*\\)"))); // where Markdown's links go
    text.replace(QRegularExpression(QStringLiteral("`<([^`>]*)>")), QStringLiteral(" \\1 ")); // Markdown's `<name>.pdf` is no tag
    text.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
    for (const auto &[entity, character] :
         {std::pair("&#x27;", "'"), std::pair("&quot;", "\""), std::pair("&lt;", "<"), std::pair("&gt;", ">"), std::pair("&amp;", "&")}) {
        text.replace(QLatin1String(entity), QLatin1String(character));
    }
    QStringList words;
    for (const QRegularExpressionMatch &word :
         QRegularExpression(QStringLiteral("[\\w/.]*\\w"), QRegularExpression::UseUnicodePropertiesOption).globalMatch(text)) {
        words.append(word.captured());
    }
    return words;
}

QString readManual(const QString &suffix)
{
    QFile file(QStringLiteral(QINK_TEST_DATA_DIR "/../../docs/QInkDoc.") + suffix);
    return file.open(QIODevice::ReadOnly | QIODevice::Text) ? QString::fromUtf8(file.readAll()) : QString();
}

}

// Help shows docs/QInkDoc.html, which docs/make_doc.sh makes from the manual: made again after the
// manual changed, and with the names its links go to.
void TestIcons::helpSaysWhatTheManualDoes()
{
    const QString html = readManual(QStringLiteral("html"));
    const QStringList shown = wordsAndPictures(html.mid(html.indexOf(QStringLiteral("<body"))));
    const QStringList written = wordsAndPictures(readManual(QStringLiteral("md")));
    QVERIFY(written.size() > 1000);
    for (qsizetype i = 0; i < std::min(shown.size(), written.size()); ++i) {
        QVERIFY2(shown[i] == written[i],
                 qPrintable(
                     QStringLiteral("run docs/make_doc.sh: Help has \"%1\", the manual \"%2\"").arg(shown.mid(i, 8).join(u' '), written.mid(i, 8).join(u' '))));
    }
    QCOMPARE(shown.size(), written.size());
    qsizetype links = 0;
    for (const QRegularExpressionMatch &link : QRegularExpression(QStringLiteral("href=\"#([^\"]*)\"")).globalMatch(html)) {
        QVERIFY2(html.contains(QStringLiteral(" id=\"%1\"").arg(link.captured(1))), qPrintable(link.captured(1)));
        ++links;
    }
    QVERIFY(links > 0);
}

void TestIcons::helpShowsTheWindowsIcons()
{
    // The manual's pictures of the tools and of Pressure are the icons the window shows for them,
    // drawn in the palette's colours, not the pictures in the manual's own folder.
    MainWindow window;
    HelpBrowser browser;
    browser.setSource(QUrl::fromLocalFile(QStringLiteral(QINK_TEST_DATA_DIR "/../../docs/QInkDoc.html")));
    QFile file(browser.source().toLocalFile());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString html = QString::fromUtf8(file.readAll());
    QVERIFY2(!html.contains(QStringLiteral("data:image")), "the manual's pictures are embedded: run docs/make_doc.sh");

    QAction menus(window.findChild<QToolButton *>(QStringLiteral("menuButton"))->icon(), QString()); // a button with no action of its own
    const std::pair<const char *, QAction *> tools[] = {
        {"draw-freehand", window.toolAction(Widget::Tool::PEN)},
        {"draw-highlight", window.toolAction(Widget::Tool::HIGHLIGHTER)},
        {"draw-line", window.toolAction(Widget::Tool::LINE)},
        {"draw-arrow", window.toolAction(Widget::Tool::ARROW)},
        {"draw-arrow-double", window.toolAction(Widget::Tool::DOUBLE_ARROW)},
        {"draw-rectangle", window.toolAction(Widget::Tool::RECT)},
        {"draw-square", window.toolAction(Widget::Tool::SQUARE)},
        {"draw-ellipse", window.toolAction(Widget::Tool::ELLIPSE)},
        {"draw-circle", window.toolAction(Widget::Tool::CIRCLE)},
        {"draw-triangle3", window.toolAction(Widget::Tool::TRIANGLE)},
        {"draw-triangle", window.toolAction(Widget::Tool::RIGHT_TRIANGLE)},
        {"draw-polygon", window.toolAction(Widget::Tool::POLYGON)},
        {"labplot-xy-plot-two-axes", window.toolAction(Widget::Tool::AXES)},
        {"draw-text", window.toolAction(Widget::Tool::TEXT)},
        {"draw-eraser", window.toolAction(Widget::Tool::ERASER)},
        {"draw-eraser-delete-objects", window.toolAction(Widget::Tool::STROKE_ERASER)},
        {"edit-select-lasso", window.toolAction(Widget::Tool::SELECT)},
        {"select-rectangular", window.toolAction(Widget::Tool::RECT_SELECT)},
        {"transform-browse", window.toolAction(Widget::Tool::HAND)},
        {"draw-brush", window.findChild<QAction *>(QStringLiteral("pressureAction"))},
        {"sidebar-expand-left", window.findChild<QAction *>(QStringLiteral("sidePanelAction"))},
        {"application-menu", &menus},
    };
    const QSize size(32, 32);
    for (const auto &[name, action] : tools) {
        QVERIFY2(action, name);
        const QString src = QStringLiteral("../artwork/toolbar/%1.svg").arg(QString::fromLatin1(name));
        QVERIFY2(html.contains(QStringLiteral("<img src=\"%1\"").arg(src)), name);
        const QVariant picture = browser.loadResource(QTextDocument::ImageResource, browser.source().resolved(QUrl(src)));
        const QImage shown = picture.value<QPixmap>().toImage();
        const QImage expected = action->icon().pixmap(size, browser.devicePixelRatioF()).toImage();
        QVERIFY2(visiblePixels(shown) > 0, name);
        QVERIFY2(shown == expected, name);
        // The same picture in the manual bundled with QInk, as Help shows it.
        const QUrl bundled = QUrl(QStringLiteral("qrc:/documentation/QInkDoc.html")).resolved(QUrl(src));
        QVERIFY2(browser.loadResource(QTextDocument::ImageResource, bundled).value<QPixmap>().toImage() == expected, name);
    }
    // Every picture in the manual is one of these; the Shapes button shows the Line's, as the Line does.
    QSet<QString> pictures;
    for (const QRegularExpressionMatch &match : QRegularExpression(QStringLiteral("<img src=\"([^\"]*)\"")).globalMatch(html)) {
        pictures.insert(match.captured(1));
    }
    QCOMPARE(pictures.size(), qsizetype(std::size(tools)));
}

#include "tst_icons.moc"
