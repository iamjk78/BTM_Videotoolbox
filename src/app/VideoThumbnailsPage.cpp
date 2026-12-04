#include "VideoThumbnailsPage.hpp"
#include "ToolbarStyle.hpp"
#include "ComboBoxStyle.hpp"
#include "OutputLocations.hpp"
#include "OutputLocationsDialog.hpp"
#include "VideoPlayerWidget.hpp"
#include "MetadataPanel.hpp"
#include "SimpleSlider.hpp"
#include "FrameZoomDialog.hpp"
#include "VideoThumbnailsHelpDialog.hpp"
#include "GuideOverlay.hpp"
#include "EncodeSessionRunner.hpp"
#include "ScrollToTopButton.hpp"
#include "SystemNotifier.hpp"
#include "FileHistory.hpp"
#include "../core/VideoMetadata.hpp"
#include "../core/VideoEncoderCommon.hpp"
#include "../core/FrameConverter.hpp"
#include "../core/ThumbnailGenerator.hpp"
#include "../core/PathIO.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPushButton>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QFrame>
#include <QFileDialog>
#include <QMessageBox>
#include <QScrollArea>
#include <QFileInfo>
#include <QDir>
#include <QSettings>
#include <QSignalBlocker>
#include <QListWidget>
#include <QIcon>
#include <QPixmap>
#include <algorithm>
#include <cstring>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastVideo/directory";

constexpr const char *kSettingsRotationKey = "videoThumbnails/rotation";
constexpr const char *kSettingsSizeKey = "videoThumbnails/size";
constexpr const char *kSettingsQualityKey = "videoThumbnails/quality";
constexpr const char *kSettingsOutputDirKey = "videoThumbnails/outputDir";
constexpr const char *kSettingsExistingFileKey = "videoThumbnails/existingFile";

constexpr int kDefaultRotationIndex = 0;      // Bez otočení
constexpr int kDefaultSizeIndex = 0;          // 351×200 — stejné jako VideoRobot, nejmenší
constexpr int kDefaultQualityIndex = 1;       // 75 — stejné jako VideoRobot
constexpr int kDefaultExistingFileIndex = 1;  // Přejmenovat (bezpečnější — nepřepíše cizí soubor)

constexpr int kQualityValues[] = {60, 75, 85, 95};

}  // namespace

VideoThumbnailsPage::VideoThumbnailsPage(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
    setupConnections();
}

