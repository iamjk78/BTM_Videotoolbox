#include "VideoMergePage.hpp"
#include "ToolbarStyle.hpp"
#include "ComboBoxStyle.hpp"
#include "OutputLocations.hpp"
#include "OutputLocationsDialog.hpp"
#include "VideoPlayerWidget.hpp"
#include "MetadataPanel.hpp"
#include "FrameZoomDialog.hpp"
#include "VideoMergeWorker.hpp"
#include "EncodeSessionRunner.hpp"
#include "QueueDialog.hpp"
#include "VideoMergeHelpDialog.hpp"
#include "GuideOverlay.hpp"
#include "ScrollToTopButton.hpp"
#include "../core/VideoEncoderCommon.hpp"
#include "../core/VideoMetadata.hpp"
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
#include <QListWidget>
#include <QIcon>
#include <QPixmap>
#include <QFileInfo>
#include <QDir>
#include <QSettings>
#include <algorithm>
#include <QThread>
#include <QSignalBlocker>
#include <QProcess>
#include <QDesktopServices>
#include <QUrl>
#include "DockProgress.hpp"
#include "SystemNotifier.hpp"
#include "FileHistory.hpp"
#include <memory>
#include <algorithm>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastVideo/directory";

constexpr const char *kSettingsRotationKey = "videoMerge/rotation";
constexpr const char *kSettingsResizeKey = "videoMerge/resize";
constexpr const char *kSettingsFpsKey = "videoMerge/fps";
constexpr const char *kSettingsBitrateKey = "videoMerge/bitrate";
constexpr const char *kSettingsAudioKey = "videoMerge/audio";
constexpr const char *kSettingsOutputDirKey = "videoMerge/outputDir";
constexpr const char *kSettingsExistingFileKey = "videoMerge/existingFile";
constexpr const char *kSettingsCodecKey = "videoMerge/codec";

constexpr int kDefaultRotationIndex = 0;     // Bez otočení
constexpr int kDefaultResizeIndex = 0;       // Originální
constexpr int kDefaultFpsIndex = 0;          // 30 fps
constexpr int kDefaultExistingFileIndex = 1; // Přejmenovat (bezpečnější — nepřepíše cizí soubor)
constexpr int kDefaultCodecIndex = 0;        // H264
constexpr int kDefaultBitrateIndex = 0;      // 6 Mbit/s
constexpr int kDefaultAudioIndex = 0;        // Vypnout

constexpr int kFpsValues[] = {30, 0};  // 0 = fps prvního videa
constexpr int kBitrateMbitValues[] = {6, 10, 15, 20, 25};

}

VideoMergePage::VideoMergePage(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
    setupConnections();
}

