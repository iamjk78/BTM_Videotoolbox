#include "FrameZoomDialog.hpp"
#include <QVBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QScrollArea>

FrameZoomDialog::FrameZoomDialog(const QImage &image, const QString &title,
                                 QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(title);
    resize(900, 700);

    auto scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);

    m_imageLabel = new QLabel();
    m_imageLabel->setAlignment(Qt::AlignCenter);
    m_imageLabel->setStyleSheet("border: 1px solid #888; background-color: #f0f0f0;");
    scrollArea->setWidget(m_imageLabel);

    auto layout = new QVBoxLayout(this);
    layout->addWidget(scrollArea);

    if (!image.isNull()) {
        QPixmap pm = QPixmap::fromImage(image).scaledToWidth(800, Qt::SmoothTransformation);
        m_imageLabel->setPixmap(pm);
    } else {
        m_imageLabel->setText("—");
    }
}