void VideoThumbnailsPage::createLayout() {
    auto content = new QWidget;
    auto scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidget(content);

    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->addWidget(scrollArea);

    auto mainLayout = new QVBoxLayout(content);

    auto controlsLayout = new QHBoxLayout();
    controlsLayout->setSpacing(10);

    using namespace ToolbarStyle;

    m_backBtn = new QPushButton("← Zpět", this);
    m_backBtn->setStyleSheet(backBtnStyle);

    auto backGroup = makeIsland(this, backGroupFrameStyle);
    auto backGroupLayout = islandLayout(backGroup);
    backGroupLayout->addWidget(m_backBtn);

    auto divider = new QFrame(this);
    divider->setFrameShape(QFrame::VLine);
    divider->setStyleSheet("color: #d7d9dd;");

    auto openGroup = makeIsland(this);
    auto openGroupLayout = islandLayout(openGroup);

    m_openVideoBtn = new QPushButton("🎬 Vložit videa", this);
    m_openVideoBtn->setStyleSheet(groupBtnStyle);
    openGroupLayout->addWidget(m_openVideoBtn);

    auto playbackGroup = makeIsland(this);
    auto playbackGroupLayout = islandLayout(playbackGroup);

    m_playPauseBtn = new QPushButton("▶ Přehrát", this);
    m_stopBtn = new QPushButton("⏹ Zastavit", this);
    m_playPauseBtn->setStyleSheet(compactBtnStyle);
    m_stopBtn->setStyleSheet(compactStopBtnStyle);
    m_playPauseBtn->setEnabled(false);  // dokud není video načtené
    m_stopBtn->setEnabled(false);
    playbackGroupLayout->addWidget(m_playPauseBtn);
    playbackGroupLayout->addWidget(m_stopBtn);

    m_saveFrameBtn = new QPushButton("💾 Uložit snímek", this);
    m_saveFrameBtn->setStyleSheet(primaryBtnStyle);
    m_saveFrameBtn->setEnabled(false);  // dokud není vloženo aspoň jedno video

    auto primaryGroup = makeIsland(this, primaryGroupFrameStyle);
    auto primaryGroupLayout = islandLayout(primaryGroup);
    primaryGroupLayout->addWidget(m_saveFrameBtn);

    auto helpGroup = makeIsland(this);
    auto helpGroupLayout = islandLayout(helpGroup);

    m_guideBtn = new QPushButton("🧭 Průvodce", this);
    m_guideBtn->setStyleSheet(groupBtnStyle);
    m_guideBtn->setToolTip("Interaktivní průvodce — krok za krokem ukáže, jak nástroj použít");
    helpGroupLayout->addWidget(m_guideBtn);

    m_helpBtn = new QPushButton("❓ Nápověda", this);
    m_helpBtn->setStyleSheet(groupBtnStyle);
    helpGroupLayout->addWidget(m_helpBtn);

    controlsLayout->addWidget(backGroup, 0, Qt::AlignBottom);
    controlsLayout->addWidget(divider);
    controlsLayout->addWidget(openGroup, 0, Qt::AlignBottom);
    controlsLayout->addWidget(playbackGroup, 0, Qt::AlignBottom);
    controlsLayout->addWidget(primaryGroup, 0, Qt::AlignBottom);
    controlsLayout->addStretch();
    controlsLayout->addWidget(helpGroup, 0, Qt::AlignBottom);

    mainLayout->addLayout(controlsLayout);

    auto contentLayout = new QHBoxLayout();

    m_player = new VideoPlayerWidget(this);
    m_metadataPanel = new MetadataPanel(this);

    contentLayout->addWidget(m_player, 0, Qt::AlignTop);
    contentLayout->addWidget(m_metadataPanel, 1);

    mainLayout->addLayout(contentLayout);
    mainLayout->setAlignment(contentLayout, Qt::AlignLeft);
    m_metadataPanel->setVisible(false);

    // Seek slider — skrytý, dokud není video načtené, stejný vzor jako
    // ExploreVideoPage/ComparisonPage.
    m_seekRow = new QWidget(content);
    auto seekLayout = new QHBoxLayout(m_seekRow);
    seekLayout->setContentsMargins(0, 0, 0, 0);
    m_seekSlider = new SimpleSlider(this);
    m_seekSlider->setRange(0, 0);
    m_seekSlider->setMinimumHeight(30);
    seekLayout->addWidget(new QLabel("Pozice:", this));
    seekLayout->addWidget(m_seekSlider, 1);
    mainLayout->addWidget(m_seekRow);
    m_seekRow->setVisible(false);

    // Seznam vložených videí — klik přepne, které video se právě zobrazuje
    // a ukládá (viz switchActiveSource).
    m_sourceListContainer = new QWidget(content);
    auto sourceListLayout = new QVBoxLayout(m_sourceListContainer);
    sourceListLayout->setContentsMargins(0, 0, 0, 0);
    sourceListLayout->addWidget(new QLabel(
        "Vložená videa (klik na položku zobrazí a zpřístupní její název souboru)", this));

    m_sourceList = new QListWidget(this);
    m_sourceList->setIconSize(QSize(64, 64));
    m_sourceList->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_sourceList->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    sourceListLayout->addWidget(m_sourceList);

    auto removeRow = new QHBoxLayout();
    m_removeSourceBtn = new QPushButton("🗑 Odebrat vybrané", this);
    removeRow->addWidget(m_removeSourceBtn);
    removeRow->addStretch();
    sourceListLayout->addLayout(removeRow);

    mainLayout->addWidget(m_sourceListContainer);
    m_sourceListContainer->setVisible(false);

    // Nastavení uložení snímku — velikost/kvalita/cílová složka/politika
    // existujícího souboru jsou sdílené (platí pro to, co appka zrovna
    // ukládá), jen název souboru je vlastností konkrétního videa.
    m_settingsContainer = new QWidget(content);
    auto settingsContainerLayout = new QVBoxLayout(m_settingsContainer);
    settingsContainerLayout->setContentsMargins(0, 0, 0, 0);

    auto settingsGrid = new QGridLayout();
    settingsGrid->setHorizontalSpacing(12);
    settingsGrid->setVerticalSpacing(10);

    constexpr int kComboMinWidth = 190;

    m_rotationCombo = new QComboBox(this);
    m_rotationCombo->addItems({"Bez otočení", "Doleva", "Doprava", "180 stupňů"});
    applyComboDefaultHighlight(m_rotationCombo, kDefaultRotationIndex);
    m_rotationCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_rotationCombo, 0, 0);
    settingsGrid->addWidget(new QLabel("Otočení uloženého snímku", this), 0, 1);

    m_sizeCombo = new QComboBox(this);
    m_sizeCombo->addItems({"351×200 px", "527×300 px", "702×400 px", "Originální"});
    applyComboDefaultHighlight(m_sizeCombo, kDefaultSizeIndex);
    m_sizeCombo->setMinimumWidth(kComboMinWidth);
    m_sizeCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    settingsGrid->addWidget(m_sizeCombo, 1, 0);
    settingsGrid->addWidget(new QLabel("Velikost obrázku", this), 1, 1);

    m_qualityCombo = new QComboBox(this);
    m_qualityCombo->addItems({"60 (nižší kvalita, menší soubor)", "75",
                               "85", "95 (nejvyšší kvalita, větší soubor)"});
    applyComboDefaultHighlight(m_qualityCombo, kDefaultQualityIndex);
    m_qualityCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_qualityCombo, 2, 0);
    settingsGrid->addWidget(new QLabel("Kvalita JPEG", this), 2, 1);

    m_outputDirCombo = new QComboBox(this);
    m_outputDirCombo->setMinimumWidth(kComboMinWidth);
    OutputLocations::installLocationComboHighlighting(m_outputDirCombo);
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    settingsGrid->addWidget(m_outputDirCombo, 3, 0);
    settingsGrid->addWidget(new QLabel("Kam se uloží obrázek", this), 3, 1);
    m_manageLocationsBtn = new QPushButton("⚙ Spravovat umístění…", this);
    m_manageLocationsBtn->setStyleSheet(compactBtnStyle);
    settingsGrid->addWidget(m_manageLocationsBtn, 3, 2);

    m_existingFileCombo = new QComboBox(this);
    m_existingFileCombo->addItems({"Přepsat", "Přejmenovat"});
    applyComboDefaultHighlight(m_existingFileCombo, kDefaultExistingFileIndex);
    m_existingFileCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_existingFileCombo, 4, 0);
    settingsGrid->addWidget(new QLabel("Postup v případě existujícího názvu souboru", this), 4, 1);

    settingsGrid->setColumnStretch(1, 1);
    settingsContainerLayout->addLayout(settingsGrid);

    auto resetGroup = makeIsland(this);
    auto resetGroupLayout = islandLayout(resetGroup);

    m_resetSettingsBtn = new QPushButton("↺ Reset nastavení", this);
    m_resetSettingsBtn->setStyleSheet(groupBtnStyle);
    resetGroupLayout->addWidget(m_resetSettingsBtn);

    m_outputFileNameEdit = new QLineEdit(this);
    m_outputFileNameEdit->setMinimumWidth(220);
    m_existingFileWarningLabel = new QLabel(this);
    m_existingFileWarningLabel->setStyleSheet("color: #c0392b; font-size: 11px;");
    m_existingFileWarningLabel->setWordWrap(true);
    m_existingFileWarningLabel->setVisible(false);

    auto fileNameRow = new QHBoxLayout();
    fileNameRow->addWidget(resetGroup);
    fileNameRow->addSpacing(12);
    fileNameRow->addWidget(new QLabel("Název souboru", this));
    fileNameRow->addWidget(m_outputFileNameEdit);
    fileNameRow->addWidget(m_existingFileWarningLabel);
    fileNameRow->addStretch();
    settingsContainerLayout->addSpacing(10);
    settingsContainerLayout->addLayout(fileNameRow);

    mainLayout->addWidget(m_settingsContainer);
    m_settingsContainer->setVisible(false);

    auto filler = new QWidget(content);
    mainLayout->addWidget(filler, 1);

    new ScrollToTopButton(this, scrollArea);
}