void VideoMergePage::createLayout() {
    auto content = new QWidget;
    auto scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidget(content);

    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->addWidget(scrollArea);

    auto mainLayout = new QVBoxLayout(content);

    // Stejné styly tlačítek jako VideoToH26xPage/ImageToVideoPage — ať
    // všechny karty vypadají jako součást jedné appky.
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

    m_addVideoBtn = new QPushButton("🎬 Přidat videa", this);
    m_addVideoBtn->setStyleSheet(groupBtnStyle);
    openGroupLayout->addWidget(m_addVideoBtn);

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

    m_mergeBtn = new QPushButton("🔗 Spojit videa", this);
    m_mergeBtn->setStyleSheet(primaryBtnStyle);
    m_mergeBtn->setEnabled(false);  // dokud nejsou aspoň 2 videa

    auto primaryGroup = makeIsland(this, primaryGroupFrameStyle);
    auto primaryGroupLayout = islandLayout(primaryGroup);
    primaryGroupLayout->addWidget(m_mergeBtn);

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

    // Náhled naposledy přidaného videa + jeho metadata — stejné rozložení
    // jako VideoToH26xPage.
    auto contentLayout = new QHBoxLayout();

    m_player = new VideoPlayerWidget(this);
    m_metadataPanel = new MetadataPanel(this);

    contentLayout->addWidget(m_player, 0, Qt::AlignTop);
    contentLayout->addWidget(m_metadataPanel, 1);

    mainLayout->addLayout(contentLayout);
    mainLayout->setAlignment(contentLayout, Qt::AlignLeft);
    m_metadataPanel->setVisible(false);  // dokud není video načtené

    // Seznam přidaných videí — skrytý dokud je m_sources prázdné, stejné
    // pravidlo jako metadata panel/slider jinde v appce. Vzhledově stejný
    // idiom jako QueueDialog (ikona = thumbnail, text = shrnutí), jen
    // zabudovaný přímo do stránky, ne v samostatném dialogu — tohle je
    // vstup do JEDNOHO úkolu, ne fronta úkolů samotných.
    m_sourceListContainer = new QWidget(content);
    auto sourceListLayout = new QVBoxLayout(m_sourceListContainer);
    sourceListLayout->setContentsMargins(0, 0, 0, 0);
    sourceListLayout->addWidget(new QLabel("Videa ke spojení (v pořadí přidání)", this));

    m_sourceList = new QListWidget(this);
    m_sourceList->setIconSize(QSize(64, 64));
    // Bez horní meze výšky — refreshSourceList() ji dopočítává podle počtu
    // položek, ať jsou vidět všechny přidané soubory najednou, bez nutnosti
    // scrollovat uvnitř tohohle malého seznamu (stránka samotná je uvnitř
    // vnějšího QScrollArea, ten se o hodně videí postará přirozeně).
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

    // Nastavení spojení — stejný princip jako VideoToH26xPage: skrytá,
    // dokud nejsou žádná videa přidaná.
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
    settingsGrid->addWidget(new QLabel("Otočení výstupního videa", this), 0, 1);

    m_resizeCombo = new QComboBox(this);
    m_resizeCombo->addItems({"Originální", "FullHD", "4K", "1280×1024", "1920×870"});
    applyComboDefaultHighlight(m_resizeCombo, kDefaultResizeIndex);
    m_resizeCombo->setMinimumWidth(kComboMinWidth);
    m_resizeCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    settingsGrid->addWidget(m_resizeCombo, 1, 0);
    settingsGrid->addWidget(new QLabel("Změna rozlišení", this), 1, 1);

    m_fpsCombo = new QComboBox(this);
    m_fpsCombo->addItems({"30 fps", "Originální"});
    applyComboDefaultHighlight(m_fpsCombo, kDefaultFpsIndex);
    m_fpsCombo->setMinimumWidth(kComboMinWidth);
    m_fpsCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    settingsGrid->addWidget(m_fpsCombo, 2, 0);
    settingsGrid->addWidget(new QLabel("Změna snímkové frekvence (fps)", this), 2, 1);

    m_bitrateCombo = new QComboBox(this);
    m_bitrateCombo->addItems({"6 Mbit/s", "10 Mbit/s", "15 Mbit/s", "20 Mbit/s", "25 Mbit/s"});
    applyComboDefaultHighlight(m_bitrateCombo, kDefaultBitrateIndex);
    m_bitrateCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_bitrateCombo, 3, 0);
    settingsGrid->addWidget(new QLabel("Datový tok videa", this), 3, 1);

    m_audioCombo = new QComboBox(this);
    m_audioCombo->addItems({"Vypnout", "Ponechat originální"});
    applyComboDefaultHighlight(m_audioCombo, kDefaultAudioIndex);
    m_audioCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_audioCombo, 4, 0);
    settingsGrid->addWidget(new QLabel("Zvuk", this), 4, 1);

    m_outputDirCombo = new QComboBox(this);
    m_outputDirCombo->setMinimumWidth(kComboMinWidth);
    OutputLocations::installLocationComboHighlighting(m_outputDirCombo);
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    settingsGrid->addWidget(m_outputDirCombo, 5, 0);
    settingsGrid->addWidget(new QLabel("Kam se uloží videosoubor", this), 5, 1);
    m_manageLocationsBtn = new QPushButton("⚙ Spravovat umístění…", this);
    m_manageLocationsBtn->setStyleSheet(compactBtnStyle);
    settingsGrid->addWidget(m_manageLocationsBtn, 5, 2);

    m_existingFileCombo = new QComboBox(this);
    m_existingFileCombo->addItems({"Přepsat", "Přejmenovat"});
    applyComboDefaultHighlight(m_existingFileCombo, kDefaultExistingFileIndex);
    m_existingFileCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_existingFileCombo, 6, 0);
    settingsGrid->addWidget(new QLabel("Postup v případě existujícího názvu videosouboru", this), 6, 1);

    m_codecCombo = new QComboBox(this);
    m_codecCombo->addItems({"H264", "H265"});
    applyComboDefaultHighlight(m_codecCombo, kDefaultCodecIndex);
    m_codecCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_codecCombo, 7, 0);
    settingsGrid->addWidget(new QLabel("Kodek pro video", this), 7, 1);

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

    auto resetRow = new QHBoxLayout();
    resetRow->addWidget(resetGroup);
    resetRow->addSpacing(12);
    resetRow->addWidget(new QLabel("Název souboru", this));
    resetRow->addWidget(m_outputFileNameEdit);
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

