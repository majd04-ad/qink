// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/realsizedialog.h"
#include "app/canvas/realsize.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <functional>

namespace
{
// The slider's values are the calibration in thousandths: a step lengthens the line by a tenth
// of a millimetre.
constexpr int Scale = 1000;

// The line, 10 cm long with a tick at each centimetre, longer at 0, 5 and 10.
class RulerLine : public QWidget
{
public:
    RulerLine(std::function<qreal()> length, qreal longest, QWidget *parent)
        : QWidget(parent)
        , m_length(std::move(length))
    {
        setLongest(longest);
        setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    }

    // Room for the line at its longest.
    void setLongest(qreal longest)
    {
        setMinimumSize(qCeil(longest) + 2 * Margin, 40);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(palette().color(QPalette::WindowText), 1.0, Qt::SolidLine, Qt::FlatCap));
        const qreal length = m_length();
        const qreal y = height() / 2.0;
        painter.drawLine(QPointF(Margin, y), QPointF(Margin + length, y));
        for (int cm = 0; cm <= 10; ++cm) {
            const qreal x = Margin + length * cm / 10.0;
            const qreal tick = (cm % 5 == 0) ? 12.0 : 6.0;
            painter.drawLine(QPointF(x, y - tick), QPointF(x, y));
        }
    }

private:
    static constexpr int Margin = 12;
    std::function<qreal()> m_length;
};
}

RealSizeDialog::RealSizeDialog(QScreen *screen, QWidget *parent)
    : QDialog(parent)
    , m_screen(screen)
{
    setWindowTitle(tr("Calibrate Real Size"));
    auto layout = new QVBoxLayout(this);

    auto text = new QLabel(tr("Hold a ruler against the screen, and move the slider until the line is 10 cm long. "
                              "QInk keeps the correction for this screen."),
                           this);
    text->setWordWrap(true);
    layout->addWidget(text);

    m_slider = new QSlider(Qt::Horizontal, this);
    m_slider->setSingleStep(1);
    m_slider->setPageStep(10);
    m_line = new RulerLine(
        [this] {
            return lineLength();
        },
        0,
        this);
    layout->addWidget(m_line);
    layout->addWidget(m_slider);
    connect(m_slider, &QSlider::valueChanged, m_line, qOverload<>(&QWidget::update));
    setScreen(screen);

    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &RealSizeDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &RealSizeDialog::reject);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, m_slider, [this] {
        m_slider->setValue(Scale);
    });
    layout->addWidget(buttons);
}

void RealSizeDialog::setScreen(QScreen *screen)
{
    m_screen = screen;
    if (!screen) {
        return;
    }
    // Up to twice the reported length, as far as it fits on the screen.
    const qreal fits = 0.9 * screen->availableGeometry().width() / reportedLength();
    const int maximum = std::clamp(qFloor(fits * Scale), Scale, 2 * Scale);
    m_slider->setRange(Scale / 2, maximum);
    m_slider->setValue(qRound(RealSize::calibration(screen) * Scale));
    static_cast<RulerLine *>(m_line)->setLongest(reportedLength() * maximum / Scale);
    m_line->update();
}

void RealSizeDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    // The screen calibrated is the one the dialog is on, which the system chooses and the user may
    // change by moving it; unplugged, the system moves the dialog to another.
    connect(windowHandle(), &QWindow::screenChanged, this, &RealSizeDialog::setScreen, Qt::UniqueConnection);
    if (windowHandle()->screen() != m_screen) {
        setScreen(windowHandle()->screen());
    }
}

qreal RealSizeDialog::reportedLength() const
{
    return m_screen ? RealSize::pixelsPerInch(m_screen->physicalDotsPerInch()) * 100.0 / 25.4 : 0.0;
}

qreal RealSizeDialog::lineLength() const
{
    return reportedLength() * m_slider->value() / Scale;
}

void RealSizeDialog::accept()
{
    if (m_screen) {
        RealSize::setCalibration(m_screen, qreal(m_slider->value()) / Scale);
    }
    QDialog::accept();
}