void VideoThumbnailsPage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, &VideoThumbnailsPage::backRequested);
    connect(m_openVideoBtn, &QPushButton::clicked, this, &VideoThumbnailsPage::onAddVideos);
    connect(m_playPauseBtn, &QPushButton::clicked, this, &VideoThumbnailsPage::onPlayPause);
    connect(m_stopBtn, &QPushButton::clicked, this, &VideoThumbnailsPage::onStop);
    connect(m_guideBtn, &QPushButton::clicked, this, &VideoThumbnailsPage::startGuide);
    connect(m_helpBtn, &QPushButton::clicked, this, &VideoThumbnailsPage::onShowHelp);
    connect(m_removeSourceBtn, &QPushButton::clicked, this, &VideoThumbnailsPage::onRemoveSelectedSource);
    connect(m_sourceList, &QListWidget::itemClicked, this, &VideoThumbnailsPage::onSourceRowClicked);
    connect(m_saveFrameBtn, &QPushButton::clicked, this, &VideoThumbnailsPage::onSaveFrame);
    connect(m_resetSettingsBtn, &QPushButton::clicked, this, &VideoThumbnailsPage::onResetSettings);

    connect(m_player, &VideoPlayerWidget::clicked, this, [this] {
        if (!m_player->hasVideo()) {
            onAddVideos();
            return;
        }
        auto dlg = new FrameZoomDialog(m_player->currentFrameImage(), "Zoom — Video", this);
        dlg->exec();
        delete dlg;
    });
    connect(m_player, &VideoPlayerWidget::multipleFilesDropped, this,
        [this](const QStringList &remainingPaths) {
            m_pendingAddPaths += remainingPaths;
        });
    connect(m_player, &VideoPlayerWidget::errorOccurred, this, [this](const QString &e) {
        QMessageBox::warning(this, "Chyba — video", e);
        openNextPendingPath();
    });
    connect(m_player, &VideoPlayerWidget::videoOpening, this, [this] {
        m_metadataPanel->clear();
        m_metadataPanel->setVisible(false);
        m_playPauseBtn->setText("▶ Přehrát");
        m_isPlaying = false;
    });
    connect(m_player, &VideoPlayerWidget::playbackFinished, this, [this] {
        m_playPauseBtn->setText("▶ Přehrát");
        m_isPlaying = false;
    });
    connect(m_player, &VideoPlayerWidget::metadataLoaded, this, [this](const VideoMetadata &m) {
        m_metadataPanel->setMetadata(m);
        m_metadataPanel->setVisible(true);
        m_seekRow->setVisible(true);
        if (m.durationMs > 0) {
            m_seekSlider->setRange(0, static_cast<int>(m.durationMs));
        }
    });
    connect(m_player, &VideoPlayerWidget::videoOpened, this, [this] {
        const VideoMetadata meta = m_player->metadata();
        const QString path = QString::fromStdString(meta.filePath);

        const bool alreadyPresent = std::any_of(m_sources.begin(), m_sources.end(),
            [&](const ThumbnailSource &s) { return OutputPathResolver::samePath(s.path, path); });

        if (!alreadyPresent) {
            const bool wasEmpty = m_sources.empty();

            ThumbnailSource src;
            src.path = path;
            src.meta = meta;
            src.thumbnail = m_player->currentFrameImage().scaled(
                64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            src.rotationIndex = clampedComboSetting(m_rotationCombo, kSettingsRotationKey, kDefaultRotationIndex);
            src.outputFileName = QFileInfo(path).completeBaseName() + ".jpg";
            m_sources.push_back(std::move(src));
            refreshSourceList();
            m_sourceListContainer->setVisible(true);
            m_settingsContainer->setVisible(true);

            if (wasEmpty) {
                // Sdílené roletky obnovit z posledně použitých hodnot až
                // teď — dřív nebyly vidět, není co obnovovat.
                m_sizeCombo->setCurrentIndex(
                    clampedComboSetting(m_sizeCombo, kSettingsSizeKey, kDefaultSizeIndex));
                m_qualityCombo->setCurrentIndex(
                    clampedComboSetting(m_qualityCombo, kSettingsQualityKey, kDefaultQualityIndex));
                OutputLocations::populateOutputDirCombo(m_outputDirCombo,
                    OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
                m_existingFileCombo->setCurrentIndex(clampedComboSetting(
                    m_existingFileCombo, kSettingsExistingFileKey, kDefaultExistingFileIndex));
            }

            switchActiveSource(static_cast<int>(m_sources.size()) - 1);
            QSettings().setValue(kSettingsLastDirectoryKey, QFileInfo(path).absolutePath());
        }

        m_playPauseBtn->setEnabled(true);
        m_stopBtn->setEnabled(true);
        openNextPendingPath();
    });

    connect(m_player, &VideoPlayerWidget::positionChanged, this, [this](int64_t pos) {
        m_seekSlider->blockSignals(true);
        m_seekSlider->setValue(static_cast<int>(pos));
        m_seekSlider->blockSignals(false);

        const VideoMetadata m = m_player->metadata();
        if (m.fps > 0) {
            int frameNum = static_cast<int>(pos * m.fps / 1000.0 + 0.5) + 1;
            double seconds = pos / 1000.0;
            m_seekSlider->setInfoText(QString("Snímek: %1, Čas: %2 sekund")
                .arg(frameNum).arg(seconds, 0, 'f', 2));
        }
    });
    connect(m_seekSlider, &SimpleSlider::sliderMoved, this, [this](int timeMs) {
        m_player->seekToMs(static_cast<int64_t>(timeMs));
    });

    connect(m_rotationCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].rotationIndex = index;
        QSettings().setValue(kSettingsRotationKey, index);
        applyRotationPreview();
    });
    connect(m_sizeCombo, &QComboBox::currentIndexChanged, this, [](int index) {
        QSettings().setValue(kSettingsSizeKey, index);
    });
    connect(m_qualityCombo, &QComboBox::currentIndexChanged, this, [](int index) {
        QSettings().setValue(kSettingsQualityKey, index);
    });
    connect(m_outputDirCombo, &QComboBox::currentIndexChanged, this, [this](int) {
        QSettings().setValue(kSettingsOutputDirKey, m_outputDirCombo->currentData().toString());
        updateOutputConflictCheck();
    });
    connect(m_manageLocationsBtn, &QPushButton::clicked, this, &VideoThumbnailsPage::onManageOutputLocations);
    connect(m_existingFileCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        QSettings().setValue(kSettingsExistingFileKey, index);
        updateOutputConflictCheck();
    });

    connect(m_outputFileNameEdit, &QLineEdit::textChanged, this, [this] {
        if (m_activeIndex >= 0) {
            m_sources[static_cast<size_t>(m_activeIndex)].outputFileName = m_outputFileNameEdit->text();
        }
        updateOutputConflictCheck();
    });
    connect(m_outputFileNameEdit, &QLineEdit::editingFinished, this, [this] {
        const QString text = m_outputFileNameEdit->text().trimmed();
        if (!text.endsWith(".jpg", Qt::CaseInsensitive)) {
            m_outputFileNameEdit->setText(QFileInfo(text).completeBaseName() + ".jpg");
        }
    });
}