void VideoMergePage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, &VideoMergePage::backRequested);
    connect(m_addVideoBtn, &QPushButton::clicked, this, &VideoMergePage::onAddVideos);
    connect(m_playPauseBtn, &QPushButton::clicked, this, &VideoMergePage::onPlayPause);
    connect(m_stopBtn, &QPushButton::clicked, this, &VideoMergePage::onStop);
    connect(m_helpBtn, &QPushButton::clicked, this, &VideoMergePage::onShowHelp);
    connect(m_guideBtn, &QPushButton::clicked, this, &VideoMergePage::startGuide);
    connect(m_removeSourceBtn, &QPushButton::clicked, this, &VideoMergePage::onRemoveSelectedSource);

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
        // Jen náhled/metadata "ve výstavbě" — seznam už přidaných zdrojů
        // a nastavení zůstávají beze změny, ať nemigotají při každém
        // dalším přidání.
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

        // Všechna videa ve skupině musí mít shodné rozlišení (appka ho
        // nesjednocuje — žádný letterbox/stretch) — porovnáváme proti
        // PRVNÍMU přidanému videu, referenci pro celou skupinu.
        if (!m_sources.empty() &&
            (meta.width != m_sources.front().meta.width ||
             meta.height != m_sources.front().meta.height)) {
            QMessageBox::information(this, "Přidat video",
                QString("Toto video má rozlišení %1×%2, ale videa ve skupině mají "
                        "%3×%4 — všechna videa ke spojení musí mít shodné rozlišení. "
                        "Video nebylo přidáno.")
                    .arg(meta.width).arg(meta.height)
                    .arg(m_sources.front().meta.width).arg(m_sources.front().meta.height));
            m_metadataPanel->clear();
            m_metadataPanel->setVisible(false);
            m_player->closeVideo();
            updatePlaybackControlsState();
            openNextPendingPath();
            return;
        }

        // Klik na už přidanou položku v seznamu znovu otevře stejnou cestu
        // do náhledu (jen přehrání), nesmí se ale přidat podruhé — a při
        // hromadném přidání může uživatel snadno vybrat stejný soubor dvakrát.
        const bool alreadyPresent = std::any_of(m_sources.begin(), m_sources.end(),
            [&](const MergeSource &s) { return OutputPathResolver::samePath(s.path, path); });

        if (!alreadyPresent) {
            MergeSource src;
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
            m_fpsCombo->setItemText(1,
                QString("Originální (prvního videa, %1 fps)").arg(m_sources.front().meta.fps, 0, 'f', 2));
            updateDefaultFileName();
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
    connect(m_resizeCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) { saveComboSetting(kSettingsResizeKey, index); });
    connect(m_fpsCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) { saveComboSetting(kSettingsFpsKey, index); });
    connect(m_bitrateCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) { saveComboSetting(kSettingsBitrateKey, index); });
    connect(m_audioCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) { saveComboSetting(kSettingsAudioKey, index); });
    connect(m_outputDirCombo, &QComboBox::currentIndexChanged, this,
        [this](int) {
            QSettings().setValue(kSettingsOutputDirKey, m_outputDirCombo->currentData().toString());
            updateOutputConflictCheck();
        });
    connect(m_manageLocationsBtn, &QPushButton::clicked, this, &VideoMergePage::onManageOutputLocations);
    connect(m_existingFileCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            saveComboSetting(kSettingsExistingFileKey, index);
            updateOutputConflictCheck();
        });
    connect(m_codecCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) { saveComboSetting(kSettingsCodecKey, index); });

    connect(m_outputFileNameEdit, &QLineEdit::textChanged, this,
        [this] { updateOutputConflictCheck(); });
    connect(m_outputFileNameEdit, &QLineEdit::editingFinished, this, [this] {
        const QString text = m_outputFileNameEdit->text().trimmed();
        if (!text.endsWith(".mp4", Qt::CaseInsensitive)) {
            m_outputFileNameEdit->setText(QFileInfo(text).completeBaseName() + ".mp4");
        }
    });

    connect(m_resetSettingsBtn, &QPushButton::clicked, this, &VideoMergePage::onResetSettings);
    connect(m_mergeBtn, &QPushButton::clicked, this, &VideoMergePage::onPrimaryAction);
    connect(m_addToQueueBtn, &QPushButton::clicked, this, &VideoMergePage::onAddToQueue);
    connect(m_showQueueBtn, &QPushButton::clicked, this, &VideoMergePage::onShowQueue);
}

void VideoMergePage::saveComboSetting(const QString &key, int index) {
    QSettings().setValue(key, index);
}

void VideoMergePage::restoreComboSettings() {
    m_rotationCombo->setCurrentIndex(
        clampedComboSetting(m_rotationCombo, kSettingsRotationKey, kDefaultRotationIndex));
    m_resizeCombo->setCurrentIndex(
        clampedComboSetting(m_resizeCombo, kSettingsResizeKey, kDefaultResizeIndex));
    m_fpsCombo->setCurrentIndex(
        clampedComboSetting(m_fpsCombo, kSettingsFpsKey, kDefaultFpsIndex));
    m_bitrateCombo->setCurrentIndex(
        clampedComboSetting(m_bitrateCombo, kSettingsBitrateKey, kDefaultBitrateIndex));
    m_audioCombo->setCurrentIndex(
        clampedComboSetting(m_audioCombo, kSettingsAudioKey, kDefaultAudioIndex));
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    m_existingFileCombo->setCurrentIndex(
        clampedComboSetting(m_existingFileCombo, kSettingsExistingFileKey, kDefaultExistingFileIndex));
    m_codecCombo->setCurrentIndex(
        clampedComboSetting(m_codecCombo, kSettingsCodecKey, kDefaultCodecIndex));
}

void VideoMergePage::onResetSettings() {
    m_rotationCombo->setCurrentIndex(kDefaultRotationIndex);
    m_resizeCombo->setCurrentIndex(kDefaultResizeIndex);
    m_fpsCombo->setCurrentIndex(kDefaultFpsIndex);
    m_bitrateCombo->setCurrentIndex(kDefaultBitrateIndex);
    m_audioCombo->setCurrentIndex(kDefaultAudioIndex);
    m_outputDirCombo->setCurrentIndex(m_outputDirCombo->findData(QString(OutputLocations::kDownloadsId)));
    m_existingFileCombo->setCurrentIndex(kDefaultExistingFileIndex);
    m_codecCombo->setCurrentIndex(kDefaultCodecIndex);
    applyRotationPreview();
    updateDefaultFileName();
    updateOutputConflictCheck();
}

void VideoMergePage::onManageOutputLocations() {
    const QString currentId = m_outputDirCombo->currentData().toString();
    OutputLocationsDialog dialog(this);
    dialog.exec();
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, currentId);
}

void VideoMergePage::applyRotationPreview() {
    int degrees = 0;
    switch (m_rotationCombo->currentIndex()) {
        case 1: degrees = -90; break;  // Doleva
        case 2: degrees = 90; break;   // Doprava
        case 3: degrees = 180; break;  // 180 stupňů
        default: degrees = 0; break;
    }
    m_player->setPreviewRotationDegrees(degrees);

    if (m_sources.empty()) {
        return;
    }
    // Referenční (první přidané) video — ne naposledy přidané, byť mají
    // vždycky shodné rozlišení (validované při přidání); fps se ale lišit
    // smí, proto se odsud čerpá jen rozměr, ne fps (ten řeší samostatně
    // videoOpened handler).
    const VideoMetadata &meta = m_sources.front().meta;
    const bool swapDims = (degrees == 90 || degrees == -90);
    const int rotatedW = swapDims ? meta.height : meta.width;
    const int rotatedH = swapDims ? meta.width : meta.height;
    updateResizeComboLabels(rotatedW, rotatedH);
}

