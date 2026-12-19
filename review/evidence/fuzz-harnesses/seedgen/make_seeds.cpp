// Makes seed inputs for the QInk fuzz harnesses from documents exercising every element type.
// Usage: make_seeds <output folder>   (run on the offscreen platform)
#include "core/formats/clipboardformat.h"
#include "core/formats/container.h"
#include "core/formats/gzip.h"
#include "core/formats/recovery.h"
#include "core/formats/xopp.h"
#include "core/model/document.h"
#include "core/model/image.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "pdffixtures.h"
#include "photofixture.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QPainter>

using namespace QInkDoc;

static QString out;

static void put(const QString &name, const QByteArray &data)
{
    const QString path = out + '/' + name;
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(data);
    }
}

static QByteArray get(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static QImage picture(int w, int h, QColor c)
{
    QImage image(w, h, QImage::Format_ARGB32);
    image.fill(c);
    QPainter p(&image);
    p.fillRect(1, 1, w / 2, h / 2, Qt::red);
    return image;
}

static QByteArray encoded(const QImage &image, const char *format)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, format);
    return bytes;
}

static Stroke stroke(QColor color, qreal width, const QVector<qreal> &pattern, Qt::PenCapStyle cap, int fill, bool pressure, int n = 5)
{
    Stroke s;
    s.color = color;
    s.penWidth = width;
    s.pattern = pattern;
    s.capStyle = cap;
    s.fill = fill;
    for (int i = 0; i < n; ++i) {
        s.points.append(QPointF(20 + 13.25 * i, 30 + (i % 2) * 17.5 + i));
        s.pressures.append(pressure ? 0.2 + 0.15 * i : 1.0);
    }
    return s;
}