void VideoThumbnailsPage::onAddVideos() {
    const QString startDir = QSettings().value(kSettingsLastDirectoryKey).toString();
    QStringList filePaths = QFileDialog::getOpenFileNames(this,
        "Vybrat videa", startDir,
        "Video (*.mp4 *.mkv *.avi *.webm *.mov);;Všechny (*)");

    if (filePaths.isEmpty()) {
        return;
    }
    m_pendingAddPaths += filePaths.mid(1);
    m_player->openVideo(filePaths.first().toStdString());
}

void VideoThumbnailsPage::openNextPendingPath() {
    openNextPendingVideo(m_pendingAddPaths, m_player);
}

void VideoThumbnailsPage::refreshSourceList() {
    m_sourceList->clear();
    for (const auto &src : m_sources) {
        const QString summary = QString("%1  —  %2×%3, %4")
            .arg(QFileInfo(src.path).fileName())
            .arg(src.meta.width).arg(src.meta.height)
            .arg(QString::fromStdString(src.meta.durationString()));
        auto item = new QListWidgetItem(QIcon(QPixmap::fromImage(src.thumbnail)), summary);
        m_sourceList->addItem(item);
    }

    if (m_sourceList->count() > 0) {
        const int rowHeight = m_sourceList->sizeHintForRow(0);
        const int frame = 2 * m_sourceList->frameWidth();
        m_sourceList->setFixedHeight(rowHeight * m_sourceList->count() + frame + 4);
    }
}

