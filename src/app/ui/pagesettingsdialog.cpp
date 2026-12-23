// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/pagesettingsdialog.h"
#include "core/model/page.h"

#include <QColorDialog>
#include <QDoubleValidator>
#include <QFormLayout>
#include <QLocale>
#include <QPageSize>
#include <QSignalBlocker>

#include <algorithm>

PageSettingsDialog::PageSettingsDialog(const QSizeF &newPageSize,
                                       const QColor &newBackgroundColor,
                                       const QInkDoc::PageBackground &newBackground,
                                       QWidget *parent)
    : QDialog(parent)
    , m_background(newBackground)
{
    backgroundColor = newBackgroundColor;

    standardPaperSizesComboBox = new QComboBox(this);

    myStandardPageSizes << QPageSize(QPageSize::A0).sizePoints() << QPageSize(QPageSize::A1).sizePoints() << QPageSize(QPageSize::A2).sizePoints()
                        << QPageSize(QPageSize::A3).sizePoints() << QPageSize(QPageSize::A4).sizePoints() << QPageSize(QPageSize::A5).sizePoints()
                        << QPageSize(QPageSize::A6).sizePoints() << QPageSize(QPageSize::Letter).sizePoints();
    myStandardPageSizeNames << QPageSize(QPageSize::A0).name() << QPageSize(QPageSize::A1).name() << QPageSize(QPageSize::A2).name()
                            << QPageSize(QPageSize::A3).name() << QPageSize(QPageSize::A4).name() << QPageSize(QPageSize::A5).name()
                            << QPageSize(QPageSize::A6).name() << QPageSize(QPageSize::Letter).name();
    int I = myStandardPageSizes.size();
    for (int i = 0; i < I; ++i) {
        QSizeF tmpSize = myStandardPageSizes[i];
        tmpSize = QSizeF(tmpSize.height(), tmpSize.width());
        QString tmpName = myStandardPageSizeNames[i];
        tmpName.prepend("landscape ");
        myStandardPageSizes.append(tmpSize);
        myStandardPageSizeNames.append(tmpName);
    }

    myStandardPageSizes.append(QSize(1, 1));
    myStandardPageSizeNames.append(tr("Custom"));

    int index;
    for (index = 0; index < myStandardPageSizes.size(); ++index) {
        standardPaperSizesComboBox->addItem(myStandardPageSizeNames[index], index);
    }
    connect(standardPaperSizesComboBox, &QComboBox::currentIndexChanged, this, &PageSettingsDialog::standardPaperSizesComboChanged);

    // From 1 point to the largest page a PDF can have, 200 inches, written with a dot as the sizes
    // are shown and read.
    auto validator = new QDoubleValidator(QInkDoc::Page::MinSide, QInkDoc::Page::MaxSide, 3, this);
    validator->setNotation(QDoubleValidator::StandardNotation);
    validator->setLocale(QLocale::c());

    widthLineEdit = new QLineEdit(this);
    widthLineEdit->setObjectName(QStringLiteral("width"));
    widthLineEdit->setValidator(validator);
    connect(widthLineEdit, &QLineEdit::textChanged, this, &PageSettingsDialog::textChanged);

    heightLineEdit = new QLineEdit(this);
    heightLineEdit->setObjectName(QStringLiteral("height"));
    heightLineEdit->setValidator(validator);
    connect(heightLineEdit, &QLineEdit::textChanged, this, &PageSettingsDialog::textChanged);

    swapWidthHeightButton = new QPushButton(tr("Swap width and height"), this);
    connect(swapWidthHeightButton, &QAbstractButton::clicked, this, &PageSettingsDialog::swapWidthHeight);

    sizeLabel = new QLabel(tr("Width and height can be from %1 to %2 points.").arg(QInkDoc::Page::MinSide).arg(QInkDoc::Page::MaxSide), this);
    sizeLabel->setObjectName(QStringLiteral("sizeHint"));
    sizeLabel->setWordWrap(true);
    sizeLabel->hide();

    colorButton = new ColorButton();
    colorButton->setObjectName(QStringLiteral("backgroundColor"));
    colorButton->setColor(backgroundColor);
    connect(colorButton, &ColorButton::clicked, this, &PageSettingsDialog::chooseBackgroundColor);

    // Xournal++'s papers, by its names: the page's own, or the first of its style when its settings
    // are none of them.
    paperComboBox = new QComboBox(this);
    paperComboBox->setObjectName(QStringLiteral("paper"));
    const QList<QInkDoc::PageBackground::Entry> &entries = QInkDoc::PageBackground::xournalEntries();
    int exact = -1;
    int sameStyle = -1;
    for (int i = 0; i < entries.size(); ++i) {
        paperComboBox->addItem(QString::fromUtf8(entries.at(i).name));
        if (exact < 0 && entries.at(i).background == m_background) {
            exact = i;
        }
        if (sameStyle < 0 && entries.at(i).background.style == m_background.style) {
            sameStyle = i;
        }
    }
    paperComboBox->setCurrentIndex(exact >= 0 ? exact : std::max(sameStyle, 0));
    connect(paperComboBox, &QComboBox::currentIndexChanged, this, &PageSettingsDialog::paperChanged);

    spacingSpinBox = new QDoubleSpinBox(this);
    spacingSpinBox->setObjectName(QStringLiteral("spacing"));
    spacingSpinBox->setRange(2.0, 100.0); // closer dots, some 60000 a page, take long to draw
    spacingSpinBox->setDecimals(1);
    spacingSpinBox->setSingleStep(0.5);
    spacingSpinBox->setSuffix(tr(" mm"));
    connect(spacingSpinBox, &QDoubleSpinBox::valueChanged, this, &PageSettingsDialog::spacingChanged);

    lineColorButton = new ColorButton();
    lineColorButton->setObjectName(QStringLiteral("lineColor"));
    connect(lineColorButton, &ColorButton::clicked, this, &PageSettingsDialog::chooseLineColor);
    showPaper();

    okButton = new QPushButton(tr("OK"), this);
    okButton->setDefault(true);
    cancelButton = new QPushButton(tr("Cancel"), this);

    applyToAllCheckBox = new QCheckBox(tr("Apply to all pages"), this);
    applyToAllCheckBox->setObjectName(QStringLiteral("applyToAll"));
    applyToAllCheckBox->setChecked(false);

    pdfLabel = new QLabel(tr("This page shows a PDF page: its size and paper come from the PDF."), this);
    pdfLabel->setWordWrap(true);
    pdfLabel->hide();

    QFormLayout *formLayout = new QFormLayout;
    formLayout->addRow(pdfLabel);
    formLayout->addRow(tr("Standard paper sizes:"), standardPaperSizesComboBox);
    formLayout->addRow(tr("&Width (pt):"), widthLineEdit);
    formLayout->addRow(tr("&Height (pt):"), heightLineEdit);
    formLayout->addRow(sizeLabel);
    formLayout->addRow(tr("Orientation:"), swapWidthHeightButton);
    formLayout->addRow(tr("Background Color:"), colorButton);
    formLayout->addRow(tr("&Paper:"), paperComboBox);
    formLayout->addRow(tr("&Spacing:"), spacingSpinBox);
    formLayout->addRow(tr("Line Color:"), lineColorButton);
    formLayout->addWidget(applyToAllCheckBox);
    formLayout->addRow(okButton, cancelButton);

    setLayout(formLayout);

    setWindowTitle(tr("Page Settings"));

    widthLineEdit->setText(QString::number(newPageSize.width()));
    heightLineEdit->setText(QString::number(newPageSize.height()));
    currentPageSize = newPageSize; // unless changed: the fields round it

    connect(cancelButton, &QAbstractButton::clicked, this, &PageSettingsDialog::reject);
    connect(okButton, &QAbstractButton::clicked, this, &PageSettingsDialog::accept);
}

