#include "VideoToGifPage.hpp"
#include "ToolbarStyle.hpp"
#include "ComboBoxStyle.hpp"
#include "OutputLocations.hpp"
#include "OutputLocationsDialog.hpp"
#include "VideoPlayerWidget.hpp"
#include "MetadataPanel.hpp"
#include "FrameZoomDialog.hpp"
#include "GifWorker.hpp"
#include "../core/GifEncoder.hpp"
#include "EncodeSessionRunner.hpp"
#include "QueueDialog.hpp"
#include "GifHelpDialog.hpp"
#include "GuideOverlay.hpp"
#include <QSpinBox>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QDialog>
#include "ScrollToTopButton.hpp"
#include "../core/VideoMetadata.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPushButton>
#include <QComboBox>
#include <QLabel>
#include <QFrame>
#include <QFileDialog>
#include <QMessageBox>
#include <QScrollArea>
#include <QListWidget>
#include <QIcon>
#include <QPixmap>
#include <QFileInfo>
#include <QDir>
#include <QSettings>
#include <QThread>
#include <QProcess>
#include <QDesktopServices>
#include <QUrl>
#include "DockProgress.hpp"
#include "SystemNotifier.hpp"
#include "FileHistory.hpp"
#include <memory>
#include <algorithm>
#include <cmath>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastVideo/directory";

constexpr const char *kSettingsRotationKey = "videoToGif/rotation";
constexpr const char *kSettingsFpsKey = "videoToGif/fps";
constexpr const char *kSettingsWidthKey = "videoToGif/width";
constexpr const char *kSettingsCustomWidthKey = "videoToGif/customWidth";
constexpr const char *kSettingsCustomHeightKey = "videoToGif/customHeight";
constexpr const char *kSettingsOutputDirKey = "videoToGif/outputDir";
constexpr const char *kSettingsExistingFileKey = "videoToGif/existingFile";

constexpr int kDefaultRotationIndex = 0;     // Bez otočení
constexpr int kDefaultFpsIndex = 1;          // 10 fps — stejné jako MP4_to_gif.py
constexpr int kDefaultWidthIndex = 1;        // 300 px — stejné jako MP4_to_gif.py
constexpr int kDefaultExistingFileIndex = 1; // Přejmenovat (bezpečnější — nepřepíše cizí soubor)

constexpr int kFpsValues[] = {5, 10, 15, 20};
constexpr int kWidthValues[] = {200, 300, 480, 640};
constexpr int kCustomWidthIndex = 4;         // poslední položka roletky: "Vlastní zadání"
constexpr int kMinCustomSize = 16;
constexpr int kMaxCustomSize = 8192;

// Text volby "Vlastní zadání" — se zadanými rozměry, nebo výzva, dokud nejsou zadané.
QString customSizeText(int width, int height) {
    return width > 0 && height > 0 ? QString("Vlastní zadání: %1 × %2 px").arg(width).arg(height)
                                   : QString("Vlastní zadání…");
}

}

VideoToGifPage::VideoToGifPage(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
    setupConnections();
}