// The harnesses' "wrapped" form: document.xml, then for each other entry "\n--8<--" name "\n" data.
static QByteArray wrapped(const Document &doc)
{
    PictureEntries pictures;
    PdfEntries pdfs;
    QByteArray all = doc.toQInkXml(&pictures, &pdfs);
    for (const auto &[name, data] : pictures) {
        all += "\n--8<--" + name.toUtf8() + "\n" + data;
    }
    for (const auto &[name, pdf] : pdfs) {
        all += "\n--8<--" + name.toUtf8() + "\n" + pdf->data;
    }
    return all;
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    out = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("seeds");
    const QString data = QStringLiteral(QINK_TEST_DATA_DIR);

    // Pictures.
    const QByteArray png = encoded(picture(6, 4, Qt::green), "PNG");
    const QByteArray jpg = encoded(picture(8, 8, Qt::blue), "JPEG");
    put("image/a.png", png);
    put("image/a.jpg", jpg);
    put("image/a.bmp", encoded(picture(5, 3, Qt::yellow), "BMP"));
    put("image/a.gif", encoded(picture(5, 3, Qt::yellow), "GIF"));
    put("image/a.ppm", encoded(picture(5, 3, Qt::yellow), "PPM"));
    put("image/a.xpm", encoded(picture(5, 3, Qt::yellow), "XPM"));
    put("image/a.xbm", encoded(picture(8, 3, Qt::yellow), "XBM"));
    put("image/a.ico", encoded(picture(16, 16, Qt::yellow), "ICO"));
    put("image/a.webp", encoded(picture(6, 6, Qt::yellow), "WEBP"));
    put("image/a.tif", encoded(picture(6, 6, Qt::yellow), "TIFF"));
    put("image/gray.png", encoded(picture(6, 4, Qt::green).convertToFormat(QImage::Format_Grayscale8), "PNG"));
    put("image/idx.png", encoded(picture(6, 4, Qt::green).convertToFormat(QImage::Format_Indexed8), "PNG"));
    for (int o = 1; o <= 8; ++o) {
        put(QStringLiteral("image/exif%1.jpg").arg(o), jpegWithOrientation(picture(8, 4, Qt::cyan), o));
    }
    put("image/a.svg", "<svg xmlns='http://www.w3.org/2000/svg' width='4' height='4'><rect width='2' height='2' fill='red'/></svg>");

    // PDFs.
    PdfFixtures::Spec plain;
    plain.size = QSizeF(100, 140);
    plain.redSquare = QRectF(10, 10, 30, 30);
    plain.text = QStringLiteral("Hi");
    PdfFixtures::Spec turned = plain;
    turned.rotate = 90;
    turned.cropBox = QRectF(5, 5, 60, 80);
    turned.annotation = QRectF(20, 20, 20, 20);
    const QByteArray pdf1 = PdfFixtures::pages({plain});
    const QByteArray pdf2 = PdfFixtures::pages({plain, turned});
    put("pdf/one.pdf", pdf1);
    put("pdf/two.pdf", pdf2);
    put("pdf/aes256.pdf", PdfFixtures::pages({plain}, "secret", PdfFixtures::Encryption::Aes256));
    put("pdf/aes128.pdf", PdfFixtures::pages({plain}, "secret", PdfFixtures::Encryption::Aes128));

    // A document with every kind of element and every paper.
    Document doc;
    doc.pages.clear();
    const char *styles[] = {"plain", "ruled", "lined", "staves", "graph", "dotted", "isodotted", "isograph"};
    const char *configs[] = {"", "r1=30,lw=1", "m1=-72,f1=0xff112233,f2=ff00ff00", "lw=0.7", "m1=20,rm=1,bli=5,blw=1,r1=10", "r1=12,lw=2,af1=ffffffff", "r1=20", "r1=18,lw=0.5,junk,x=y"};
    const Pdf::OpenedFile opened = Pdf::open(pdf2, QStringLiteral("two.pdf"), {});
    for (int i = 0; i < 8; ++i) {
        Page page;
        page.setWidth(i % 2 ? 300 : 420.5);
        page.setHeight(i % 3 ? 400 : 297.25);
        page.setBackgroundColor(i == 5 ? QColor(20, 20, 30) : QColor(255, 255, 250 - i));
        page.setBackground(PageBackground::fromXournal(QString::fromLatin1(styles[i]), QString::fromLatin1(configs[i])));
        if (i == 0) {
            page.appendElement(stroke(Qt::black, 1.41, solidLinePattern, Qt::RoundCap, -1, true).clone());
            page.appendElement(stroke(QColor(255, 255, 0, 127), 8, solidLinePattern, Qt::RoundCap, -1, false).clone());
            page.appendElement(stroke(Qt::red, 2, dashLinePattern, Qt::FlatCap, -1, false).clone());
            page.appendElement(stroke(Qt::blue, 2, dashDotLinePattern, Qt::SquareCap, 100, true).clone());
            page.appendElement(stroke(Qt::darkGreen, 0.5, dotLinePattern, Qt::RoundCap, 255, false).clone());
            page.appendElement(stroke(QColor(0, 0, 255, 60), 3, solidLinePattern, Qt::SquareCap, 80, true).clone());
            page.appendElement(stroke(Qt::black, 1, solidLinePattern, Qt::RoundCap, -1, false, 1).clone());
        }
        if (i == 1) {
            Text text;
            text.m_text = QStringLiteral("Hello <world> & \"friends\"\nline two \xc3\xa4\xe2\x82\xac");
            text.m_color = Qt::darkRed;
            text.m_font = QFont(QStringLiteral("Sans"), 12);
            text.m_transform = QTransform::fromTranslate(40, 50);
            page.appendElement(text.clone());
            Text turnedText = text;
            turnedText.m_font.setBold(true);
            turnedText.m_font.setItalic(true);
            turnedText.m_transform = QTransform().translate(100, 200).rotate(30).scale(1.5, 0.75);
            page.appendElement(turnedText.clone());
        }
        if (i == 2) {
            Image a(QPointF(30, 40));
            a.loadFromData(png);
            page.appendElement(a.clone());
            Image b(QPointF(100, 40));
            b.loadDropped(jpegWithOrientation(picture(8, 4, Qt::cyan), 6));
            b.m_transform = b.m_transform * QTransform().rotate(15).scale(3, 2);
            page.appendElement(b.clone());
            Image pasted(QPointF(10, 200));
            pasted.m_image = picture(3, 3, Qt::magenta); // no file data: saved as PNG
            page.appendElement(pasted.clone());
        }
        if (i == 3 && opened.source) {
            page.setPdf(opened.source, 0);
            page.appendElement(stroke(Qt::black, 1.41, solidLinePattern, Qt::RoundCap, -1, true).clone());
        }
        if (i == 4 && opened.source) {
            page.setPdf(opened.source, 1);
        }
        doc.pages.push_back(page);
    }

    // .qink as saved, its document.xml, and the XML with everything in it (the clipboard's form).
    const std::optional<QByteArray> archive = doc.qinkFileData();
    put("qink/all.qink", archive.value_or(QByteArray()));
    put("docxml/all_inline.xml", doc.toQInkXml());
    put("docxml/all_inline_small.xml", [&] {
        Document small;
        small.pages.clear();
        small.pages.push_back(doc.pages[0]);
        small.pages.push_back(doc.pages[1]);
        small.pages.push_back(doc.pages[5]);
        return small.toQInkXml();
    }());
    put("wrap/all.wrap", wrapped(doc));
    for (size_t i = 0; i < doc.pages.size(); ++i) {
        Document one;
        one.pages.clear();
        one.pages.push_back(doc.pages[i]);
        put(QStringLiteral("wrap/page%1.wrap").arg(i), wrapped(one));
        put(QStringLiteral("qink/page%1.qink").arg(i), one.qinkFileData().value_or(QByteArray()));
        if (!one.pages[0].hasPdf()) {
            put(QStringLiteral("docxml/page%1.xml").arg(i), one.toQInkXml());
            put(QStringLiteral("clipboard/page%1.xml").arg(i), one.toQInkXml());
        }
        Selection selection;
        selection.appendElements(one.pages[0].elements());
        selection.finalize();
        if (!selection.empty()) {
            put(QStringLiteral("clipboard/elements%1.xml").arg(i), Clipboard::elementsXml(selection));
        }
    }
    put("qink/all_gz.qink", gzipCompress(doc.toQInkXml()));
    put("gzip/all.gz", gzipCompress(doc.toQInkXml()));
    put("gzip/tiny.gz", gzipCompress("hello hello hello hello"));

    // The project's own sample documents.
    const QByteArray mrwriter = get(data + "/MrWriter.moj");
    put("docxml/MrWriter.xml", mrwriter);
    put("qink/MrWriter.moj", mrwriter);
    put("wrap/MrWriter.wrap", mrwriter);
    const QByteArray menu = get(data + "/pen_button_menu.moj");
    put("qink/pen_button_menu.moj", menu);
    put("gzip/pen_button_menu.gz", menu);
    if (const auto xml = gzipDecompress(menu)) {
        put("docxml/pen_button_menu.xml", *xml);
        put("wrap/pen_button_menu.wrap", *xml);
    }
    const QByteArray xoj = get(data + "/strokes.xoj");
    put("xoj/strokes.xoj", xoj);
    if (const auto xml = gzipDecompress(xoj)) {
        put("xoj/strokes.xml", *xml);
    }
    put("xoj/pressure.xml",
        "<?xml version=\"1.0\" standalone=\"no\"?>\n<xournal version=\"0.4.8\">\n<title>Xournal document - see http://math.mit.edu/~auroux/software/xournal/</title>\n"
        "<page width=\"612.00\" height=\"792.00\">\n<background type=\"solid\" color=\"white\" style=\"lined\" />\n<layer>\n"
        "<stroke tool=\"pen\" color=\"blue\" width=\"1.41 1.20 1.31 1.52\">\n100.1 100.2 110.3 105.4 120.5 111.6 130.7 118.8\n</stroke>\n"
        "<stroke tool=\"highlighter\" color=\"#ffff007f\" width=\"8.50\">\n10 10 20 20\n</stroke>\n"
        "<stroke tool=\"pen\" color=\"#ff0000ff\" width=\"0.85\">\n10 10 20 20 30 10\n</stroke>\n</layer>\n</page>\n"
        "<page width=\"612.00\" height=\"792.00\">\n<background type=\"solid\" color=\"#ffffffff\" style=\"plain\" />\n<layer>\n</layer>\n</page>\n</xournal>\n");

    // .xopp, as QInk exports it and as Xournal++ writes more of it.
    XoppLosses losses;
    Document forXopp = doc;
    const QString xoppFile = out + "/xopp/all.xopp";
    QDir().mkpath(out + "/xopp");
    if (saveXopp(forXopp, xoppFile, losses)) {
        if (const auto xml = gzipDecompress(get(xoppFile))) {
            put("xopp/all.xml", *xml);
        }
    }
    put("xopp/handmade.xml",
        "<?xml version=\"1.0\" standalone=\"no\"?>\n<xournal creator=\"Xournal++ 1.2.3\" fileversion=\"4\">\n<title>Xournal++ document - see https://github.com/xournalpp/xournalpp</title>\n"
        "<preview>iVBORw0KGgo=</preview>\n"
        "<page width=\"595.27559100\" height=\"841.88976400\">\n<background type=\"solid\" color=\"#ffffffff\" style=\"graph\" config=\"m1=40,rm=1\"/>\n"
        "<layer name=\"Layer 1\">\n"
        "<stroke tool=\"pen\" ts=\"0\" fn=\"\" color=\"#3333ccff\" width=\"1.41000000 1.2 1.3 1.1\" capStyle=\"round\">100 100 110 105 120 111 130 118</stroke>\n"
        "<stroke tool=\"highlighter\" color=\"#ffff007f\" width=\"8.5\" fill=\"60\" capStyle=\"butt\">10 10 20 20 30 10</stroke>\n"
        "<stroke tool=\"pen\" color=\"#000000ff\" width=\"2\" style=\"cust: 4 2 1 2\" capStyle=\"square\">10 50 200 50</stroke>\n"
        "<stroke tool=\"pen\" color=\"red\" width=\"2\" style=\"dashdot\" fill=\"128\">10 60 200 60 100 90</stroke>\n"
        "<stroke tool=\"eraser\" color=\"#ffffffff\" width=\"9\">10 70 200 70</stroke>\n"
        "<text font=\"Sans Bold Italic\" size=\"14\" x=\"50.5\" y=\"300.25\" color=\"#008000ff\" ts=\"3\" fn=\"audio.mp3\">Text &amp; more\nlines</text>\n"
        "<image left=\"100\" top=\"400\" right=\"160\" bottom=\"440\">"
            + png.toBase64()
            + "</image>\n"
              "<teximage left=\"10\" top=\"500\" right=\"60\" bottom=\"520\" text=\"x^2\">"
            + png.toBase64()
            + "</teximage>\n"
              "</layer>\n<layer>\n<stroke tool=\"pen\" color=\"#000000ff\" width=\"1\">1 1 2 2</stroke>\n</layer>\n</page>\n"
              "<page width=\"100\" height=\"140\">\n<background type=\"pdf\" domain=\"attach\" filename=\"bg.pdf\" pageno=\"1ll\"/>\n<layer/>\n</page>\n"
              "<page width=\"100\" height=\"140\">\n<background type=\"pdf\" pageno=\"2ll\"/>\n<layer/>\n</page>\n"
              "<page width=\"200\" height=\"200\">\n<background type=\"pixmap\" domain=\"attach\" filename=\"bg.png\"/>\n<layer/>\n</page>\n"
              "<page width=\"200\" height=\"200\">\n<background type=\"solid\" color=\"blue\" style=\"isodotted\" config=\"r1=20\"/>\n<layer/>\n</page>\n"
              "</xournal>\n");

    // Recovery descriptions.
    Recovery::Info info;
    info.docName = QStringLiteral("Notes");
    info.original = QStringLiteral("/home/user/Notes.qink");
    info.written = QDateTime(QDate(2026, 12, 18), QTime(10, 11, 12, 345), QTimeZone::UTC);
    put("json/plain.json", info.toJson());
    info.fingerprint = Recovery::Fingerprint{1234, info.written, QByteArray::fromHex("00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff")};
    put("json/fingerprint.json", info.toJson());

    // Paper config strings (style, a line break, config).
    for (int i = 0; i < 8; ++i) {
        put(QStringLiteral("background/%1.txt").arg(i), QByteArray(styles[i]) + "\n" + configs[i]);
    }
    return 0;
}