bool PageSettingsDialog::applyToAllPages() const
{
    return applyToAllCheckBox->isChecked();
}

void PageSettingsDialog::textChanged()
{
    // A validator lets what may still become a number in its range be typed, and holds back no
    // button: a size is taken, and the dialog closed with OK, only once both are in the range.
    const bool acceptable = widthLineEdit->hasAcceptableInput() && heightLineEdit->hasAcceptableInput();
    sizeLabel->setVisible(!acceptable);
    okButton->setEnabled(acceptable);
    if (!acceptable) {
        return;
    }
    qreal width = widthLineEdit->text().toDouble();
    qreal height = heightLineEdit->text().toDouble();
    currentPageSize = QSizeF(width, height);

    bool foundPageSize = false;
    int index = 0;
    for (index = 0; index < myStandardPageSizes.size(); ++index) {
        if (width == myStandardPageSizes[index].width() && height == myStandardPageSizes[index].height()) {
            foundPageSize = true;
            break;
        }
    }
    standardPaperSizesComboBox->blockSignals(true);
    if (foundPageSize) {
        standardPaperSizesComboBox->setCurrentIndex(index);
    } else {
        standardPaperSizesComboBox->setCurrentIndex(standardPaperSizesComboBox->count() - 1);
    }
    standardPaperSizesComboBox->blockSignals(false);
}