void VideoMergePage::updateResizeComboLabels(int sourceW, int sourceH) {
    m_resizeCombo->setItemText(0, QString("Originální (%1×%2 px)").arg(sourceW).arg(sourceH));

    // Index 1/2 mají vlastní jméno (FullHD/4K), skutečný rozměr se dopisuje
    // do závorky. Index 3/4 nemají jméno — číslo v položce JE jejich jméno,
    // takže se celé přepíše skutečným výsledkem, ne jen doplní v závorce.
    static const char *const kNamedPreset[5] = {nullptr, "FullHD", "4K", nullptr, nullptr};
    for (int index = 1; index <= 4; ++index) {
        int targetW = 0, targetH = 0;
        computeTargetSize(index, sourceW, sourceH, targetW, targetH);
        if (targetW <= 0 || targetH <= 0) {
            continue;
        }
        const char *name = kNamedPreset[index];
        m_resizeCombo->setItemText(index, name
            ? QString("%1 (%2×%3 px)").arg(name).arg(targetW).arg(targetH)
            : QString("%1×%2 px").arg(targetW).arg(targetH));
    }
}

void VideoMergePage::computeTargetSize(int resizeIndex, int sourceW, int sourceH,
                                       int &targetW, int &targetH) const {
    targetW = 0;
    targetH = 0;
    int boxW = 0, boxH = 0;
    switch (resizeIndex) {
        case 1: boxW = 1920; boxH = 1080; break;  // FullHD
        case 2: boxW = 3840; boxH = 2160; break;  // 4K
        case 3: boxW = 1280; boxH = 1024; break;
        case 4: boxW = 1920; boxH = 870; break;
        default: return;                          // Originální — beze změny
    }
    // Box je definovaný na šířku — u zdroje NA VÝŠKU (po otočení, viz
    // volající) by se jinak využila jen výška boxu a šířka boxu (větší
    // rozměr) by se nikdy nedosáhla, viz konzultace s uživatelem.
    if (sourceH > sourceW) {
        std::swap(boxW, boxH);
    }
    VideoEncoderCommon::fitToBox(boxW, boxH, sourceW, sourceH, /*requireEven=*/true,
                                  targetW, targetH);
}

QString VideoMergePage::resolveOutputDir() const {
    return OutputLocations::pathForId(m_outputDirCombo->currentData().toString());
}

OutputPathResolver::Request VideoMergePage::buildResolverRequest(const QString &fileName) const {
    OutputPathResolver::Request request;
    request.outputDir = resolveOutputDir();
    request.fileName = fileName;
    request.policy = m_existingFileCombo->currentIndex() == 0
        ? OutputPathResolver::ExistingFilePolicy::Overwrite
        : OutputPathResolver::ExistingFilePolicy::Rename;

    // sourcePath necháváme prázdné — zdrojů je víc, všechny (i zdroje
    // úkolů už čekajících ve frontě) jdou do protectedSources, ať výstup
    // nemůže přepsat žádný z nich.
    for (const auto &src : m_sources) {
        request.protectedSources << src.path;
    }
    for (const auto &queued : m_queue) {
        request.reservedOutputs << queued.job.outputPath;
        for (const QString &qsrc : queued.job.sourcePaths) {
            request.protectedSources << qsrc;
        }
    }
    return request;
}

void VideoMergePage::updatePrimaryButtonQueueState(bool readyWithoutQueue) {
    updatePrimaryButtonForQueue(m_mergeBtn, !m_queue.empty(), "🔗 Spojit videa", readyWithoutQueue);
}

void VideoMergePage::onPrimaryAction() {
    if (!m_queue.empty()) {
        onProcessQueue();
    } else {
        onMergeVideos();
    }
}

void VideoMergePage::updateOutputConflictCheck() {
    m_existingFileWarningLabel->setVisible(false);
    m_hasBlockingConflict = false;

    const bool enoughSources = m_sources.size() >= 2;
    const QString fileName = QFileInfo(m_outputFileNameEdit->text().trimmed()).fileName();
    const QString outputDir = resolveOutputDir();
    if (fileName.isEmpty() || outputDir.isEmpty() || !QDir(outputDir).exists()) {
        updatePrimaryButtonQueueState(enoughSources);
        m_addToQueueBtn->setEnabled(enoughSources);
        return;
    }

    const auto result = OutputPathResolver::resolve(buildResolverRequest(fileName));

    m_hasBlockingConflict = result.isBlocking();
    updatePrimaryButtonQueueState(enoughSources && !m_hasBlockingConflict);
    m_addToQueueBtn->setEnabled(enoughSources && !m_hasBlockingConflict);

    if (!result.message.isEmpty()) {
        m_existingFileWarningLabel->setText(result.message);
        m_existingFileWarningLabel->setVisible(true);
    }

    if (result.status == OutputPathResolver::Status::Renamed) {
        const QSignalBlocker blocker(m_outputFileNameEdit);
        m_outputFileNameEdit->setText(result.fileName);
    }
}

