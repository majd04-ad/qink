// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PAGESETTINGSDIALOG_H
#define PAGESETTINGSDIALOG_H

#include "app/ui/colorbutton.h"
#include "core/model/pagebackground.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QPageSize>
#include <QPushButton>
#include <QString>

class PageSettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PageSettingsDialog(const QSizeF &newPageSize,
                                const QColor &newBackgroundColor,
                                const QInkDoc::PageBackground &newBackground,
                                QWidget *parent = nullptr);
    // The page's own until changed; always one a page can have.
    QSizeF currentPageSize;
    QColor backgroundColor;
    // The paper chosen: the page's own until one of Xournal++'s is chosen, with the spacing and
    // line colour set here.
    QInkDoc::PageBackground background() const;
    // Whether the size and background are for every page, not just the current one.
    bool applyToAllPages() const;
    // For a page showing a PDF page: its size and paper come from the PDF, so the dialog only says
    // so, and changes nothing.
    void setPdfPage(bool pdfPage);

signals:

public slots:
    void textChanged();
    void standardPaperSizesComboChanged();
    void chooseBackgroundColor();
    void swapWidthHeight();
    // The line colour for pages of the background colour chosen (f1 on a light page, af1 on a dark
    // one); what choosing it with its button sets.
    void setLineColor(const QColor &color);

private:
    QVector<QSizeF> myStandardPageSizes;
    QVector<QString> myStandardPageSizeNames;

    QComboBox *standardPaperSizesComboBox;
    QLineEdit *widthLineEdit;
    QLineEdit *heightLineEdit;
    QPushButton *swapWidthHeightButton;
    ColorButton *colorButton;
    QComboBox *paperComboBox;
    QDoubleSpinBox *spacingSpinBox;
    ColorButton *lineColorButton;
    QInkDoc::PageBackground m_background;
    // Shows the paper's spacing and line colour, and which of them it has.
    void showPaper();
    void paperChanged(int index);
    void spacingChanged(double millimetres);
    void chooseLineColor();
    QCheckBox *applyToAllCheckBox;
    QLabel *pdfLabel;
    QLabel *sizeLabel; // shown while a size typed cannot be taken

    QPushButton *okButton;
    QPushButton *cancelButton;
};

#endif // PAGESETTINGSDIALOG_H