void VideoToGifPage::createLayout() {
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
    controlsLayout->setSpacing(6);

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

    m_addVideosBtn = new QPushButton("📁 Přidat videa", this);
    m_addVideosBtn->setStyleSheet(groupBtnStyle);
    openGroupLayout->addWidget(m_addVideosBtn);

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

    m_createGifsBtn = new QPushButton("🎞️ Vytvořit GIFy", this);
    m_createGifsBtn->setStyleSheet(primaryBtnStyle);
    m_createGifsBtn->setEnabled(false);  // dokud není aspoň 1 video

    auto primaryGroup = makeIsland(this, primaryGroupFrameStyle);
    auto primaryGroupLayout = islandLayout(primaryGroup);
    primaryGroupLayout->addWidget(m_createGifsBtn);

    auto queueContainer = new QWidget(this);
    auto queueContainerLayout = new QVBoxLayout(queueContainer);
    queueContainerLayout->setContentsMargins(0, 0, 0, 0);
    queueContainerLayout->setSpacing(2);

    auto queueLabel = new QLabel("Fronta úkolů", this);
    queueLabel->setStyleSheet("font-size: 10px; color: #8a8f98; font-weight: 600;");
    queueLabel->setAlignment(Qt::AlignHCenter);
    queueContainerLayout->addWidget(queueLabel);

    auto queueGroup = makeIsland(this);
    auto queueGroupLayout = islandLayout(queueGroup);

    m_addToQueueBtn = new QPushButton("➕ Přidat", this);
    m_addToQueueBtn->setStyleSheet(compactBtnStyle);
    m_addToQueueBtn->setEnabled(false);
    queueGroupLayout->addWidget(m_addToQueueBtn);

    m_showQueueBtn = new QPushButton("📋 Zobrazit", this);
    m_showQueueBtn->setStyleSheet(compactBtnStyle);
    m_showQueueBtn->setEnabled(false);
    queueGroupLayout->addWidget(m_showQueueBtn);

    queueContainerLayout->addWidget(queueGroup);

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
    controlsLayout->addWidget(queueContainer, 0, Qt::AlignBottom);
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
    m_metadataPanel->setVisible(false);  // dokud není video načtené

    // Seznam přidaných videí — stejný vzor jako VideoMergePage::m_sourceList,
    // ale bez kontroly shodného rozlišení (výstupy jsou nezávislé GIFy).
    m_sourceListContainer = new QWidget(content);
    auto sourceListLayout = new QVBoxLayout(m_sourceListContainer);
    sourceListLayout->setContentsMargins(0, 0, 0, 0);
    sourceListLayout->addWidget(new QLabel("Videa k převodu na GIF (klik na položku ji přehraje)", this));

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
    settingsGrid->addWidget(new QLabel("Otočení GIFu", this), 0, 1);

    m_fpsCombo = new QComboBox(this);
    m_fpsCombo->addItems({"5 fps", "10 fps", "15 fps", "20 fps"});
    applyComboDefaultHighlight(m_fpsCombo, kDefaultFpsIndex);
    m_fpsCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_fpsCombo, 1, 0);
    settingsGrid->addWidget(new QLabel("Snímková frekvence GIFu (fps)", this), 1, 1);

    m_widthCombo = new QComboBox(this);
    m_widthCombo->addItems({"200 px", "300 px", "480 px", "640 px", customSizeText(0, 0)});
    applyComboDefaultHighlight(m_widthCombo, kDefaultWidthIndex);
    m_widthCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_widthCombo, 2, 0);
    settingsGrid->addWidget(new QLabel("Velikost GIFu (předvolby: šířka, výška se dopočítá)", this), 2, 1);

    m_outputDirCombo = new QComboBox(this);
    m_outputDirCombo->setMinimumWidth(kComboMinWidth);
    OutputLocations::installLocationComboHighlighting(m_outputDirCombo);
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    settingsGrid->addWidget(m_outputDirCombo, 3, 0);
    settingsGrid->addWidget(new QLabel("Kam se uloží GIFy", this), 3, 1);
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

    m_existingFileWarningLabel = new QLabel(this);
    m_existingFileWarningLabel->setStyleSheet("color: #c0392b; font-size: 11px;");
    m_existingFileWarningLabel->setWordWrap(true);
    m_existingFileWarningLabel->setVisible(false);

    auto resetRow = new QHBoxLayout();
    resetRow->addWidget(resetGroup);
    resetRow->addSpacing(12);
    resetRow->addWidget(m_existingFileWarningLabel);
    resetRow->addStretch();
    settingsContainerLayout->addSpacing(10);
    settingsContainerLayout->addLayout(resetRow);

    mainLayout->addWidget(m_settingsContainer);
    m_settingsContainer->setVisible(false);

    auto filler = new QWidget(content);
    mainLayout->addWidget(filler, 1);

    new ScrollToTopButton(this, scrollArea);
}

