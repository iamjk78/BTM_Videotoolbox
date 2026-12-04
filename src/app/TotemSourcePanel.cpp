#include "TotemSourcePanel.hpp"
#include "ImageDropWidget.hpp"
#include "ToolbarStyle.hpp"
#include "VideoPlayerWidget.hpp"
#include <QFileInfo>
#include <algorithm>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStackedLayout>
#include <QVBoxLayout>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastTotemTest/directory";
}

TotemSourcePanel::TotemSourcePanel(const QString &title, int requiredWidth, int requiredHeight,
                                   QWidget *parent)
    : QWidget(parent), m_requiredWidth(requiredWidth), m_requiredHeight(requiredHeight)
{
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    // Nadpis + vlastní tlačítko plochy (u plochy s obsahem slouží k výměně souboru).
    auto titleRow = new QHBoxLayout();
    auto titleLabel = new QLabel(title, this);
    titleLabel->setStyleSheet("font-size: 14px; font-weight: 700;");
    auto openBtn = new QPushButton("📁 Vložit soubor", this);
    openBtn->setStyleSheet(ToolbarStyle::groupBtnStyle);
    connect(openBtn, &QPushButton::clicked, this, &TotemSourcePanel::openRequested);
    titleRow->addWidget(titleLabel);
    titleRow->addStretch(1);
    titleRow->addWidget(openBtn);
    layout->addLayout(titleRow);

    // Video a obrázek sdílejí stejné místo, vždy je vidět jen ten, který je
    // aktuálně vložený. Drop řeší stránka (obě plochy mají vlastní příjem
    // vypnutý) — jedna plocha by jinak odmítla soubor druhého typu.
    m_player = new VideoPlayerWidget(this);
    m_imageDrop = new ImageDropWidget(this);
    m_player->setEmptyHintText(QString("Přetáhni sem obrázek nebo video %1×%2 px\n"
                                       "nebo klikni sem").arg(m_requiredWidth).arg(m_requiredHeight));
    m_player->setAcceptDrops(false);
    m_imageDrop->setAcceptDrops(false);

    auto sourceHolder = new QWidget(this);
    m_sourceStack = new QStackedLayout(sourceHolder);
    m_sourceStack->setContentsMargins(0, 0, 0, 0);
    m_sourceStack->addWidget(m_player);
    m_sourceStack->addWidget(m_imageDrop);
    layout->addWidget(sourceHolder, 0, Qt::AlignLeft);

    m_infoLabel = new QLabel(this);
    m_infoLabel->setVisible(false);
    layout->addWidget(m_infoLabel);

    // Klik na prázdnou plochu otevře soubor; s obsahem nedělá nic.
    connect(m_player, &VideoPlayerWidget::clicked, this, [this] {
        if (!m_player->hasVideo()) {
            emit openRequested();
        }
    });
    connect(m_imageDrop, &ImageDropWidget::clicked, this, [this] {
        if (!m_imageDrop->hasImage()) {
            emit openRequested();
        }
    });

    connect(m_player, &VideoPlayerWidget::errorOccurred, this, [this](const QString &e) {
        QMessageBox::warning(this, "Chyba — video", e);
    });
    connect(m_imageDrop, &ImageDropWidget::errorOccurred, this, [this](const QString &e) {
        QMessageBox::warning(this, "Chyba — obrázek", e);
    });

    connect(m_player, &VideoPlayerWidget::videoOpened, this, [this] {
        const VideoMetadata meta = m_player->metadata();
        const QString path = QString::fromStdString(meta.filePath);
        if (!acceptResolution(meta.width, meta.height, QFileInfo(path).fileName())) {
            m_player->closeVideo();
            clearSource();
            return;
        }
        m_imageDrop->clearImage();
        m_sourceStack->setCurrentWidget(m_player);
        showSourceInfo(QFileInfo(path).fileName(), meta.width, meta.height,
                       QString("Video, %1").arg(QString::fromStdString(meta.durationString())));
        m_durationMs = meta.durationMs > 0 ? meta.durationMs : 0;
        m_hasContent = true;
        m_hasVideo = true;
        QSettings().setValue(kSettingsLastDirectoryKey, QFileInfo(path).absolutePath());
        emit contentChanged();
        emit frameChanged(m_player->currentFrameImage());
    });

    connect(m_imageDrop, &ImageDropWidget::imageOpened, this, [this] {
        const QImage image = m_imageDrop->currentImage();
        const QString path = m_imageDrop->currentFilePath();
        const QString fileName = QFileInfo(path).fileName();
        if (!acceptResolution(image.width(), image.height(), fileName)) {
            clearSource();
            return;
        }
        m_player->pause();
        m_player->closeVideo();
        m_playing = false;
        m_sourceStack->setCurrentWidget(m_imageDrop);
        showSourceInfo(fileName, image.width(), image.height(), "Obrázek");
        m_durationMs = 0;
        m_hasContent = true;
        m_hasVideo = false;
        QSettings().setValue(kSettingsLastDirectoryKey, QFileInfo(path).absolutePath());
        emit contentChanged();
        emit frameChanged(image);
    });

    connect(m_player, &VideoPlayerWidget::positionChanged, this, [this](int64_t pos) {
        emit positionChanged(pos, m_player->metadata().fps);
        emit frameChanged(m_player->currentFrameImage());
    });
    connect(m_player, &VideoPlayerWidget::playbackFinished, this, [this] {
        m_playing = false;
        emit playbackFinished();
    });
}