void VideoMergePage::updateDefaultFileName() {
    if (m_sources.empty()) {
        return;
    }
    // Prvních 5 znaků ze jména KAŽDÉHO zdroje (bez přípony), spojeno bez
    // oddělovače, bez omezení počtu — u posledního zdroje jen 4 znaky
    // (viz konzultace).
    QString combined;
    for (size_t i = 0; i < m_sources.size(); ++i) {
        const int charCount = (i + 1 == m_sources.size()) ? 4 : 5;
        combined += QFileInfo(m_sources[i].path).completeBaseName().left(charCount);
    }
    m_outputFileNameEdit->setText(combined + ".mp4");
}

void VideoMergePage::refreshSourceList() {
    m_sourceList->clear();
    for (const auto &src : m_sources) {
        const QString summary = QString("%1  —  %2×%3, %4")
            .arg(QFileInfo(src.path).fileName())
            .arg(src.meta.width).arg(src.meta.height)
            .arg(QString::fromStdString(src.meta.durationString()));
        auto item = new QListWidgetItem(QIcon(QPixmap::fromImage(src.thumbnail)), summary);
        m_sourceList->addItem(item);
    }

    // Výška seznamu podle počtu položek — ať jsou vidět všechny přidané
    // soubory najednou, ne jen první dvě s nutností scrollovat uvnitř
    // malého vnitřního rámečku (viz sizePolicy Fixed nastavená výš).
    if (m_sourceList->count() > 0) {
        const int rowHeight = m_sourceList->sizeHintForRow(0);
        const int frame = 2 * m_sourceList->frameWidth();
        m_sourceList->setFixedHeight(rowHeight * m_sourceList->count() + frame + 4);
    }
}

void VideoMergePage::onRemoveSelectedSource() {
    const int row = m_sourceList->currentRow();
    if (row < 0 || static_cast<size_t>(row) >= m_sources.size()) {
        return;
    }
    // Odebrání kteréhokoli prvku je vždy bezpečné bez re-validace zbytku
    // — všechny položky už byly ověřené proti PRVNÍMU prvku při přidání,
    // tranzitivně tedy sdílejí rozlišení navzájem, ať se odebere kterýkoli.
    m_sources.erase(m_sources.begin() + static_cast<size_t>(row));

    if (m_sources.empty()) {
        clearSources();
        return;
    }

    refreshSourceList();
    applyRotationPreview();
    m_fpsCombo->setItemText(1,
        QString("Originální (prvního videa, %1 fps)").arg(m_sources.front().meta.fps, 0, 'f', 2));
    updateDefaultFileName();
    updateOutputConflictCheck();
}

void VideoMergePage::clearSources() {
    m_sources.clear();
    m_sourceList->clear();
    m_sourceListContainer->setVisible(false);
    m_settingsContainer->setVisible(false);
    m_metadataPanel->clear();
    m_metadataPanel->setVisible(false);
    m_player->closeVideo();
    m_outputFileNameEdit->clear();
    m_existingFileWarningLabel->setVisible(false);
    m_resizeCombo->setItemText(0, "Originální");
    m_resizeCombo->setItemText(1, "FullHD");
    m_resizeCombo->setItemText(2, "4K");
    m_resizeCombo->setItemText(3, "1280×1024");
    m_resizeCombo->setItemText(4, "1920×870");
    m_fpsCombo->setItemText(1, "Originální");
    updatePrimaryButtonQueueState(false);  // s neprázdnou frontou zůstává aktivní
    m_addToQueueBtn->setEnabled(false);
    updatePlaybackControlsState();
}

void VideoMergePage::updatePlaybackControlsState() {
    const bool hasVideo = m_player->hasVideo();
    m_playPauseBtn->setEnabled(hasVideo);
    m_stopBtn->setEnabled(hasVideo);
}

void VideoMergePage::onAddVideos() {
    const QString startDir = QSettings().value(kSettingsLastDirectoryKey).toString();
    // parent = nullptr — viz stejné odůvodnění u ComparisonPage::onOpenLeftVideo
    // (nativní panel bez rodiče obchází krátký OS-level "dead zone" po
    // zavření sheetu).
    QStringList filePaths = QFileDialog::getOpenFileNames(nullptr,
        "Přidat videa", startDir,
        "Video (*.mp4 *.mkv *.avi *.webm *.mov);;Všechny (*)");

    if (filePaths.isEmpty()) {
        return;
    }
    m_pendingAddPaths += filePaths.mid(1);
    m_player->openVideo(filePaths.first().toStdString());
}

void VideoMergePage::openNextPendingPath() {
    openNextPendingVideo(m_pendingAddPaths, m_player);
}