void VideoThumbnailsPage::onSourceRowClicked(QListWidgetItem *item) {
    const int row = m_sourceList->row(item);
    if (row < 0 || static_cast<size_t>(row) >= m_sources.size()) {
        return;
    }
    switchActiveSource(row);
    m_player->openVideo(m_sources[static_cast<size_t>(row)].path.toStdString());
}

void VideoThumbnailsPage::onRemoveSelectedSource() {
    const int row = m_sourceList->currentRow();
    if (row < 0 || static_cast<size_t>(row) >= m_sources.size()) {
        return;
    }
    m_sources.erase(m_sources.begin() + row);

    if (m_sources.empty()) {
        clearSources();
        return;
    }
    refreshSourceList();
    const int newActive = std::min(row, static_cast<int>(m_sources.size()) - 1);
    switchActiveSource(newActive);
    m_player->openVideo(m_sources[static_cast<size_t>(newActive)].path.toStdString());
}

void VideoThumbnailsPage::clearSources() {
    m_sourceList->clear();
    m_sourceListContainer->setVisible(false);
    m_settingsContainer->setVisible(false);
    m_metadataPanel->setVisible(false);
    m_seekRow->setVisible(false);
    m_player->closeVideo();
    m_playPauseBtn->setEnabled(false);
    m_stopBtn->setEnabled(false);
    m_playPauseBtn->setText("▶ Přehrát");
    m_isPlaying = false;
    m_activeIndex = -1;
    updateOutputConflictCheck();
}

void VideoThumbnailsPage::switchActiveSource(int newIndex) {
    if (newIndex < 0 || static_cast<size_t>(newIndex) >= m_sources.size()) {
        m_activeIndex = -1;
        return;
    }
    m_activeIndex = newIndex;
    const ThumbnailSource &src = m_sources[static_cast<size_t>(newIndex)];

    { const QSignalBlocker b(m_rotationCombo); m_rotationCombo->setCurrentIndex(src.rotationIndex); }
    { const QSignalBlocker b(m_outputFileNameEdit); m_outputFileNameEdit->setText(src.outputFileName); }
    refreshComboDefaultHighlight(m_rotationCombo, kDefaultRotationIndex);

    applyRotationPreview();
    updateOutputConflictCheck();
}

void VideoThumbnailsPage::onResetSettings() {
    if (m_activeIndex < 0) {
        return;
    }
    ThumbnailSource &src = m_sources[static_cast<size_t>(m_activeIndex)];
    src.rotationIndex = kDefaultRotationIndex;
    src.outputFileName = QFileInfo(src.path).completeBaseName() + ".jpg";

    m_sizeCombo->setCurrentIndex(kDefaultSizeIndex);
    m_qualityCombo->setCurrentIndex(kDefaultQualityIndex);
    m_outputDirCombo->setCurrentIndex(m_outputDirCombo->findData(QString(OutputLocations::kDownloadsId)));
    m_existingFileCombo->setCurrentIndex(kDefaultExistingFileIndex);

    // Reset musí přepsat i zapamatované "naposledy použité" hodnoty
    // v QSettings — jinak by po restartu appky zůstaly staré (před
    // resetem nastavené) hodnoty místo výchozích. Combo signály výše
    // to zajistí jen tehdy, když se hodnota skutečně mění; m_rotationCombo
    // navíc jde přes switchActiveSource s QSignalBlockerem, takže signál
    // nevypálí vůbec.
    QSettings().setValue(kSettingsRotationKey, kDefaultRotationIndex);
    QSettings().setValue(kSettingsSizeKey, kDefaultSizeIndex);
    QSettings().setValue(kSettingsQualityKey, kDefaultQualityIndex);
    QSettings().setValue(kSettingsOutputDirKey, QString(OutputLocations::kDownloadsId));
    QSettings().setValue(kSettingsExistingFileKey, kDefaultExistingFileIndex);

    switchActiveSource(m_activeIndex);
}