void TotemSourcePanel::setDisplayWidth(int width) {
    const QSize size(width, width * 9 / 16);
    m_player->setFixedSize(size);
    m_imageDrop->setFixedSize(size);
}

void TotemSourcePanel::openPath(const QString &path) {
    // Nový zdroj nahrazuje předchozí — přehrávání starého se zastaví hned.
    m_player->pause();
    m_playing = false;

    if (VideoPlayerWidget::isVideoFile(path)) {
        m_player->openVideo(path.toStdString());
    } else {
        m_imageDrop->openImage(path.toStdString());
    }
}

void TotemSourcePanel::play() {
    if (!m_hasVideo) {
        return;
    }
    m_player->play();
    m_playing = true;
}

void TotemSourcePanel::pause() {
    m_player->pause();
    m_playing = false;
}

QString TotemSourcePanel::filePath() const {
    if (!m_hasContent) return {};
    return m_hasVideo ? QString::fromStdString(m_player->metadata().filePath)
                      : m_imageDrop->currentFilePath();
}

QImage TotemSourcePanel::sourceImage() const {
    return (m_hasContent && !m_hasVideo) ? m_imageDrop->currentImage() : QImage();
}

void TotemSourcePanel::seekToMs(int64_t ms) {
    if (m_hasVideo) {
        m_player->seekToMs(std::min(ms, m_durationMs));
    }
}

void TotemSourcePanel::stop() {
    if (!m_hasVideo) {
        return;
    }
    pause();
    m_player->seekToMs(0);
}

bool TotemSourcePanel::acceptResolution(int width, int height, const QString &fileName) {
    if (width == m_requiredWidth && height == m_requiredHeight) {
        return true;
    }
    QMessageBox::information(this, "Vložit soubor",
        QString("Soubor \"%1\" má rozlišení %2×%3 px, ale nástroj vyžaduje přesně "
                "%4×%5 px. Soubor nebyl přijat.")
            .arg(fileName).arg(width).arg(height).arg(m_requiredWidth).arg(m_requiredHeight));
    return false;
}

void TotemSourcePanel::showSourceInfo(const QString &fileName, int width, int height, const QString &type) {
    m_infoLabel->setText(QString("Název: %1\nRozlišení: %2×%3 px\nTyp: %4")
        .arg(fileName).arg(width).arg(height).arg(type));
    m_infoLabel->setVisible(true);
}

void TotemSourcePanel::clearSource() {
    // Odmítnutý soubor už stihl nahradit předchozí zdroj v přehrávači/ploše,
    // takže plocha skončí prázdná.
    m_imageDrop->clearImage();
    m_sourceStack->setCurrentWidget(m_player);
    m_infoLabel->setVisible(false);
    m_durationMs = 0;
    m_hasContent = false;
    m_hasVideo = false;
    m_playing = false;
    emit contentChanged();
    emit frameChanged(QImage());
}