void VideoToGifPage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, &VideoToGifPage::backRequested);
    connect(m_addVideosBtn, &QPushButton::clicked, this, &VideoToGifPage::onAddVideos);
    connect(m_playPauseBtn, &QPushButton::clicked, this, &VideoToGifPage::onPlayPause);
    connect(m_stopBtn, &QPushButton::clicked, this, &VideoToGifPage::onStop);
    connect(m_guideBtn, &QPushButton::clicked, this, &VideoToGifPage::startGuide);
    connect(m_helpBtn, &QPushButton::clicked, this, &VideoToGifPage::onShowHelp);
    connect(m_removeSourceBtn, &QPushButton::clicked, this, &VideoToGifPage::onRemoveSelectedSource);
    connect(m_sourceList, &QListWidget::itemClicked, this, &VideoToGifPage::onSourceRowClicked);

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
        updatePlaybackControlsState();  // načtení selhalo — video není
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
    });
    connect(m_player, &VideoPlayerWidget::videoOpened, this, [this] {
        const VideoMetadata meta = m_player->metadata();
        const QString path = QString::fromStdString(meta.filePath);

        // Klik na už přidanou položku v seznamu znovu otevře stejnou cestu
        // do náhledu (jen přehrání), nesmí se ale přidat podruhé.
        const bool alreadyPresent = std::any_of(m_sources.begin(), m_sources.end(),
            [&](const GifSource &s) { return OutputPathResolver::samePath(s.path, path); });

        if (!alreadyPresent) {
            GifSource src;
            src.path = path;
            src.meta = meta;
            src.thumbnail = m_player->currentFrameImage().scaled(
                64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            m_sources.push_back(src);
            refreshSourceList();
            m_sourceListContainer->setVisible(true);

            m_settingsContainer->setVisible(true);
            restoreComboSettings();
            applyRotationPreview();
            updateOutputConflictCheck();
            QSettings().setValue(kSettingsLastDirectoryKey, QFileInfo(path).absolutePath());
        }

        updatePlaybackControlsState();
        openNextPendingPath();
    });

    connect(m_rotationCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            saveComboSetting(kSettingsRotationKey, index);
            applyRotationPreview();
        });
    connect(m_fpsCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) { saveComboSetting(kSettingsFpsKey, index); });
    connect(m_widthCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index == kCustomWidthIndex) return;  // uloží se až po zadání rozměrů (viz activated níže)
        m_lastWidthIndex = index;
        saveComboSetting(kSettingsWidthKey, index);
    });
    // activated: dialog se otevře i při opětovném výběru téže položky a jen na akci uživatele.
    connect(m_widthCombo, &QComboBox::activated, this, [this](int index) {
        if (index != kCustomWidthIndex) return;
        int width = m_customWidth > 0 ? m_customWidth : 480;
        int height = m_customHeight > 0 ? m_customHeight : 270;
        if (!askCustomSize(width, height)) {
            m_widthCombo->setCurrentIndex(m_lastWidthIndex);  // zrušeno — vrátit předchozí volbu
            return;
        }
        m_customWidth = width;
        m_customHeight = height;
        m_widthCombo->setItemText(kCustomWidthIndex, customSizeText(width, height));
        m_lastWidthIndex = kCustomWidthIndex;
        saveComboSetting(kSettingsWidthKey, kCustomWidthIndex);
        saveComboSetting(kSettingsCustomWidthKey, width);
        saveComboSetting(kSettingsCustomHeightKey, height);
    });
    connect(m_outputDirCombo, &QComboBox::currentIndexChanged, this,
        [this](int) {
            QSettings().setValue(kSettingsOutputDirKey, m_outputDirCombo->currentData().toString());
            updateOutputConflictCheck();
        });
    connect(m_manageLocationsBtn, &QPushButton::clicked, this, &VideoToGifPage::onManageOutputLocations);
    connect(m_existingFileCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            saveComboSetting(kSettingsExistingFileKey, index);
            updateOutputConflictCheck();
        });

    connect(m_resetSettingsBtn, &QPushButton::clicked, this, &VideoToGifPage::onResetSettings);
    connect(m_createGifsBtn, &QPushButton::clicked, this, &VideoToGifPage::onPrimaryAction);
    connect(m_addToQueueBtn, &QPushButton::clicked, this, &VideoToGifPage::onAddToQueue);
    connect(m_showQueueBtn, &QPushButton::clicked, this, &VideoToGifPage::onShowQueue);
}

void VideoToGifPage::saveComboSetting(const QString &key, int index) {
    QSettings().setValue(key, index);
}

void VideoToGifPage::restoreComboSettings() {
    m_rotationCombo->setCurrentIndex(
        clampedComboSetting(m_rotationCombo, kSettingsRotationKey, kDefaultRotationIndex));
    m_fpsCombo->setCurrentIndex(clampedComboSetting(m_fpsCombo, kSettingsFpsKey, kDefaultFpsIndex));
    m_customWidth = QSettings().value(kSettingsCustomWidthKey, 0).toInt();
    m_customHeight = QSettings().value(kSettingsCustomHeightKey, 0).toInt();
    m_widthCombo->setItemText(kCustomWidthIndex, customSizeText(m_customWidth, m_customHeight));
    int widthIndex = clampedComboSetting(m_widthCombo, kSettingsWidthKey, kDefaultWidthIndex);
    if (widthIndex == kCustomWidthIndex && (m_customWidth <= 0 || m_customHeight <= 0)) {
        widthIndex = kDefaultWidthIndex;  // uložená volba bez rozměrů
    }
    m_widthCombo->setCurrentIndex(widthIndex);
    m_lastWidthIndex = widthIndex;
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    m_existingFileCombo->setCurrentIndex(
        clampedComboSetting(m_existingFileCombo, kSettingsExistingFileKey, kDefaultExistingFileIndex));
}

