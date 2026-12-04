#include "ImageDropWidget.hpp"
#include <QLabel>
#include <QPainter>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QResizeEvent>
#include <QMouseEvent>
#include <QFileInfo>
#include <QUrl>
#include <QImageReader>
#include <QTransform>

bool ImageDropWidget::isImageFile(const QString &path) {
    // Zeptáme se přímo Qt, jaké formáty umí přečíst (JPEG, PNG, BMP, GIF,
    // TIFF, WebP a další podle nainstalovaných pluginů) — místo ručně
    // psaného seznamu, který by se musel udržovat a mohl by zapomenout
    // na běžný formát.
    static const QList<QByteArray> supported = QImageReader::supportedImageFormats();
    return supported.contains(QFileInfo(path).suffix().toLower().toUtf8());
}

ImageDropWidget::ImageDropWidget(QWidget *parent)
    : QWidget(parent)
{
    // Pevná velikost v poměru 16:9 — neroste ani nesmršťuje se s oknem
    // appky (stejná hodnota jako VideoPlayerWidget::VideoPlayerWidget, ať
    // mají náhled obrázku a náhled videa vždy stejný tvar i velikost).
    setFixedSize(400, 225);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setAcceptDrops(true);

    m_overlayLabel = new QLabel(this);
    m_overlayLabel->setAlignment(Qt::AlignCenter);
    m_overlayLabel->setWordWrap(true);
    updateOverlay();
}

void ImageDropWidget::openImage(const std::string &filePath) {
    emit imageOpening();

    // Explicitně vypnuté auto-otočení podle EXIF — video se má vytvořit
    // přesně z pixelů tak, jak jsou v souboru uložené, bez ohledu na to,
    // co říká EXIF orientace (viz task #16). Prostý konstruktor QImage(QString)
    // by EXIF orientaci potichu aplikoval sám.
    QImageReader reader(QString::fromStdString(filePath));
    reader.setAutoTransform(false);
    QImage img = reader.read();
    if (img.isNull()) {
        emit errorOccurred("Nepodařilo se načíst obrázek.");
        return;
    }

    m_image = img;
    m_filePath = QString::fromStdString(filePath);
    m_rotationDegrees = 0;  // náhledové otočení se pro nový obrázek nastaví znovu zvenčí
    updateOverlay();
    update();
    emit imageOpened();
}

void ImageDropWidget::clearImage() {
    m_image = QImage();
    m_filePath.clear();
    m_rotationDegrees = 0;
    updateOverlay();
    update();
}

void ImageDropWidget::setRotationDegrees(int degrees) {
    if (m_rotationDegrees == degrees) {
        return;
    }
    m_rotationDegrees = degrees;
    update();
}

QImage ImageDropWidget::displayImage() const {
    if (m_image.isNull() || m_rotationDegrees == 0) {
        return m_image;
    }
    QTransform t;
    t.rotate(m_rotationDegrees);
    return m_image.transformed(t, Qt::SmoothTransformation);
}

QImage ImageDropWidget::currentImage() const {
    return displayImage();
}

void ImageDropWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), QColor("#1a1a1a"));

    const QImage img = displayImage();
    if (img.isNull()) {
        return;
    }

    // Zachovat poměr stran, vycentrovat.
    QSize scaled = img.size().scaled(size(), Qt::KeepAspectRatio);
    QRect target(QPoint(0, 0), scaled);
    target.moveCenter(rect().center());
    p.drawImage(target, img);
}

void ImageDropWidget::dragEnterEvent(QDragEnterEvent *event) {
    if (!event->mimeData()->hasUrls()) {
        return;
    }
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile() && isImageFile(url.toLocalFile())) {
            event->acceptProposedAction();
            m_dragActive = true;
            updateOverlay();
            return;
        }
    }
}

void ImageDropWidget::dragLeaveEvent(QDragLeaveEvent *event) {
    Q_UNUSED(event);
    m_dragActive = false;
    updateOverlay();
}

void ImageDropWidget::dropEvent(QDropEvent *event) {
    m_dragActive = false;

    QStringList validPaths;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile() && isImageFile(url.toLocalFile())) {
            validPaths << url.toLocalFile();
        }
    }
    if (validPaths.isEmpty()) {
        updateOverlay();
        return;
    }

    event->acceptProposedAction();
    openImage(validPaths.takeFirst().toStdString());  // otevře + updateOverlay
    if (!validPaths.isEmpty()) {
        emit multipleFilesDropped(validPaths);
    }
}

void ImageDropWidget::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    if (m_overlayLabel) {
        m_overlayLabel->setGeometry(rect());
    }
}

void ImageDropWidget::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        emit clicked();
    }
    QWidget::mousePressEvent(event);
}

void ImageDropWidget::updateOverlay() {
    if (!m_overlayLabel) {
        return;
    }
    m_overlayLabel->setGeometry(rect());

    const bool showHint = !hasImage() || m_dragActive;
    m_overlayLabel->setVisible(showHint);
    if (!showHint) {
        return;
    }

    if (m_dragActive) {
        m_overlayLabel->setText("⤵  Pusť obrázek sem");
        m_overlayLabel->setStyleSheet(
            "QLabel { color: #ffffff; font-size: 18px; font-weight: bold;"
            " background-color: rgba(40, 110, 200, 160);"
            " border: 3px dashed #9ecbff; }");
    } else {
        m_overlayLabel->setText("Přetáhni sem obrázek\nnebo použij tlačítko nahoře, nebo klikni sem");
        m_overlayLabel->setStyleSheet(
            "QLabel { color: #cccccc; font-size: 15px;"
            " background-color: rgba(0, 0, 0, 0);"
            " border: 2px dashed #555; }");
    }
    m_overlayLabel->raise();
}
