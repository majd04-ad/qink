// Review evidence for F-037 (QInk 1.0 review, commit 263abef). A Qt6::Test case, core only:
// add to tests/CMakeLists.txt with  qink_add_test(tst_f037_page_self_assignment QInkCore)
// Fails at 263abef: a page assigned to itself loses its elements.

#include "core/formats/qinkdoc.h"
#include "core/model/page.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"

#include <QTest>

#include <memory>

using namespace QInkDoc;

namespace
{
std::unique_ptr<Element> strokeAt(qreal x, qreal y)
{
    Stroke stroke;
    stroke.points << QPointF(x, y) << QPointF(x + 40, y + 10);
    stroke.pressures << 1.0 << 1.0;
    stroke.penWidth = 2.0;
    stroke.color = black;
    stroke.pattern = solidLinePattern;
    return stroke.clone();
}
}

class TestF037 : public QObject
{
    Q_OBJECT

private slots:
    void pageAssignedToItselfKeepsItsElements();
    void selectionAssignedToItselfKeepsItsElements();
};

void TestF037::pageAssignedToItselfKeepsItsElements()
{
    Page page;
    page.appendElement(strokeAt(10, 10));
    page.appendElement(strokeAt(20, 20));
    Page &same = page;
    page = same;
    QCOMPARE(page.elements().size(), size_t(2));
}

void TestF037::selectionAssignedToItselfKeepsItsElements()
{
    // Selection is a Page: its assignment goes through Page::operator=.
    Selection selection;
    selection.appendElement(strokeAt(10, 10));
    Selection &same = selection;
    selection = same;
    QCOMPARE(selection.elements().size(), size_t(1));
}

QTEST_MAIN(TestF037)
#include "tst_f037_page_self_assignment.moc"