void VideoToGifPage::onResetSettings() {
    m_rotationCombo->setCurrentIndex(kDefaultRotationIndex);
    m_fpsCombo->setCurrentIndex(kDefaultFpsIndex);
    m_customWidth = 0;
    m_customHeight = 0;
    saveComboSetting(kSettingsCustomWidthKey, 0);
    saveComboSetting(kSettingsCustomHeightKey, 0);
    m_widthCombo->setItemText(kCustomWidthIndex, customSizeText(0, 0));
    m_widthCombo->setCurrentIndex(kDefaultWidthIndex);
    m_outputDirCombo->setCurrentIndex(m_outputDirCombo->findData(QString(OutputLocations::kDownloadsId)));
    m_existingFileCombo->setCurrentIndex(kDefaultExistingFileIndex);
    applyRotationPreview();
    updateOutputConflictCheck();
}

bool VideoToGifPage::askCustomSize(int &width, int &height) {
    QDialog dialog(this);
    dialog.setWindowTitle("Vlastní velikost GIFu");
    auto *layout = new QVBoxLayout(&dialog);
    auto *note = new QLabel("Zadaná šířka × výška je rámeček: GIF se zmenší tak, aby se do něj vešel "
                            "se zachováním poměru stran (jeden rozměr tak může být menší než zadaný).", &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *form = new QFormLayout();
    auto *widthSpin = new QSpinBox(&dialog);
    auto *heightSpin = new QSpinBox(&dialog);
    for (QSpinBox *spin : {widthSpin, heightSpin}) {
        spin->setRange(kMinCustomSize, kMaxCustomSize);
        spin->setSuffix(" px");
    }
    widthSpin->setValue(std::clamp(width, kMinCustomSize, kMaxCustomSize));
    heightSpin->setValue(std::clamp(height, kMinCustomSize, kMaxCustomSize));
    form->addRow("Šířka", widthSpin);
    form->addRow("Výška", heightSpin);
    layout->addLayout(form);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return false;
    width = widthSpin->value();
    height = heightSpin->value();
    return true;
}

void VideoToGifPage::onManageOutputLocations() {
    const QString currentId = m_outputDirCombo->currentData().toString();
    OutputLocationsDialog dialog(this);
    dialog.exec();
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, currentId);
}

void VideoToGifPage::applyRotationPreview() {
    int degrees = 0;
    switch (m_rotationCombo->currentIndex()) {
        case 1: degrees = -90; break;  // Doleva
        case 2: degrees = 90; break;   // Doprava
        case 3: degrees = 180; break;  // 180 stupňů
        default: degrees = 0; break;
    }
    // Vizuální otočení náhledu (VideoPlayerWidget) — nezávislé na tom,
    // jestli je video zrovna načtené, ať se nastaví hned při příštím
    // otevření (viz videoOpened handler v setupConnections()).
    m_player->setPreviewRotationDegrees(degrees);
}

QString VideoToGifPage::resolveOutputDir() const {
    return OutputLocations::pathForId(m_outputDirCombo->currentData().toString());
}

std::vector<OutputPathResolver::Result> VideoToGifPage::resolveAllOutputs() const {
    std::vector<OutputPathResolver::Result> results;
    results.reserve(m_sources.size());

    const QString outputDir = resolveOutputDir();
    const auto policy = m_existingFileCombo->currentIndex() == 0
        ? OutputPathResolver::ExistingFilePolicy::Overwrite
        : OutputPathResolver::ExistingFilePolicy::Rename;

    QStringList protectedSources;
    for (const auto &src : m_sources) {
        protectedSources << src.path;
    }
    QStringList reservedOutputs;
    for (const auto &queued : m_queue) {
        reservedOutputs << queued.job.outputPath;
        protectedSources << queued.job.sourcePath;
    }

    for (const auto &src : m_sources) {
        OutputPathResolver::Request request;
        request.outputDir = outputDir;
        request.fileName = QFileInfo(src.path).completeBaseName() + ".gif";
        request.policy = policy;
        request.sourcePath = src.path;
        request.protectedSources = protectedSources;
        request.reservedOutputs = reservedOutputs;

        const auto result = OutputPathResolver::resolve(request);
        reservedOutputs << result.path;  // ať se v rámci téhle dávky navzájem nekolidují
        results.push_back(result);
    }
    return results;
}

void VideoToGifPage::updatePrimaryButtonQueueState(bool readyWithoutQueue) {
    updatePrimaryButtonForQueue(m_createGifsBtn, !m_queue.empty(), "🎞️ Vytvořit GIFy", readyWithoutQueue);
}

void VideoToGifPage::onPrimaryAction() {
    if (!m_queue.empty()) {
        onProcessQueue();
    } else {
        onCreateGifs();
    }
}

