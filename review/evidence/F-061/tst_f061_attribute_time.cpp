// F-061: a start tag with very many attributes (or a root with very many namespace declarations)
// takes time with the square of their number, and Cancel is not seen until the tag is through.
// Links QInkCore. Add to tests/CMakeLists.txt with:
//   qink_add_test(tst_f061_attribute_time QInkCore)
#include "core/formats/gzip.h"
#include "core/formats/loadprogress.h"
#include "core/formats/xopp.h"
#include "core/model/document.h"

#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QtTest>

#include <chrono>
#include <thread>

using namespace QInkDoc;

namespace
{

// A .qink document (plain XML) whose first page element has count attributes QInk does not know.
QByteArray manyAttributes(int count)
{
    QByteArray attributes;
    for (int i = 0; i < count; ++i) {
        attributes += " a" + QByteArray::number(i, 36) + "=\"\"";
    }
    return "<?xml version=\"1.0\"?><QInk docversion=\"7\"><page width=\"100\" height=\"100\"" + attributes
        + "/><page width=\"100\" height=\"100\"/></QInk>";
}

// A .qink document whose root declares count namespaces, with count empty elements in a page.
QByteArray manyNamespaces(int count)
{
    QByteArray declarations, elements;
    for (int i = 0; i < count; ++i) {
        declarations += " xmlns:n" + QByteArray::number(i, 36) + "=\"u\"";
        elements += "<g/>";
    }
    return "<?xml version=\"1.0\"?><QInk docversion=\"7\"" + declarations + "><page width=\"100\" height=\"100\">" + elements
        + "</page><page width=\"100\" height=\"100\"/></QInk>";
}

// The same attributes on the first page of a Xournal++ document.
QByteArray manyAttributesXopp(int count)
{
    QByteArray attributes;
    for (int i = 0; i < count; ++i) {
        attributes += " a" + QByteArray::number(i, 36) + "=\"\"";
    }
    return "<?xml version=\"1.0\"?><xournal creator=\"x\" fileversion=\"4\"><page width=\"100\" height=\"100\"" + attributes
        + "><background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/><layer/></page></xournal>";
}

QString written(const QTemporaryDir &folder, const QString &name, const QByteArray &bytes)
{
    const QString path = folder.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) {
        return {};
    }
    return path;
}

}

class TstF061 : public QObject
{
    Q_OBJECT

private slots:
    void attributesOfOneElement();
    void namespacesOfTheRoot();
    void attributesInAXournalFile();
    void cancelWaitsForTheTag();
};

// Opens the gzip-compressed document made for count and for twice count, and compares the times.
template <typename Make, typename Open>
void compare(const char *what, int count, const QString &suffix, Make make, Open open)
{
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    qint64 times[2] = {0, 0};
    for (int i = 0; i < 2; ++i) {
        const int n = count << i;
        const QByteArray xml = make(n);
        const QByteArray packed = gzipCompress(xml);
        const QString path = written(folder, QString::number(n) + suffix, packed);
        QVERIFY(!path.isEmpty());
        QElapsedTimer timer;
        timer.start();
        const bool opened = open(path);
        times[i] = timer.elapsed();
        qInfo("%s: %d, file of %lld bytes (XML %lld bytes): %s after %lld ms", what, n, static_cast<long long>(packed.size()),
              static_cast<long long>(xml.size()), opened ? "opened" : "refused", static_cast<long long>(times[i]));
    }
    // Twice the input may take twice as long, with some room; four times as long is a square.
    QVERIFY2(times[1] < 3 * std::max<qint64>(times[0], 50),
             qPrintable(QStringLiteral("%1 ms for %2, %3 ms for twice as many").arg(times[0]).arg(count).arg(times[1])));
}

void TstF061::attributesOfOneElement()
{
    compare("attributes", 40000, QStringLiteral(".qink"), manyAttributes, [](const QString &path) {
        Document document;
        return document.loadQInk(path);
    });
}

void TstF061::namespacesOfTheRoot()
{
    compare("namespaces", 20000, QStringLiteral(".qink"), manyNamespaces, [](const QString &path) {
        Document document;
        return document.loadQInk(path);
    });
}

void TstF061::attributesInAXournalFile()
{
    compare("attributes (.xopp)", 40000, QStringLiteral(".xopp"), manyAttributesXopp, [](const QString &path) {
        Document document;
        XoppLosses losses;
        return loadXopp(document, path, losses);
    });
}

// Cancel pressed 200 ms into the opening is seen only when the reader comes out of the tag.
void TstF061::cancelWaitsForTheTag()
{
    const QByteArray xml = manyAttributes(60000);
    LoadProgress progress;
    QElapsedTimer timer;
    timer.start();
    qint64 cancelledAt = 0;
    std::thread user([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        cancelledAt = timer.elapsed();
        progress.cancel();
    });
    Document document;
    const bool opened = document.fromQInkXml(xml, QStringLiteral("many attributes"), {}, {}, {}, &progress);
    const qint64 returnedAt = timer.elapsed();
    user.join();
    qInfo("Cancel after %lld ms, reading came back after %lld ms (%s)", static_cast<long long>(cancelledAt), static_cast<long long>(returnedAt),
          opened ? "opened all the same" : "not opened");
    QVERIFY2(returnedAt - cancelledAt < 1000, qPrintable(QStringLiteral("reading went on for %1 ms after Cancel").arg(returnedAt - cancelledAt)));
}

QTEST_GUILESS_MAIN(TstF061)
#include "tst_f061_attribute_time.moc"
