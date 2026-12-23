// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef QINKDOC_H
#define QINKDOC_H

#include <QColor>
#include <QVector>

namespace QInkDoc
{

const QColor black = QColor(0, 0, 0);
const QColor blue = QColor(51, 51, 204);
const QColor red = QColor(255, 0, 0);
const QColor green = QColor(0, 128, 0);
const QColor gray = QColor(128, 128, 128);
const QColor lightblue = QColor(0, 192, 255);
const QColor lightgreen = QColor(0, 255, 0);
const QColor magenta = QColor(255, 0, 255);
const QColor orange = QColor(255, 128, 0);
const QColor yellow = QColor(255, 255, 0);
const QColor white = QColor(255, 255, 255);

const QVector<QString> standardColorNames = QVector<QString>() << "black"
                                                               << "blue"
                                                               << "red"
                                                               << "green"
                                                               << "gray"
                                                               << "lightblue"
                                                               << "lightgreen"
                                                               << "magenta"
                                                               << "orange"
                                                               << "yellow"
                                                               << "white";

const QVector<QColor> standardColors = QVector<QColor>()
    << QInkDoc::black << QInkDoc::blue << QInkDoc::red << QInkDoc::green << QInkDoc::gray << QInkDoc::lightblue << QInkDoc::lightgreen << QInkDoc::magenta
    << QInkDoc::orange << QInkDoc::yellow << QInkDoc::white;

const QVector<qreal> solidLinePattern = {1, 0};
const QVector<qreal> dashLinePattern = {6, 3};
const QVector<qreal> dashDotLinePattern = {6, 3, 0.5, 3};
const QVector<qreal> dotLinePattern = {0.5, 3};

// The pattern of these lengths, dash and gap by turns in pen widths: an odd number of them goes
// round twice, as in Xournal++ and SVG. Solid for lengths that make no pattern: none, one that is
// negative or no number, too many, or all together too short to be seen.
QVector<qreal> linePatternOf(QVector<qreal> lengths);

QString toARGB(QString rgba);
QString toRGBA(QString argb);
// The colour written #RRGGBBAA, #RRGGBB (opaque) or as one of the names above.
QColor stringToColor(QString colorString);

}

#endif // QINKDOC_H