void VideoThumbnailsPage::onManageOutputLocations() {
    const QString currentId = m_outputDirCombo->currentData().toString();
    OutputLocationsDialog dialog(this);
    dialog.exec();
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, currentId);
}

void VideoThumbnailsPage::onStop() {
    m_player->pause();
    m_player->seekToMs(0);
    m_playPauseBtn->setText("▶ Přehrát");
    m_isPlaying = false;
}

void VideoThumbnailsPage::onPlayPause() {
    if (m_isPlaying) {
        m_player->pause();
        m_playPauseBtn->setText("▶ Přehrát");
        m_isPlaying = false;
    } else {
        m_player->play();
        m_playPauseBtn->setText("⏸ Pozastavit");
        m_isPlaying = true;
    }
}

void VideoThumbnailsPage::applyRotationPreview() {
    int degrees = 0;
    switch (m_rotationCombo->currentIndex()) {
        case 1: degrees = -90; break;  // Doleva
        case 2: degrees = 90; break;   // Doprava
        case 3: degrees = 180; break;  // 180 stupňů
        default: degrees = 0; break;
    }
    m_player->setPreviewRotationDegrees(degrees);

    if (m_activeIndex < 0) {
        return;
    }
    const VideoMetadata &meta = m_sources[static_cast<size_t>(m_activeIndex)].meta;
    const bool swapDims = (degrees == 90 || degrees == -90);
    const int rotatedW = swapDims ? meta.height : meta.width;
    const int rotatedH = swapDims ? meta.width : meta.height;
    m_sizeCombo->setItemText(3, QString("Originální (%1×%2 px)").arg(rotatedW).arg(rotatedH));
    updateSizeComboLabels(rotatedW, rotatedH);
}

void VideoThumbnailsPage::updateSizeComboLabels(int sourceW, int sourceH) {
    // Žádná z položek 0–2 nemá vlastní jméno (číslo je jméno), takže se
    // celý text nahradí skutečným výsledkem — stejný vzor jako u ostatních
    // tří nástrojů s roletkou rozlišení.
    for (int index = 0; index <= 2; ++index) {
        int targetW = 0, targetH = 0;
        computeTargetSize(index, sourceW, sourceH, targetW, targetH);
        if (targetW <= 0 || targetH <= 0) {
            continue;
        }
        m_sizeCombo->setItemText(index, QString("%1×%2 px").arg(targetW).arg(targetH));
    }
}

void VideoThumbnailsPage::computeTargetSize(int sizeIndex, int sourceW, int sourceH,
                                            int &targetW, int &targetH) const {
    targetW = 0;
    targetH = 0;
    int boxW = 0, boxH = 0;
    switch (sizeIndex) {
        case 0: boxW = 351; boxH = 200; break;
        case 1: boxW = 527; boxH = 300; break;
        case 2: boxW = 702; boxH = 400; break;
        default: return;  // Originální — beze změny
    }
    // Box je definovaný na šířku — u zdroje NA VÝŠKU (po otočení, viz
    // volající) by se jinak využila jen výška boxu a šířka boxu (větší
    // rozměr) by se nikdy nedosáhla, viz konzultace s uživatelem.
    if (sourceH > sourceW) {
        std::swap(boxW, boxH);
    }
    VideoEncoderCommon::fitToBox(boxW, boxH, sourceW, sourceH, /*requireEven=*/false,
                                  targetW, targetH);
}

QString VideoThumbnailsPage::resolveOutputDir() const {
    return OutputLocations::pathForId(m_outputDirCombo->currentData().toString());
}

OutputPathResolver::Result VideoThumbnailsPage::resolveActiveOutput() const {
    if (m_activeIndex < 0) {
        return {};
    }
    const ThumbnailSource &src = m_sources[static_cast<size_t>(m_activeIndex)];

    OutputPathResolver::Request request;
    request.outputDir = resolveOutputDir();
    QString fileName = QFileInfo(src.outputFileName.trimmed()).fileName();
    if (!fileName.endsWith(".jpg", Qt::CaseInsensitive)) {
        fileName = QFileInfo(fileName).completeBaseName() + ".jpg";
    }
    request.fileName = fileName;
    request.policy = m_existingFileCombo->currentIndex() == 0
        ? OutputPathResolver::ExistingFilePolicy::Overwrite
        : OutputPathResolver::ExistingFilePolicy::Rename;
    // Zdroj je video (.mp4…), výstup vždy .jpg — kolize se zdrojem tu
    // reálně nehrozí, ale request se sestavuje stejně jako u ostatních
    // nástrojů, ať je to jednotné a odolné i vůči budoucím změnám.
    request.sourcePath = src.path;

    return OutputPathResolver::resolve(request);
}

