#include "ZoomDialog.hpp"
#include <QVBoxLayout>
#include <QPixmap>
#include <QScrollArea>

ZoomDialog::ZoomDialog(const std::vector<uint8_t> &jpegGray,
                       const std::vector<uint8_t> &jpegRed,
                       const QString &title,
                       QWidget *parent)
    : QDialog(parent), m_showRed(true)
{
    setWindowTitle(title);
    resize(900, 700);

    // Scroll area pro velké obrázky
    auto scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);

    // Obrázek
    m_imageLabel = new QLabel();
    m_imageLabel->setAlignment(Qt::AlignCenter);
    m_imageLabel->setStyleSheet("border: 1px solid #888; background-color: #f0f0f0;");
    scrollArea->setWidget(m_imageLabel);

    auto layout = new QVBoxLayout(this);
    layout->addWidget(scrollArea);

    // Načti a rovnou zmenši na cílovou šířku — škáluje se jen jednou, ne při
    // každém bliknutí (blikání pak jen prohazuje hotové pixmapy).
    auto loadScaled = [](const std::vector<uint8_t> &jpeg) -> QPixmap {
        QPixmap pm;
        if (!jpeg.empty()) {
            pm.loadFromData(jpeg.data(), static_cast<uint>(jpeg.size()), "JPEG");
            pm = pm.scaledToWidth(800, Qt::SmoothTransformation);
        }
        return pm;
    };

    m_imageGray = loadScaled(jpegGray);
    m_imageRed = loadScaled(jpegRed);

    m_imageLabel->setPixmap(m_imageRed);

    // Timer na blikání
    m_blinkTimer = new QTimer(this);
    connect(m_blinkTimer, &QTimer::timeout, this, &ZoomDialog::onBlinkTimer);
    m_blinkTimer->start(500);  // Blikání každých 500ms (red/gray)
}

ZoomDialog::~ZoomDialog() {
    if (m_blinkTimer) {
        m_blinkTimer->stop();
    }
}

void ZoomDialog::onBlinkTimer() {
    m_showRed = !m_showRed;
    m_imageLabel->setPixmap(m_showRed ? m_imageRed : m_imageGray);
}
