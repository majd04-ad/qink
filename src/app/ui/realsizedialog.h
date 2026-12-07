// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef REALSIZEDIALOG_H
#define REALSIZEDIALOG_H

#include <QDialog>
#include <QPointer>
#include <QScreen>

class QSlider;

// Calibrates real size for the screen it is on (at first the one given): it shows a line of 10 cm as the screen reports its size, and
// a slider lengthens or shortens it until it matches a ruler held against the screen. OK keeps the
// correction for that screen (RealSize::setCalibration); Restore Defaults goes back to the report.
class RealSizeDialog : public QDialog
{
    Q_OBJECT
public:
    explicit RealSizeDialog(QScreen *screen, QWidget *parent = nullptr);

    // The line's length now, in logical pixels.
    qreal lineLength() const;

    void accept() override;

protected:
    void showEvent(QShowEvent *event) override;

private:
    // Calibrates this screen: its line and the calibration it has.
    void setScreen(QScreen *screen);
    // 10 cm in logical pixels, as the screen reports its size.
    qreal reportedLength() const;

    // The screen calibrated, gone if it is unplugged while the dialog is open.
    QPointer<QScreen> m_screen;
    QSlider *m_slider;
    QWidget *m_line;
};

#endif // REALSIZEDIALOG_H