void VideoMergePage::startGuide() {
    std::vector<GuideStep> steps;
    steps.push_back({.title = "Spojování videí",
        .text = "Nástroj <b>spojí 2 a víc videí</b> v pořadí, ve kterém je přidáte, do jednoho souvislého "
                "výstupu. Průvodce vás provede celým postupem — kdykoli ho můžete ukončit tlačítkem "
                "<b>Zavřít</b> nebo klávesou Esc."});
    steps.push_back({.title = "Přidání videí",
        .text = "Videa přidáte tlačítkem <b>Přidat videa</b> (jde označit víc souborů najednou) nebo je "
                "přetáhnete myší do plochy náhledu. Přidávejte je <b>v pořadí, ve kterém se mají spojit</b> "
                "— pořadí jde změnit jen odebráním a novým přidáním.",
        .target = [this] { return static_cast<QWidget *>(m_addVideoBtn); }});
    steps.push_back({.title = "Vložte videa",
        .text = "Přidejte do plochy náhledu aspoň dvě videa — kliknutím do plochy nebo přetažením souborů. "
                "Všechna videa musí mít <b>shodné rozlišení</b>, jinak je appka odmítne. "
                "Nemáte-li videa po ruce, můžete průvodce tlačítkem <b>Zavřít</b> ukončit.",
        .target = [this] { return static_cast<QWidget *>(m_player); },
        .ready = [this] { return m_sources.size() >= 2; },
        .waitHint = "Průvodce pokračuje sám, jakmile jsou v seznamu aspoň dvě videa.",
        .autoAdvance = true,
        .allowInteraction = true});
    steps.push_back({.title = "Videa ke spojení",
        .text = "Tady vidíte náhled, rozlišení a délku každého přidaného videa v pořadí, v jakém se spojí. "
                "Nepotřebné video odeberete tlačítkem <b>Odebrat vybrané</b> a přidáte znovu ve správném pořadí.",
        .target = [this] { return static_cast<QWidget *>(m_sourceListContainer); }});
    steps.push_back({.title = "Otočení výstupního videa",
        .text = "Otočí obraz o zvolený úhel (<b>doleva</b>, <b>doprava</b> nebo <b>180 stupňů</b>), stejně "
                "pro všechna spojovaná videa. Pokud videa už vypadají správně, nechte <b>Bez otočení</b>.",
        .target = [this] { return static_cast<QWidget *>(m_rotationCombo); }});
    steps.push_back({.title = "Změna rozlišení",
        .text = "Cílový rámeček výstupu (<b>FullHD</b>, <b>4K</b>, <b>1280×1024</b>, <b>1920×870</b>); video se "
                "do něj vejde se zachováním poměru stran. Roletka ukazuje skutečný výsledný rozměr. "
                "Doporučeno <b>Originální</b> (beze změny).",
        .target = [this] { return static_cast<QWidget *>(m_resizeCombo); }});
    steps.push_back({.title = "Snímková frekvence",
        .text = "Kolik snímků za sekundu bude mít výstup. Doporučeno <b>30 fps</b> — zdrojová videa se smí ve fps "
                "lišit, proto je sjednocení praktické. <b>Originální</b> zachová fps prvního přidaného videa.",
        .target = [this] { return static_cast<QWidget *>(m_fpsCombo); }});
    steps.push_back({.title = "Datový tok videa",
        .text = "Kolik dat za sekundu smí výstup zabírat (strop, ne pevný průměr). Doporučeno <b>6 Mbit/s</b> — "
                "nad touhle hranicí mívají slabší přehrávače problém s plynulostí.",
        .target = [this] { return static_cast<QWidget *>(m_bitrateCombo); }});
    steps.push_back({.title = "Zvuk",
        .text = "Jestli výstup zvuk zachová, nebo bude bez zvuku. Doporučeno <b>Vypnout</b> — signage smyčky "
                "typicky běží potichu.",
        .target = [this] { return static_cast<QWidget *>(m_audioCombo); }});
    steps.push_back({.title = "Kam se výsledek uloží",
        .text = "Cílová složka (Downloads, sdílená síťová složka nebo vlastní umístění, která si přidáte "
                "tlačítkem <b>Spravovat umístění…</b>).",
        .target = [this] { return static_cast<QWidget *>(m_outputDirCombo); }});
    steps.push_back({.title = "Existující soubor",
        .text = "Co se stane, když v cílové složce už soubor stejného jména je: <b>Přepsat</b> ho nahradí, "
                "<b>Přejmenovat</b> před název předsadí „NEW_“. Appka navíc nikdy nepřepíše žádné ze zdrojových videí.",
        .target = [this] { return static_cast<QWidget *>(m_existingFileCombo); }});
    steps.push_back({.title = "Kodek pro video",
        .text = "Způsob komprese obrazu. Doporučeno <b>H264</b> — nejširší kompatibilita se staršími a levnými "
                "zařízeními.",
        .target = [this] { return static_cast<QWidget *>(m_codecCombo); }});
    steps.push_back({.title = "Název souboru",
        .text = "Appka navrhne název sama z prvních 5 znaků názvu každého videa (bez přípony), spojených za sebou. "
                "Název můžete kdykoli ručně přepsat. <b>Reset nastavení</b> vrátí roletky na doporučené hodnoty.",
        .target = [this] { return static_cast<QWidget *>(m_outputFileNameEdit); }});
    steps.push_back({.title = "Přehrávání náhledu",
        .text = "Tlačítky <b>Přehrát</b> a <b>Zastavit</b> si můžete prohlédnout náhledové video.",
        .target = [this] { return m_playPauseBtn->parentWidget(); }});
    steps.push_back({.title = "Spojení",
        .text = "Tlačítko <b>Spojit videa</b> spustí spojení všech videí v seznamu. Průběh jde kdykoli pozastavit "
                "nebo zrušit; po dokončení appka výsledný soubor ověří.",
        .target = [this] { return static_cast<QWidget *>(m_mergeBtn); }});
    steps.push_back({.title = "Fronta úkolů",
        .text = "Chcete-li nachystat víc skupin videí, tlačítkem <b>Přidat</b> zařadíte aktuální skupinu do fronty "
                "(seznam se vyprázdní a můžete skládat další). <b>Zobrazit</b> ukáže přehled fronty a "
                "<b>Zpracovat</b> ji spustí.",
        .target = [this] { return m_addToQueueBtn->parentWidget()->parentWidget(); }});
    steps.push_back({.title = "To je vše",
        .text = "Podrobný popis všech voleb najdete v <b>Nápovědě</b>, a průvodce si můžete kdykoli pustit znovu "
                "tlačítkem <b>Průvodce</b>.",
        .target = [this] { return m_helpBtn->parentWidget(); }});

    auto *guide = new GuideOverlay(this, std::move(steps));
    guide->start();
}