void VideoThumbnailsPage::updateOutputConflictCheck() {
    m_existingFileWarningLabel->setVisible(false);
    m_hasBlockingConflict = false;

    if (m_activeIndex < 0) {
        m_saveFrameBtn->setEnabled(false);
        return;
    }

    // Nedostupná cílová složka je blokující stejně jako kolize cest —
    // ať uživatel vidí důvod hned, ne až po kliknutí na Uložit snímek.
    const QString outputDir = resolveOutputDir();
    if (outputDir.isEmpty() || !QDir(outputDir).exists()) {
        m_hasBlockingConflict = true;
        m_saveFrameBtn->setEnabled(false);
        m_existingFileWarningLabel->setText("Cílová složka není dostupná:\n" + outputDir);
        m_existingFileWarningLabel->setVisible(true);
        return;
    }

    const auto result = resolveActiveOutput();
    m_hasBlockingConflict = result.isBlocking();
    m_saveFrameBtn->setEnabled(!m_hasBlockingConflict);

    if (m_hasBlockingConflict) {
        m_existingFileWarningLabel->setText(result.message);
        m_existingFileWarningLabel->setVisible(true);
    } else if (result.status == OutputPathResolver::Status::Renamed) {
        m_sources[static_cast<size_t>(m_activeIndex)].outputFileName = result.fileName;
        const QSignalBlocker blocker(m_outputFileNameEdit);
        m_outputFileNameEdit->setText(result.fileName);
        m_existingFileWarningLabel->setText(result.message);
        m_existingFileWarningLabel->setVisible(true);
    } else if (result.status == OutputPathResolver::Status::WillOverwrite) {
        m_existingFileWarningLabel->setText(result.message);
        m_existingFileWarningLabel->setVisible(true);
    }
}