void PageSettingsDialog::standardPaperSizesComboChanged()
{
    if (standardPaperSizesComboBox->currentIndex() != myStandardPageSizes.size() - 1) {
        QSizeF tmpPageSize = myStandardPageSizes[standardPaperSizesComboBox->currentIndex()];
        widthLineEdit->setText(QString::number(tmpPageSize.width()));
        heightLineEdit->setText(QString::number(tmpPageSize.height()));
    }
}

void PageSettingsDialog::chooseBackgroundColor()
{
    const QColor newBackgroundColor = QColorDialog::getColor(backgroundColor, this);
    if (newBackgroundColor.isValid()) {
        backgroundColor = newBackgroundColor;
        colorButton->setColor(backgroundColor);
        showPaper(); // a dark page has its own line colour
    }
}

QInkDoc::PageBackground PageSettingsDialog::background() const
{
    return m_background;
}

void PageSettingsDialog::showPaper()
{
    using Style = QInkDoc::PageBackground::Style;
    const bool hasSpacing = m_background.spacing() > 0.0; // not plain or staves
    spacingSpinBox->setEnabled(hasSpacing);
    lineColorButton->setEnabled(m_background.style != Style::Plain);
    const QSignalBlocker blocker(spacingSpinBox);
    spacingSpinBox->setValue(hasSpacing ? m_background.spacing() * 25.4 / 72.0 : spacingSpinBox->minimum());
    lineColorButton->setColor(m_background.lineColor(backgroundColor));
}

void PageSettingsDialog::paperChanged(int index)
{
    const QList<QInkDoc::PageBackground::Entry> &entries = QInkDoc::PageBackground::xournalEntries();
    if (index >= 0 && index < entries.size()) {
        m_background = entries.at(index).background;
        showPaper();
    }
}

void PageSettingsDialog::spacingChanged(double millimetres)
{
    m_background.setSpacing(millimetres * 72.0 / 25.4);
}

void PageSettingsDialog::chooseLineColor()
{
    const QColor color = QColorDialog::getColor(m_background.lineColor(backgroundColor), this);
    if (color.isValid()) {
        setLineColor(color);
    }
}

void PageSettingsDialog::setLineColor(const QColor &color)
{
    m_background.setLineColor(color, backgroundColor);
    lineColorButton->setColor(color);
}

void PageSettingsDialog::swapWidthHeight()
{
    QString width = widthLineEdit->text();
    QString height = heightLineEdit->text();

    widthLineEdit->blockSignals(true);

    widthLineEdit->setText(height);
    heightLineEdit->setText(width);

    widthLineEdit->blockSignals(false);
}

void PageSettingsDialog::setPdfPage(bool pdfPage)
{
    pdfLabel->setVisible(pdfPage);
    if (pdfPage) {
        sizeLabel->hide();
        okButton->setEnabled(true);
    }
    for (QWidget *widget : std::initializer_list<QWidget *>{standardPaperSizesComboBox,
                                                            widthLineEdit,
                                                            heightLineEdit,
                                                            swapWidthHeightButton,
                                                            colorButton,
                                                            paperComboBox,
                                                            spacingSpinBox,
                                                            lineColorButton,
                                                            applyToAllCheckBox}) {
        widget->setEnabled(!pdfPage);
    }
}
