// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/input/tabletapplication.h"
#include <QCommandLineParser>
#include <QIcon>

int main(int argc, char *argv[])
{
    TabletApplication a(argc, argv);

    a.setWindowIcon(QIcon(":/QInk.png"));

    QCommandLineParser parser;

    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("files", QCoreApplication::translate("main", "Files to open, each in a window of its own."), "[files...]");

    parser.process(a);

    return a.run(parser.positionalArguments());
}