void VideoThumbnailsPage::onSaveFrame() {
    if (m_activeIndex < 0) {
        return;
    }

    // Stejná kontrola jako v ostatních nástrojích — bez ní by uživatel
    // u nedostupné složky (odpojený síťový disk, odebrané vlastní
    // umístění) dostal zavádějící hlášku o oprávněních až od zápisu.
    const QString outputDir = resolveOutputDir();
    if (outputDir.isEmpty() || !QDir(outputDir).exists()) {
        QMessageBox::warning(this, "Uložit snímek",
            "Cílová složka není dostupná:\n" + outputDir);
        return;
    }

    QImage frame = m_player->currentFrameImage();
    if (frame.isNull()) {
        QMessageBox::warning(this, "Uložit snímek", "Není k dispozici žádný zobrazený snímek.");
        return;
    }

    int targetW = 0, targetH = 0;
    computeTargetSize(m_sizeCombo->currentIndex(), frame.width(), frame.height(), targetW, targetH);
    if (targetW > 0 && targetH > 0) {
        frame = frame.scaled(targetW, targetH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    frame = frame.convertToFormat(QImage::Format_RGBA8888);

    FrameConverter::RgbaImage rgba;
    rgba.width = frame.width();
    rgba.height = frame.height();
    rgba.pixels.resize(static_cast<size_t>(rgba.width) * static_cast<size_t>(rgba.height) * 4);
    for (int y = 0; y < rgba.height; ++y) {
        std::memcpy(rgba.pixels.data() + static_cast<size_t>(y) * static_cast<size_t>(rgba.width) * 4,
                    frame.constScanLine(y), static_cast<size_t>(rgba.width) * 4);
    }

    const int quality = kQualityValues[std::clamp(m_qualityCombo->currentIndex(), 0,
        static_cast<int>(std::size(kQualityValues)) - 1)];
    const std::vector<uint8_t> jpegBytes = ThumbnailGenerator::encodeJpeg(rgba, quality);
    if (jpegBytes.empty()) {
        QMessageBox::warning(this, "Uložit snímek", "Nepodařilo se zakódovat snímek do JPEG.");
        return;
    }

    const auto result = resolveActiveOutput();
    if (result.isBlocking()) {
        QMessageBox::warning(this, "Uložit snímek", result.message);
        return;
    }

    if (!PathIO::writeFile(result.path.toStdString(), jpegBytes.data(), jpegBytes.size())) {
        QMessageBox::warning(this, "Uložit snímek",
            "Zápis souboru na disk selhal (zkontrolujte oprávnění/volné místo).");
        return;
    }

    m_sources[static_cast<size_t>(m_activeIndex)].outputFileName = result.fileName;
    {
        const QSignalBlocker blocker(m_outputFileNameEdit);
        m_outputFileNameEdit->setText(result.fileName);
    }

    FileHistory::addEntry(result.path, "Náhledy videa");
    SystemNotifier::notify("BTM Videotoolbox",
        ("Snímek uložen: " + result.fileName).toStdString());
    if (QSettings().value(EncodeSession::kOpenFolderAfterCreateSettingsKey, true).toBool()) {
        EncodeSession::revealInFileManager(result.path);
    }
}

void VideoThumbnailsPage::startGuide() {
    std::vector<GuideStep> steps;
    steps.push_back({.title = "Náhledy videa",
        .text = "Nástroj vybere z videa <b>konkrétní snímek</b> a uloží ho jako samostatný obrázek JPEG — "
                "typicky jako náhledovou dlaždici nebo plakát k videu. Uložení je okamžitá akce, bez fronty. "
                "Průvodce vás provede celým postupem — kdykoli ho můžete ukončit tlačítkem <b>Zavřít</b> nebo klávesou Esc."});
    steps.push_back({.title = "Vložení videí",
        .text = "Videa vložíte tlačítkem <b>Vložit videa</b> (jde vybrat víc souborů najednou) "
                "nebo je přetáhnete myší do plochy náhledu.",
        .target = [this] { return static_cast<QWidget *>(m_openVideoBtn); }});
    steps.push_back({.title = "Vložte video",
        .text = "Vložte do plochy náhledu aspoň jedno video — kliknutím do plochy nebo přetažením souboru. "
                "Pokud video po ruce nemáte, můžete průvodce ukončit tlačítkem <b>Zavřít</b>.",
        .target = [this] { return static_cast<QWidget *>(m_player); },
        .ready = [this] { return !m_sources.empty(); },
        .waitHint = "Průvodce pokračuje sám, jakmile je v seznamu aspoň jedno video.",
        .autoAdvance = true,
        .allowInteraction = true});
    steps.push_back({.title = "Seznam videí",
        .text = "Tady jsou všechna vložená videa. Kliknutím na položku se video zobrazí v náhledu "
                "a zpřístupní se jeho vlastní název výstupního souboru; tlačítkem <b>Odebrat vybrané</b> ho ze seznamu odstraníte.",
        .target = [this] { return static_cast<QWidget *>(m_sourceListContainer); }});
    steps.push_back({.title = "Přehrávání",
        .text = "Tlačítky <b>Přehrát/Pozastavit</b> a <b>Zastavit</b> video přehrajete. "
                "Zastavit přehrávání pozastaví a přetočí zpátky na začátek.",
        .target = [this] { return m_playPauseBtn->parentWidget(); }});
    steps.push_back({.title = "Výběr snímku",
        .text = "Posuvníkem <b>Pozice</b> najdete snímek, který chcete uložit — ukládá se snímek, "
                "který je právě v náhledu.",
        .target = [this] { return static_cast<QWidget *>(m_seekRow); }});
    steps.push_back({.title = "Otočení snímku",
        .text = "Otočí náhled i uložený snímek zároveň (doleva, doprava, nebo o 180 stupňů). "
                "Video samo se nemění, appka ho jen tak zobrazí a uloží.",
        .target = [this] { return static_cast<QWidget *>(m_rotationCombo); }});
    steps.push_back({.title = "Velikost obrázku",
        .text = "Cílový rámeček, do kterého se snímek zmenší — poměr stran se zachová, nic se neroztáhne ani neořízne. "
                "Roletka ukazuje skutečný výsledný rozměr pro aktuální video. <b>Originální</b> uloží snímek v rozlišení videa. "
                "Výchozí <b>351×200 px</b> odpovídá nástroji VideoRobot.",
        .target = [this] { return static_cast<QWidget *>(m_sizeCombo); }});
    steps.push_back({.title = "Kvalita JPEG",
        .text = "Míra komprese výstupu — vyšší číslo znamená lepší kvalitu za cenu většího souboru. "
                "Výchozí <b>75</b> odpovídá nástroji VideoRobot.",
        .target = [this] { return static_cast<QWidget *>(m_qualityCombo); }});
    steps.push_back({.title = "Kam se obrázek uloží",
        .text = "Cílová složka (Downloads nebo vlastní umístění, která si přidáte tlačítkem "
                "<b>Spravovat umístění…</b>).",
        .target = [this] { return static_cast<QWidget *>(m_outputDirCombo); }});
    steps.push_back({.title = "Existující soubor",
        .text = "Co se stane, když v cílové složce už soubor stejného jména je: <b>Přepsat</b> ho nahradí, "
                "<b>Přejmenovat</b> je bezpečnější — nikdy nezahodí cizí soubor.",
        .target = [this] { return static_cast<QWidget *>(m_existingFileCombo); }});
    steps.push_back({.title = "Název souboru",
        .text = "Název výstupního souboru si můžete ručně upravit. Koncovka <b>.jpg</b> se doplní automaticky, "
                "pokud ji nenapíšete. Každé video v seznamu má svůj vlastní název.",
        .target = [this] { return static_cast<QWidget *>(m_outputFileNameEdit); }});
    steps.push_back({.title = "Uložení snímku",
        .text = "Tlačítko <b>Uložit snímek</b> rovnou vytvoří hotový soubor v cílové složce.",
        .target = [this] { return static_cast<QWidget *>(m_saveFrameBtn); }});
    steps.push_back({.title = "To je vše",
        .text = "Podrobný popis všech voleb najdete v <b>Nápovědě</b>, a průvodce si můžete kdykoli pustit znovu "
                "tlačítkem <b>Průvodce</b>.",
        .target = [this] { return m_helpBtn->parentWidget(); }});

    auto *guide = new GuideOverlay(this, std::move(steps));
    guide->start();
}

void VideoThumbnailsPage::onShowHelp() {
    VideoThumbnailsHelpDialog dlg(this);
    dlg.exec();
}