void VideoToGifPage::updateOutputConflictCheck() {
    m_existingFileWarningLabel->setVisible(false);

    const bool hasSources = !m_sources.empty();
    const QString outputDir = resolveOutputDir();
    if (!hasSources || outputDir.isEmpty() || !QDir(outputDir).exists()) {
        updatePrimaryButtonQueueState(false);
        m_addToQueueBtn->setEnabled(false);
        return;
    }

    const auto results = resolveAllOutputs();
    int blockingCount = 0;
    int renamedCount = 0;
    int overwriteCount = 0;
    QString firstBlockingMessage;
    for (const auto &result : results) {
        if (result.isBlocking()) {
            ++blockingCount;
            if (firstBlockingMessage.isEmpty()) {
                firstBlockingMessage = result.message;
            }
        } else if (result.status == OutputPathResolver::Status::Renamed) {
            ++renamedCount;
        } else if (result.status == OutputPathResolver::Status::WillOverwrite) {
            ++overwriteCount;
        }
    }

    updatePrimaryButtonQueueState(blockingCount == 0);
    m_addToQueueBtn->setEnabled(blockingCount == 0);

    if (blockingCount > 0) {
        m_existingFileWarningLabel->setText(
            QString("%1 (a případně další soubory mají podobnou kolizi)").arg(firstBlockingMessage));
        m_existingFileWarningLabel->setVisible(true);
    } else if (renamedCount > 0 || overwriteCount > 0) {
        QStringList parts;
        if (renamedCount > 0) {
            parts << QString("%1× přejmenováno").arg(renamedCount);
        }
        if (overwriteCount > 0) {
            parts << QString("%1× přepíše existující soubor").arg(overwriteCount);
        }
        m_existingFileWarningLabel->setText(parts.join(", "));
        m_existingFileWarningLabel->setVisible(true);
    }
}

