// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DRAGPICTURE_H
#define DRAGPICTURE_H

#include <QPixmap>
#include <QWidget>

// A picture of what is dragged, following the pen over the window: a child of the window, never a
// window of its own (which Wayland would place where it likes), and never in the way of the pen.
class DragPicture : public QWidget
{
    Q_OBJECT
public:
    explicit DragPicture(QWidget *window);

    // Shows the picture centred on a position in the window.
    void showAt(const QPixmap &picture, QPoint windowPos);
    void moveTo(QPoint windowPos);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    friend struct TestAccess; // the tests (tests/testaccess.h)

    QPixmap m_picture;
};

#endif // DRAGPICTURE_H
