// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/input/tabletapplication.h"
#include "app/ui/mainwindow.h"
#include <QCommandLineParser>
#include <QMessageBox>

int main(int argc, char *argv[])
{
    TabletApplication a(argc, argv);

    a.setWindowIcon(QIcon(":/QInk.png"));

    QCommandLineParser parser;

    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("file", QCoreApplication::translate("main", "File to open."));

    parser.process(a);

    const QStringList args = parser.positionalArguments();

    MainWindow *w = new MainWindow();
    a.mainWindows.append(w);

    // Shown first, so that what opening the file asks has a window to belong to.
    w->show();
    if (args.size() == 1) {
        if (!w->loadFile(args.at(0)) && !w->wasCancelled()) {
            QMessageBox errMsgBox;
            errMsgBox.setText("Couldn't open file");
            errMsgBox.exec();
        }
    }
    w->updateGUI();
    MainWindow::offerRecovery(w);

    return a.exec();
}