void VideoToGifPage::refreshSourceList() {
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

void VideoToGifPage::onSourceRowClicked(QListWidgetItem *item) {
    const int row = m_sourceList->row(item);
    if (row < 0 || static_cast<size_t>(row) >= m_sources.size()) {
        return;
    }
    m_player->openVideo(m_sources[static_cast<size_t>(row)].path.toStdString());
}

void VideoToGifPage::onRemoveSelectedSource() {
    const int row = m_sourceList->currentRow();
    if (row < 0 || static_cast<size_t>(row) >= m_sources.size()) {
        return;
    }
    m_sources.erase(m_sources.begin() + static_cast<size_t>(row));

    if (m_sources.empty()) {
        clearSources();
        return;
    }

    refreshSourceList();
    updateOutputConflictCheck();
}

void VideoToGifPage::clearSources() {
    m_sources.clear();
    m_sourceList->clear();
    m_sourceListContainer->setVisible(false);
    m_settingsContainer->setVisible(false);
    m_metadataPanel->clear();
    m_metadataPanel->setVisible(false);
    m_player->closeVideo();
    m_existingFileWarningLabel->setVisible(false);
    updatePrimaryButtonQueueState(false);  // s neprázdnou frontou zůstává aktivní
    m_addToQueueBtn->setEnabled(false);
    updatePlaybackControlsState();
}

void VideoToGifPage::updatePlaybackControlsState() {
    const bool hasVideo = m_player->hasVideo();
    m_playPauseBtn->setEnabled(hasVideo);
    m_stopBtn->setEnabled(hasVideo);
}

void VideoToGifPage::openNextPendingPath() {
    openNextPendingVideo(m_pendingAddPaths, m_player);
}

void VideoToGifPage::onAddVideos() {
    const QString startDir = QSettings().value(kSettingsLastDirectoryKey).toString();
    // parent = nullptr — viz stejné odůvodnění u ComparisonPage::onOpenLeftVideo.
    QStringList filePaths = QFileDialog::getOpenFileNames(nullptr,
        "Přidat videa", startDir,
        "Video (*.mp4 *.mkv *.avi *.webm *.mov);;Všechny (*)");

    if (filePaths.isEmpty()) {
        return;
    }
    m_pendingAddPaths += filePaths.mid(1);
    m_player->openVideo(filePaths.first().toStdString());
}

void VideoToGifPage::startGuide() {
    std::vector<GuideStep> steps;
    steps.push_back({.title = "Video na GIF",
        .text = "Nástroj převede videa na <b>animované GIFy</b> — každé načtené video dostane svůj vlastní GIF "
                "(videa se nespojují). Průvodce vás provede celým postupem — "
                "kdykoli ho můžete ukončit tlačítkem <b>Zavřít</b> nebo klávesou Esc."});
    steps.push_back({.title = "Přidání videí",
        .text = "Videa přidáte tlačítkem <b>Přidat videa</b> (jde vybrat víc souborů najednou) "
                "nebo je přetáhnete myší do plochy náhledu.",
        .target = [this] { return static_cast<QWidget *>(m_addVideosBtn); }});
    steps.push_back({.title = "Vložte video",
        .text = "Přidejte do plochy náhledu aspoň jedno video — kliknutím do plochy nebo přetažením souboru. "
                "Pokud video po ruce nemáte, můžete průvodce ukončit tlačítkem <b>Zavřít</b>.",
        .target = [this] { return static_cast<QWidget *>(m_player); },
        .ready = [this] { return !m_sources.empty(); },
        .waitHint = "Průvodce pokračuje sám, jakmile je v seznamu aspoň jedno video.",
        .autoAdvance = true,
        .allowInteraction = true});
    steps.push_back({.title = "Seznam videí",
        .text = "Tady jsou všechna přidaná videa s náhledem, rozlišením a délkou. Kliknutím na položku se video "
                "přehraje v náhledu, tlačítkem <b>Odebrat vybrané</b> ho ze seznamu odstraníte.",
        .target = [this] { return static_cast<QWidget *>(m_sourceListContainer); }});
    steps.push_back({.title = "Přehrávání",
        .text = "Tlačítky <b>Přehrát</b> a <b>Zastavit</b> si video v náhledu přehrajete a zkontrolujete, "
                "co se do GIFu převede (celá délka zdroje, bez oříznutí).",
        .target = [this] { return m_playPauseBtn->parentWidget(); }});
    steps.push_back({.title = "Otočení GIFu",
        .text = "Otočí obraz o 90° doleva či doprava, nebo o 180 stupňů, pokud video přišlo v jiné orientaci, "
                "než má mít výsledný GIF. Výchozí je <b>Bez otočení</b>.",
        .target = [this] { return static_cast<QWidget *>(m_rotationCombo); }});
    steps.push_back({.title = "Snímková frekvence",
        .text = "Kolik snímků za sekundu bude mít výsledná animace — celá délka zdroje se převzorkuje na tuto hodnotu. "
                "Výchozí <b>10 fps</b> odpovídá nástroji VideoRobot a je dobrým poměrem plynulosti a velikosti souboru.",
        .target = [this] { return static_cast<QWidget *>(m_fpsCombo); }});
    steps.push_back({.title = "Velikost GIFu",
        .text = "U předvoleb je to cílová šířka v pixelech, výška se dopočítá se zachováním poměru stran. "
                "Výchozí <b>300 px</b> odpovídá nástroji VideoRobot. Volba <b>Vlastní zadání</b> otevře dialog, "
                "kde zadáte šířku a výšku rámečku — GIF se do něj vejde se zachováním poměru stran "
                "a zadaná hodnota se zapíše do názvu volby.",
        .target = [this] { return static_cast<QWidget *>(m_widthCombo); }});
    steps.push_back({.title = "Kam se GIFy uloží",
        .text = "Cílová složka (Downloads nebo vlastní umístění, která si přidáte tlačítkem "
                "<b>Spravovat umístění…</b>). Název výsledku je jméno zdroje s příponou <b>.gif</b>.",
        .target = [this] { return static_cast<QWidget *>(m_outputDirCombo); }});
    steps.push_back({.title = "Existující soubor",
        .text = "Co se stane, když v cílové složce už soubor stejného jména je: <b>Přepsat</b> ho nahradí, "
                "<b>Přejmenovat</b> předsadí před název předponu „NEW_“, dokud není jméno unikátní.",
        .target = [this] { return static_cast<QWidget *>(m_existingFileCombo); }});
    steps.push_back({.title = "Vytvoření GIFů",
        .text = "Tlačítko <b>Vytvořit GIFy</b> převede všechna načtená videa najednou. Průběh jde kdykoli "
                "pozastavit nebo zrušit. Hotový GIF se ověří a GIF formát nemá zvuk, výstup je tedy vždy tichý.",
        .target = [this] { return static_cast<QWidget *>(m_createGifsBtn); }});
    steps.push_back({.title = "Fronta úkolů",
        .text = "Chcete-li nachystat víc dávek, tlačítkem <b>Přidat</b> zařadíte načtená videa jako samostatné "
                "úkoly do fronty a můžete rovnou načítat další. <b>Zobrazit</b> ukáže přehled fronty "
                "a <b>Zpracovat</b> ji spustí.",
        .target = [this] { return m_addToQueueBtn->parentWidget()->parentWidget(); }});
    steps.push_back({.title = "To je vše",
        .text = "Podrobný popis všech voleb najdete v <b>Nápovědě</b>, a průvodce si můžete kdykoli pustit znovu "
                "tlačítkem <b>Průvodce</b>.",
        .target = [this] { return m_helpBtn->parentWidget(); }});

    auto *guide = new GuideOverlay(this, std::move(steps));
    guide->start();
}

void VideoToGifPage::onShowHelp() {
    GifHelpDialog dlg(this);
    dlg.exec();
}

void VideoToGifPage::onPlayPause() {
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

void VideoToGifPage::onStop() {
    m_player->pause();
    m_player->seekToMs(0);
    m_playPauseBtn->setText("▶ Přehrát");
    m_isPlaying = false;
}

bool VideoToGifPage::buildJobsFromSources(std::vector<GifWorker::Job> &outJobs, bool warnOnUpscale) {
    outJobs.clear();
    if (m_sources.empty()) {
        return false;
    }

    const QString outputDir = resolveOutputDir();
    if (outputDir.isEmpty() || !QDir(outputDir).exists()) {
        QMessageBox::warning(this, "Vytvořit GIFy",
            "Cílová složka není dostupná:\n" + outputDir);
        return false;
    }

    const int fps = kFpsValues[std::clamp(m_fpsCombo->currentIndex(), 0,
        static_cast<int>(std::size(kFpsValues)) - 1)];
    const bool customSize = m_widthCombo->currentIndex() == kCustomWidthIndex && m_customWidth > 0 && m_customHeight > 0;
    const int width = customSize ? m_customWidth
        : kWidthValues[std::clamp(m_widthCombo->currentIndex(), 0, static_cast<int>(std::size(kWidthValues)) - 1)];
    const int maxHeight = customSize ? m_customHeight : 0;
    int rotationDegrees = 0;
    switch (m_rotationCombo->currentIndex()) {
        case 1: rotationDegrees = -90; break;  // Doleva
        case 2: rotationDegrees = 90; break;   // Doprava
        case 3: rotationDegrees = 180; break;  // 180 stupňů
        default: rotationDegrees = 0; break;
    }
    const bool swapDims = (rotationDegrees == 90 || rotationDegrees == -90);

    if (warnOnUpscale) {
        // Zvětšení se posuzuje proti rozměrům zdroje PO otočení (±90° je prohodí) — přes
        // sdílený vzorec z encoderu.
        const bool anyUpscale = std::any_of(m_sources.begin(), m_sources.end(),
            [&](const GifSource &s) {
                GifSettings probe;
                probe.width = width;
                probe.maxHeight = maxHeight;
                probe.rotationDegrees = rotationDegrees;
                int outW = 0, outH = 0;
                GifEncoder::computeTargetSize(s.meta.width, s.meta.height, probe, outW, outH);
                const int rotatedSrcW = swapDims ? s.meta.height : s.meta.width;
                const int rotatedSrcH = swapDims ? s.meta.width : s.meta.height;
                return outW > rotatedSrcW || outH > rotatedSrcH;
            });
        if (anyUpscale) {
            const auto answer = QMessageBox::warning(this, "Vytvořit GIFy",
                QString("Zvolená velikost je větší než rozlišení aspoň jednoho "
                        "z videí — výstup bude zvětšený a může být rozmazaný.\n\n"
                        "Chcete přesto pokračovat?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (answer != QMessageBox::Yes) {
                return false;
            }
        }
    }

    // Autoritativní rozhodnutí o výstupní cestě — stejná funkce jako živá
    // kontrola v UI (viz CLAUDE.md — obě cesty musí volat resolve() se
    // stejnými vstupy).
    const auto results = resolveAllOutputs();
    for (size_t i = 0; i < results.size(); ++i) {
        if (results[i].isBlocking()) {
            QMessageBox::warning(this, "Vytvořit GIFy", results[i].message);
            outJobs.clear();
            return false;
        }
    }

    outJobs.reserve(m_sources.size());
    for (size_t i = 0; i < m_sources.size(); ++i) {
        const GifSource &src = m_sources[i];
        GifWorker::Job job;
        job.sourcePath = src.path;
        job.settings.fps = fps;
        job.settings.width = width;
        job.settings.maxHeight = maxHeight;
        job.settings.rotationDegrees = rotationDegrees;
        job.outputPath = results[i].path;
        job.sourceDurationMs = src.meta.durationMs;
        // Přes sdílený vzorec z encoderu, ať se živý odhad a skutečný
        // výstup nemůžou rozejít.
        int expW = 0, expH = 0;
        GifEncoder::computeTargetSize(src.meta.width, src.meta.height, job.settings, expW, expH);
        job.expectedWidth = expW;
        job.expectedHeight = expH;
        outJobs.push_back(job);
    }
    return true;
}

void VideoToGifPage::onCreateGifs() {
    std::vector<GifWorker::Job> jobs;
    if (!buildJobsFromSources(jobs, /*warnOnUpscale=*/true)) {
        return;
    }
    clearSources();
    runEncodeSession(std::move(jobs));
}

void VideoToGifPage::onAddToQueue() {
    std::vector<GifWorker::Job> jobs;
    if (!buildJobsFromSources(jobs, /*warnOnUpscale=*/true)) {
        return;
    }

    for (auto &job : jobs) {
        QueuedItem item;
        item.summary = QString("%1 → %2  —  %3×%4, %5 fps")
            .arg(QFileInfo(job.sourcePath).fileName())
            .arg(QFileInfo(job.outputPath).fileName())
            .arg(job.settings.width)
            .arg(job.expectedHeight)
            .arg(job.settings.fps);
        for (const auto &src : m_sources) {
            if (OutputPathResolver::samePath(src.path, job.sourcePath)) {
                item.thumbnail = src.thumbnail;
                break;
            }
        }
        item.job = std::move(job);
        m_queue.push_back(std::move(item));
    }

    clearSources();
    updatePrimaryButtonQueueState(false);
    m_showQueueBtn->setEnabled(true);
    refreshQueueDialog();
}

void VideoToGifPage::onProcessQueue() {
    if (m_queue.empty()) {
        return;
    }
    // Obranná kontrola, kdyby se fronta změnila jinak než přes UI — dva
    // úkoly mířící na stejný výstupní soubor by po sobě zanechaly jen
    // polovinu práce.
    for (size_t i = 0; i < m_queue.size(); ++i) {
        for (size_t j = i + 1; j < m_queue.size(); ++j) {
            if (OutputPathResolver::samePath(m_queue[i].job.outputPath,
                                             m_queue[j].job.outputPath)) {
                QMessageBox::warning(this, "Zpracovat frontu",
                    QString("Dva úkoly ve frontě míří na stejný výstupní soubor (%1) — "
                            "frontu nelze spustit. Opravte název a zkuste to znovu.")
                        .arg(QFileInfo(m_queue[i].job.outputPath).fileName()));
                return;
            }
        }
    }

    std::vector<GifWorker::Job> jobs;
    jobs.reserve(m_queue.size());
    for (auto &item : m_queue) {
        jobs.push_back(std::move(item.job));
    }
    m_queue.clear();
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(false);
    refreshQueueDialog();
    runEncodeSession(std::move(jobs));
}

void VideoToGifPage::clearQueue() {
    m_queue.clear();
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(false);
    if (m_queueDialog) {
        m_queueDialog->close();
    }
}

void VideoToGifPage::refreshQueueDialog() {
    if (m_queue.empty() && !m_queueDialog) {
        return;
    }
    if (!m_queueDialog) {
        m_queueDialog = new QueueDialog(this);
        connect(m_queueDialog, &QueueDialog::removeRequested, this, [this](int index) {
            if (index >= 0 && static_cast<size_t>(index) < m_queue.size()) {
                m_queue.erase(m_queue.begin() + index);
                updateOutputConflictCheck();
                m_showQueueBtn->setEnabled(!m_queue.empty());
                refreshQueueDialog();
            }
        });
        connect(m_queueDialog, &QueueDialog::clearAllRequested, this, [this]() {
            m_queue.clear();
            updateOutputConflictCheck();
            m_showQueueBtn->setEnabled(false);
            refreshQueueDialog();
        });
    }
    std::vector<QueueDialog::Item> items;
    items.reserve(m_queue.size());
    for (const auto &queued : m_queue) {
        items.push_back({queued.thumbnail, queued.summary});
    }
    m_queueDialog->setItems(items);
}

void VideoToGifPage::onShowQueue() {
    refreshQueueDialog();
    if (m_queueDialog) {
        m_queueDialog->show();
        m_queueDialog->raise();
    }
}

void VideoToGifPage::runEncodeSession(std::vector<GifWorker::Job> jobs) {
    // Průběh, vlákno, historie, notifikace i otevření Finderu řeší
    // sdílený EncodeSession::run() — tady zbývá jen stav tlačítek
    // stránky, ten má každá dlaždice vlastní.
    m_backBtn->setEnabled(false);
    m_createGifsBtn->setEnabled(false);
    m_addToQueueBtn->setEnabled(false);
    m_showQueueBtn->setEnabled(false);

    EncodeSession::run<GifWorker>(this, std::move(jobs), {
        "Vytvářím GIF",
        "Vytvořit GIFy",
        "Video na GIF",
        "GIFů",
        "GIF vytvořen: %1",
    });

    m_backBtn->setEnabled(true);
    m_createGifsBtn->setEnabled(!m_sources.empty());
    m_addToQueueBtn->setEnabled(!m_sources.empty());
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(!m_queue.empty());
}