void VideoMergePage::onShowHelp() {
    VideoMergeHelpDialog dlg(this);
    dlg.exec();
}

void VideoMergePage::onPlayPause() {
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

void VideoMergePage::onStop() {
    m_player->pause();
    m_player->seekToMs(0);
    m_playPauseBtn->setText("▶ Přehrát");
    m_isPlaying = false;
}

bool VideoMergePage::buildJobFromSources(VideoMergeWorker::Job &outJob, bool warnOnUpscale) {
    if (m_sources.size() < 2) {
        return false;
    }
    const VideoMetadata &refMeta = m_sources.front().meta;

    const bool swapDims = (m_rotationCombo->currentIndex() == 1 || m_rotationCombo->currentIndex() == 2);
    const int rotatedW = swapDims ? refMeta.height : refMeta.width;
    const int rotatedH = swapDims ? refMeta.width : refMeta.height;

    int targetW = 0, targetH = 0;
    computeTargetSize(m_resizeCombo->currentIndex(), rotatedW, rotatedH, targetW, targetH);

    if (warnOnUpscale && (targetW > rotatedW || targetH > rotatedH)) {
        const auto answer = QMessageBox::warning(this, "Spojit videa",
            QString("Zvolené rozlišení (%1×%2) je větší než zdrojová videa "
                    "(%3×%4) — výstup bude zvětšený a může být rozmazaný.\n\n"
                    "Chcete přesto pokračovat?")
                .arg(targetW).arg(targetH).arg(rotatedW).arg(rotatedH),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            return false;
        }
    }

    const QString outputDir = resolveOutputDir();
    if (outputDir.isEmpty() || !QDir(outputDir).exists()) {
        QMessageBox::warning(this, "Spojit videa",
            "Cílová složka není dostupná:\n" + outputDir);
        return false;
    }

    QString fileName = QFileInfo(m_outputFileNameEdit->text().trimmed()).fileName();
    if (fileName.isEmpty()) {
        QMessageBox::warning(this, "Spojit videa", "Zadejte název výstupního souboru.");
        return false;
    }
    if (!fileName.endsWith(".mp4", Qt::CaseInsensitive)) {
        fileName = QFileInfo(fileName).completeBaseName() + ".mp4";
    }

    // Autoritativní rozhodnutí o výstupní cestě — stejná funkce jako živá
    // kontrola v UI, takže se politika "Přepsat/Přejmenovat" ani kolize
    // s frontou nedají obejít tím, že se stav UI nestihl přepočítat.
    const auto resolved = OutputPathResolver::resolve(buildResolverRequest(fileName));
    if (resolved.isBlocking()) {
        QMessageBox::warning(this, "Spojit videa", resolved.message);
        return false;
    }
    const QString outputPath = resolved.path;

    VideoMergeSettings settings;
    settings.targetWidth = targetW;
    settings.targetHeight = targetH;
    settings.targetFps = kFpsValues[std::clamp(m_fpsCombo->currentIndex(), 0,
        static_cast<int>(std::size(kFpsValues)) - 1)];
    settings.bitrateBps = kBitrateMbitValues[std::clamp(m_bitrateCombo->currentIndex(), 0,
        static_cast<int>(std::size(kBitrateMbitValues)) - 1)] * 1'000'000;
    switch (m_rotationCombo->currentIndex()) {
        case 1: settings.rotationDegrees = -90; break;  // Doleva
        case 2: settings.rotationDegrees = 90; break;   // Doprava
        case 3: settings.rotationDegrees = 180; break;  // 180 stupňů
        default: settings.rotationDegrees = 0; break;
    }
    settings.useH265 = m_codecCombo->currentIndex() == 1;
    settings.keepAudio = m_audioCombo->currentIndex() == 1;

    // Zachování zvuku zatím není implementováno (samostatná fáze, viz
    // plán) — okamžitá zpětná vazba tady, ne až chyba z workeru po
    // spuštění progress dialogu.
    if (settings.keepAudio) {
        QMessageBox::warning(this, "Spojit videa",
            "Zachování zvuku při spojování videí zatím není implementováno — "
            "u nastavení \"Zvuk\" prosím zvolte \"Vypnout\".");
        return false;
    }

    QStringList sourcePaths;
    for (const auto &src : m_sources) {
        sourcePaths << src.path;
    }

    outJob.sourcePaths = sourcePaths;
    outJob.settings = settings;
    outJob.outputPath = outputPath;
    outJob.effectiveFps = VideoEncoderCommon::resolveEffectiveFps(refMeta.fps, settings.targetFps);
    return true;
}

void VideoMergePage::onMergeVideos() {
    if (m_sources.size() < 2) {
        return;
    }
    VideoMergeWorker::Job job;
    if (!buildJobFromSources(job, /*warnOnUpscale=*/true)) {
        return;
    }

    // Po úspěšném předání jobu se zdroje vyprázdní — N zdrojů tvoří jeden
    // spotřebovaný úkol, na rozdíl od jednozdrojových nástrojů (Obrázek na
    // video, Převod videa) tu nemá smysl nechávat je "načtené" pro další
    // použití. Job je od téhle chvíle na m_sources nezávislý (vlastní
    // kopie cest).
    clearSources();

    std::vector<VideoMergeWorker::Job> jobs;
    jobs.push_back(std::move(job));
    runEncodeSession(std::move(jobs));
}

void VideoMergePage::onAddToQueue() {
    if (m_sources.size() < 2) {
        return;
    }
    VideoMergeWorker::Job job;
    if (!buildJobFromSources(job, /*warnOnUpscale=*/true)) {
        return;
    }

    // Kolize výstupu se zdroji i výstupy už čekajících úkolů řeší
    // OutputPathResolver uvnitř buildJobFromSources() (dostane frontu přes
    // buildResolverRequest). Zbývá jen opačný směr: existující úkol ve
    // frontě by přepsal některý ZE ZDROJŮ toho nového — ten resolver
    // z principu vyřešit nemůže, protože by musel měnit už zařazený úkol.
    for (const auto &queued : m_queue) {
        for (const QString &newSrc : job.sourcePaths) {
            if (OutputPathResolver::samePath(queued.job.outputPath, newSrc)) {
                QMessageBox::warning(this, "Přidat do fronty",
                    QString("Úkol už čekající ve frontě (%1) by přepsal jedno ze zdrojových "
                            "videí tohoto nového úkolu — zvolte pro něj jiný název nebo "
                            "frontu nejdřív zpracujte.")
                        .arg(QFileInfo(queued.job.outputPath).fileName()));
                return;
            }
        }
    }

    QueuedItem item;
    item.thumbnail = m_sources.front().thumbnail;
    item.summary = QString("%1 videí → %2  —  %3×%4, %5 fps")
        .arg(job.sourcePaths.size())
        .arg(QFileInfo(job.outputPath).fileName())
        .arg(job.settings.targetWidth > 0 ? job.settings.targetWidth : m_sources.front().meta.width)
        .arg(job.settings.targetHeight > 0 ? job.settings.targetHeight : m_sources.front().meta.height)
        .arg(job.effectiveFps);
    item.job = std::move(job);
    m_queue.push_back(std::move(item));

    clearSources();

    updatePrimaryButtonQueueState(false);
    m_showQueueBtn->setEnabled(true);
    refreshQueueDialog();
}

void VideoMergePage::onProcessQueue() {
    if (m_queue.empty()) {
        return;
    }
    // Obranná kontrola i tady, pro jistotu, kdyby se fronta mezitím změnila
    // jinak než přes UI (odebrání položek v QueueDialog) — projít všechny
    // dvojice: žádný úkol nesmí přepsat žádný ZE ZDROJŮ ani výstup jiného
    // úkolu.
    for (size_t i = 0; i < m_queue.size(); ++i) {
        for (size_t j = 0; j < m_queue.size(); ++j) {
            if (i == j) continue;
            bool conflict = false;
            for (const QString &src : m_queue[j].job.sourcePaths) {
                if (OutputPathResolver::samePath(m_queue[i].job.outputPath, src)) {
                    conflict = true;
                    break;
                }
            }
            if (conflict) {
                QMessageBox::warning(this, "Zpracovat frontu",
                    QString("Úkol %1 by přepsal jedno ze zdrojových videí úkolu %2 — frontu "
                            "nelze spustit. Opravte název/cestu a zkuste to znovu.")
                        .arg(QFileInfo(m_queue[i].job.outputPath).fileName())
                        .arg(j + 1));
                return;
            }
            if (j > i && OutputPathResolver::samePath(m_queue[i].job.outputPath,
                                                      m_queue[j].job.outputPath)) {
                QMessageBox::warning(this, "Zpracovat frontu",
                    QString("Dva úkoly ve frontě míří na stejný výstupní soubor (%1) — "
                            "frontu nelze spustit, jeden z nich by po sobě zanechal jen "
                            "polovinu práce. Opravte název a zkuste to znovu.")
                        .arg(QFileInfo(m_queue[i].job.outputPath).fileName()));
                return;
            }
        }
    }

    std::vector<VideoMergeWorker::Job> jobs;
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

void VideoMergePage::clearQueue() {
    m_queue.clear();
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(false);
    if (m_queueDialog) {
        m_queueDialog->close();
    }
}

void VideoMergePage::refreshQueueDialog() {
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

void VideoMergePage::onShowQueue() {
    refreshQueueDialog();
    if (m_queueDialog) {
        m_queueDialog->show();
        m_queueDialog->raise();
    }
}

void VideoMergePage::runEncodeSession(std::vector<VideoMergeWorker::Job> jobs) {
    // Průběh, vlákno, historie, notifikace i otevření Finderu řeší
    // sdílený EncodeSession::run() — tady zbývá jen stav tlačítek
    // stránky, ten má každá dlaždice vlastní.
    m_backBtn->setEnabled(false);
    m_mergeBtn->setEnabled(false);
    m_addToQueueBtn->setEnabled(false);
    m_showQueueBtn->setEnabled(false);

    EncodeSession::run<VideoMergeWorker>(this, std::move(jobs), {
        "Spojuji videa",
        "Spojit videa",
        "Spojování videí",
        "videí",
        "Video vytvořeno: %1",
    });

    m_backBtn->setEnabled(true);
    m_mergeBtn->setEnabled(!m_sources.empty() && m_sources.size() >= 2);
    m_addToQueueBtn->setEnabled(!m_sources.empty() && m_sources.size() >= 2);
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(!m_queue.empty());
}

