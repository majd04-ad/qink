// F-048, second part: a picture whose matrix flattens it (determinant 0, as a file may say, F-018)
// makes the Xournal++ export convert "not a number" to int, which is undefined behaviour, and the
// picture is missing from the export. Links QInkCore. Add to tests/CMakeLists.txt with:
//   qink_add_test(tst_f048_flat_matrix QInkCore)
// and build with -fsanitize=undefined to see the report. flat_matrix.qink lies beside this file.
#include "core/formats/xopp.h"
#include "core/model/document.h"
#include "core/model/image.h"

#include <QTemporaryDir>
#include <QtTest>

using namespace QInkDoc;

class TstF048Flat : public QObject
{
    Q_OBJECT

private slots:
    void exportingAFlattenedPicture();
};

void TstF048Flat::exportingAFlattenedPicture()
{
    Document document;
    QVERIFY(document.loadQInk(QFINDTESTDATA("flat_matrix.qink")));
    QCOMPARE(document.pages.size(), 1);
    QCOMPARE(document.pages.front().elements().size(), size_t(1));
    const auto *picture = dynamic_cast<const Image *>(document.pages.front().elements().front().get());
    QVERIFY(picture && !picture->m_image.isNull());
    qInfo() << "picture of" << picture->m_image.size() << "with determinant" << picture->m_transform.determinant();

    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const QString path = folder.filePath(QStringLiteral("flat.xopp"));
    XoppLosses losses;
    QVERIFY(saveXopp(document, path, losses)); // UBSan: xopp.cpp:691, "... outside the range of representable values of type 'int'"
    qInfo() << "export said it lost" << losses.size() << "kinds of things";

    Document back;
    XoppLosses importLosses;
    QVERIFY(loadXopp(back, path, importLosses));
    size_t pictures = 0;
    for (const auto &element : back.pages.front().elements()) {
        const auto *image = dynamic_cast<const Image *>(element.get());
        pictures += image && !image->m_image.isNull() ? 1 : 0;
    }
    // Either the picture is in the export, or the export says that it could not write it.
    QVERIFY2(pictures == 1 || !losses.empty(), "the picture is not in the exported file, and the export reported no loss");
}

QTEST_MAIN(TstF048Flat)
#include "tst_f048_flat_matrix.moc"
