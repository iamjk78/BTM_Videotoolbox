#include "LedRingPage.hpp"
#include "ToolbarStyle.hpp"
#include "ComboBoxStyle.hpp"
#include "OutputLocations.hpp"
#include "OutputLocationsDialog.hpp"
#include "VideoPlayerWidget.hpp"
#include "MetadataPanel.hpp"
#include "FrameZoomDialog.hpp"
#include "LedRingWorker.hpp"
#include "EncodeSessionRunner.hpp"
#include "LedRingHelpDialog.hpp"
#include "GuideOverlay.hpp"
#include "ScrollToTopButton.hpp"
#include "../core/VideoEncoderCommon.hpp"
#include "../core/VideoMetadata.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPushButton>
#include <QComboBox>
#include <QCheckBox>
#include <QLineEdit>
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
#include <algorithm>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastVideo/directory";

constexpr const char *kSettingsCodecKey = "ledRing/codec";
constexpr const char *kSettingsBitrateKey = "ledRing/bitrate";
constexpr const char *kSettingsOutputDirKey = "ledRing/outputDir";
constexpr const char *kSettingsExistingFileKey = "ledRing/existingFile";
constexpr const char *kSettingsModeKey = "ledRing/mode";
constexpr const char *kSettingsOutputFinalKey = "ledRing/outputFinal";
constexpr const char *kSettingsOutputRingPreviewKey = "ledRing/outputRingPreview";
constexpr const char *kSettingsOutputSeamDetailKey = "ledRing/outputSeamDetail";
constexpr const char *kSettingsOutputSeamLoopKey = "ledRing/outputSeamLoop";

constexpr int kDefaultCodecIndex = 0;         // H264
constexpr int kDefaultBitrateIndex = 0;       // 6 Mbit/s
constexpr int kDefaultExistingFileIndex = 1;  // Přejmenovat (nepřepíše cizí soubor)
// Zkontrolovat grafiku (0) je výchozí — čistá kontrola zdroje bez
// jakéhokoli přeskládání pixelů; Upravit grafiku (1) je dnešní chování.
constexpr int kDefaultModeIndex = 0;
constexpr bool kDefaultOutputChecked = true;  // všechny 4 výstupy zaškrtnuté

constexpr int kBitrateMbitValues[] = {6, 10, 15, 20, 25};

}  // namespace

LedRingPage::LedRingPage(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
    setupConnections();
    onModeChanged();  // zašedí Final checkbox podle výchozího režimu hned od začátku, ne až po prvním vloženém videu
}

void LedRingPage::createLayout() {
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

    m_addVideosBtn = new QPushButton("🎬 Vložit videa", this);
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

    m_buildBtn = new QPushButton("⭕ Vytvořit pro LED prstenec", this);
    m_buildBtn->setStyleSheet(primaryBtnStyle);
    m_buildBtn->setEnabled(false);  // dokud není vloženo aspoň jedno video

    auto primaryGroup = makeIsland(this, primaryGroupFrameStyle);
    auto primaryGroupLayout = islandLayout(primaryGroup);
    primaryGroupLayout->addWidget(m_buildBtn);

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

    // Seznam vložených videí — klik položku přehraje v náhledu.
    m_sourceListContainer = new QWidget(content);
    auto sourceListLayout = new QVBoxLayout(m_sourceListContainer);
    sourceListLayout->setContentsMargins(0, 0, 0, 0);
    sourceListLayout->addWidget(new QLabel(
        "Videa ke zpracování (klik na položku ji přehraje)", this));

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

    constexpr int kComboMinWidthMode = 190;

    auto modeRow = new QHBoxLayout();
    m_modeCombo = new QComboBox(this);
    m_modeCombo->addItems({"Zkontrolovat grafiku", "Upravit grafiku"});
    m_modeCombo->setMinimumWidth(kComboMinWidthMode);
    modeRow->addWidget(m_modeCombo);
    modeRow->addWidget(new QLabel(
        "Zkontrolovat = jen náhledy, beze změny pozic pixelů. "
        "Upravit = přeskládá segmenty a vyrobí i finální video pro přehrávač.", this), 1);
    settingsContainerLayout->addLayout(modeRow);
    settingsContainerLayout->addSpacing(8);

    auto outputsRow = new QHBoxLayout();
    outputsRow->addWidget(new QLabel("Vyrobit:", this));
    m_outputFinalCheck = new QCheckBox("Finální video", this);
    m_outputRingPreviewCheck = new QCheckBox("Náhled prstence", this);
    m_outputSeamDetailCheck = new QCheckBox("Náhled spoje", this);
    m_outputSeamLoopCheck = new QCheckBox("Náhled spoje ve smyčce", this);
    outputsRow->addWidget(m_outputFinalCheck);
    outputsRow->addWidget(m_outputRingPreviewCheck);
    outputsRow->addWidget(m_outputSeamDetailCheck);
    outputsRow->addWidget(m_outputSeamLoopCheck);
    outputsRow->addStretch();
    settingsContainerLayout->addLayout(outputsRow);
    settingsContainerLayout->addSpacing(8);

    // Co konkrétně se z každého videa vyrobí, podle právě vybraných
    // výstupů — přepočítává se v updateOutputConflictCheck().
    m_outputsHintLabel = new QLabel(this);
    m_outputsHintLabel->setStyleSheet("color: #6b7280; font-size: 11px;");
    m_outputsHintLabel->setWordWrap(true);
    settingsContainerLayout->addWidget(m_outputsHintLabel);
    settingsContainerLayout->addSpacing(8);

    auto settingsGrid = new QGridLayout();
    settingsGrid->setHorizontalSpacing(12);
    settingsGrid->setVerticalSpacing(10);

    constexpr int kComboMinWidth = 190;

    m_codecCombo = new QComboBox(this);
    m_codecCombo->addItems({"H264", "H265"});
    applyComboDefaultHighlight(m_codecCombo, kDefaultCodecIndex);
    m_codecCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_codecCombo, 0, 0);
    settingsGrid->addWidget(new QLabel("Kodek pro video", this), 0, 1);

    m_bitrateCombo = new QComboBox(this);
    m_bitrateCombo->addItems({"6 Mbit/s", "10 Mbit/s", "15 Mbit/s", "20 Mbit/s", "25 Mbit/s"});
    applyComboDefaultHighlight(m_bitrateCombo, kDefaultBitrateIndex);
    m_bitrateCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_bitrateCombo, 1, 0);
    settingsGrid->addWidget(new QLabel("Datový tok videa", this), 1, 1);

    m_outputDirCombo = new QComboBox(this);
    m_outputDirCombo->setMinimumWidth(kComboMinWidth);
    OutputLocations::installLocationComboHighlighting(m_outputDirCombo);
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    settingsGrid->addWidget(m_outputDirCombo, 2, 0);
    settingsGrid->addWidget(new QLabel("Kam se uloží videosoubory", this), 2, 1);
    m_manageLocationsBtn = new QPushButton("⚙ Spravovat umístění…", this);
    m_manageLocationsBtn->setStyleSheet(compactBtnStyle);
    settingsGrid->addWidget(m_manageLocationsBtn, 2, 2);

    m_existingFileCombo = new QComboBox(this);
    m_existingFileCombo->addItems({"Přepsat", "Přejmenovat"});
    applyComboDefaultHighlight(m_existingFileCombo, kDefaultExistingFileIndex);
    m_existingFileCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_existingFileCombo, 3, 0);
    settingsGrid->addWidget(new QLabel("Postup v případě existujícího názvu videosouboru", this), 3, 1);

    settingsGrid->setColumnStretch(1, 1);
    settingsContainerLayout->addLayout(settingsGrid);

    auto resetGroup = makeIsland(this);
    auto resetGroupLayout = islandLayout(resetGroup);

    m_resetSettingsBtn = new QPushButton("↺ Reset nastavení", this);
    m_resetSettingsBtn->setStyleSheet(groupBtnStyle);
    resetGroupLayout->addWidget(m_resetSettingsBtn);

    // Sdílený základ názvu pro všechny vložené zdroje najednou — prázdné
    // pole nechává každému zdroji jeho vlastní odvozený název.
    m_outputFileNameEdit = new QLineEdit(this);
    m_outputFileNameEdit->setMinimumWidth(220);
    m_outputFileNameEdit->setPlaceholderText("(ponechat prázdné = název podle zdroje)");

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

void LedRingPage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, &LedRingPage::backRequested);
    connect(m_addVideosBtn, &QPushButton::clicked, this, &LedRingPage::onAddVideos);
    connect(m_playPauseBtn, &QPushButton::clicked, this, &LedRingPage::onPlayPause);
    connect(m_stopBtn, &QPushButton::clicked, this, &LedRingPage::onStop);
    connect(m_guideBtn, &QPushButton::clicked, this, &LedRingPage::startGuide);
    connect(m_helpBtn, &QPushButton::clicked, this, &LedRingPage::onShowHelp);
    connect(m_removeSourceBtn, &QPushButton::clicked, this, &LedRingPage::onRemoveSelectedSource);
    connect(m_sourceList, &QListWidget::itemClicked, this, &LedRingPage::onSourceRowClicked);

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
        updatePlaybackControlsState();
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

        // Klik na už přidanou položku znovu otevře stejnou cestu do náhledu
        // (jen přehrání), nesmí se ale přidat podruhé.
        const bool alreadyPresent = std::any_of(m_sources.begin(), m_sources.end(),
            [&](const RingSource &s) { return OutputPathResolver::samePath(s.path, path); });

        if (!alreadyPresent) {
            // Rozlišení hlídá i encoder, ale odmítnout zdroj až po spuštění
            // celé dávky by uživatele zbytečně nechalo čekat — a hlavně by
            // se v seznamu tvářil jako v pořádku.
            if (meta.width != 1920 || meta.height != 1080) {
                QMessageBox::warning(this, "LED prstenec",
                    QString("Video %1 má rozlišení %2×%3.\n\n"
                            "LED prstenec vyžaduje přesně 1920×1080 — obsah je v něm "
                            "uložený jako čtyři segmenty 720×240.")
                        .arg(QFileInfo(path).fileName()).arg(meta.width).arg(meta.height));
                updatePlaybackControlsState();
                openNextPendingPath();
                return;
            }

            RingSource src;
            src.path = path;
            src.meta = meta;
            src.thumbnail = m_player->currentFrameImage().scaled(
                64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            src.outputBaseName = QFileInfo(path).completeBaseName();
            m_sources.push_back(src);
            refreshSourceList();
            m_sourceListContainer->setVisible(true);

            m_settingsContainer->setVisible(true);
            restoreComboSettings();
            updateOutputConflictCheck();
            QSettings().setValue(kSettingsLastDirectoryKey, QFileInfo(path).absolutePath());
        }

        updatePlaybackControlsState();
        openNextPendingPath();
    });

    connect(m_modeCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            saveComboSetting(kSettingsModeKey, index);
            onModeChanged();
        });
    connect(m_outputFinalCheck, &QCheckBox::toggled, this, [this](bool checked) {
        QSettings().setValue(kSettingsOutputFinalKey, checked);
        updateOutputConflictCheck();
    });
    connect(m_outputRingPreviewCheck, &QCheckBox::toggled, this, [this](bool checked) {
        QSettings().setValue(kSettingsOutputRingPreviewKey, checked);
        updateOutputConflictCheck();
    });
    connect(m_outputSeamDetailCheck, &QCheckBox::toggled, this, [this](bool checked) {
        QSettings().setValue(kSettingsOutputSeamDetailKey, checked);
        updateOutputConflictCheck();
    });
    connect(m_outputSeamLoopCheck, &QCheckBox::toggled, this, [this](bool checked) {
        QSettings().setValue(kSettingsOutputSeamLoopKey, checked);
        updateOutputConflictCheck();
    });
    connect(m_outputFileNameEdit, &QLineEdit::textChanged, this,
        [this] { updateOutputConflictCheck(); });

    connect(m_codecCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) { saveComboSetting(kSettingsCodecKey, index); });
    connect(m_bitrateCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) { saveComboSetting(kSettingsBitrateKey, index); });
    connect(m_outputDirCombo, &QComboBox::currentIndexChanged, this,
        [this](int) {
            QSettings().setValue(kSettingsOutputDirKey, m_outputDirCombo->currentData().toString());
            updateOutputConflictCheck();
        });
    connect(m_manageLocationsBtn, &QPushButton::clicked, this, &LedRingPage::onManageOutputLocations);
    connect(m_existingFileCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            saveComboSetting(kSettingsExistingFileKey, index);
            updateOutputConflictCheck();
        });

    connect(m_resetSettingsBtn, &QPushButton::clicked, this, &LedRingPage::onResetSettings);
    connect(m_buildBtn, &QPushButton::clicked, this, &LedRingPage::onBuildOutputs);
}

void LedRingPage::saveComboSetting(const QString &key, int index) {
    QSettings().setValue(key, index);
}

void LedRingPage::restoreComboSettings() {
    m_modeCombo->setCurrentIndex(
        clampedComboSetting(m_modeCombo, kSettingsModeKey, kDefaultModeIndex));
    m_outputFinalCheck->setChecked(
        QSettings().value(kSettingsOutputFinalKey, kDefaultOutputChecked).toBool());
    m_outputRingPreviewCheck->setChecked(
        QSettings().value(kSettingsOutputRingPreviewKey, kDefaultOutputChecked).toBool());
    m_outputSeamDetailCheck->setChecked(
        QSettings().value(kSettingsOutputSeamDetailKey, kDefaultOutputChecked).toBool());
    m_outputSeamLoopCheck->setChecked(
        QSettings().value(kSettingsOutputSeamLoopKey, kDefaultOutputChecked).toBool());
    onModeChanged();  // zašedí/zpřístupní Final checkbox podle obnoveného režimu

    m_codecCombo->setCurrentIndex(
        clampedComboSetting(m_codecCombo, kSettingsCodecKey, kDefaultCodecIndex));
    m_bitrateCombo->setCurrentIndex(
        clampedComboSetting(m_bitrateCombo, kSettingsBitrateKey, kDefaultBitrateIndex));
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    m_existingFileCombo->setCurrentIndex(
        clampedComboSetting(m_existingFileCombo, kSettingsExistingFileKey, kDefaultExistingFileIndex));
}

void LedRingPage::onModeChanged() {
    // V "Zkontrolovat grafiku" se checkbox jen ZAŠEDÍ (setEnabled), NE
    // odškrtne — zapamatovaná hodnota tak přežije přepnutí zpátky do
    // "Upravit grafiku" beze změny a bez zbytečného zápisu do QSettings.
    // Finální video se v tomhle režimu negeneruje bez ohledu na to, co
    // checkbox aktuálně ukazuje — to vynucuje selectedOutputs().
    const bool editMode = m_modeCombo->currentIndex() == 1;
    m_outputFinalCheck->setEnabled(editMode);
    updateOutputConflictCheck();
}

void LedRingPage::onResetSettings() {
    m_modeCombo->setCurrentIndex(kDefaultModeIndex);
    m_outputFinalCheck->setChecked(kDefaultOutputChecked);
    m_outputRingPreviewCheck->setChecked(kDefaultOutputChecked);
    m_outputSeamDetailCheck->setChecked(kDefaultOutputChecked);
    m_outputSeamLoopCheck->setChecked(kDefaultOutputChecked);
    m_outputFileNameEdit->clear();
    m_codecCombo->setCurrentIndex(kDefaultCodecIndex);
    m_bitrateCombo->setCurrentIndex(kDefaultBitrateIndex);
    m_outputDirCombo->setCurrentIndex(m_outputDirCombo->findData(QString(OutputLocations::kDownloadsId)));
    m_existingFileCombo->setCurrentIndex(kDefaultExistingFileIndex);

    // Reset musí přepsat i zapamatované hodnoty — jinak by se po restartu
    // appky vrátily ty nastavené před resetem.
    saveComboSetting(kSettingsModeKey, kDefaultModeIndex);
    QSettings().setValue(kSettingsOutputFinalKey, kDefaultOutputChecked);
    QSettings().setValue(kSettingsOutputRingPreviewKey, kDefaultOutputChecked);
    QSettings().setValue(kSettingsOutputSeamDetailKey, kDefaultOutputChecked);
    QSettings().setValue(kSettingsOutputSeamLoopKey, kDefaultOutputChecked);
    saveComboSetting(kSettingsCodecKey, kDefaultCodecIndex);
    saveComboSetting(kSettingsBitrateKey, kDefaultBitrateIndex);
    QSettings().setValue(kSettingsOutputDirKey, QString(OutputLocations::kDownloadsId));
    saveComboSetting(kSettingsExistingFileKey, kDefaultExistingFileIndex);

    onModeChanged();  // zavolá i updateOutputConflictCheck()
}

void LedRingPage::onManageOutputLocations() {
    const QString currentId = m_outputDirCombo->currentData().toString();
    OutputLocationsDialog dialog(this);
    dialog.exec();
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, currentId);
}

QString LedRingPage::resolveOutputDir() const {
    return OutputLocations::pathForId(m_outputDirCombo->currentData().toString());
}

std::vector<LedRingOutput> LedRingPage::selectedOutputs() const {
    std::vector<LedRingOutput> outputs;
    // Final se do výběru dostane, jen když je aktivní režim "Upravit
    // grafiku" — bez ohledu na to, jestli zůstal zaškrtnutý z doby, kdy
    // byl naposledy dostupný (viz onModeChanged()).
    if (m_modeCombo->currentIndex() == 1 && m_outputFinalCheck->isChecked()) {
        outputs.push_back(LedRingOutput::Final);
    }
    if (m_outputRingPreviewCheck->isChecked()) {
        outputs.push_back(LedRingOutput::RingPreview);
    }
    if (m_outputSeamDetailCheck->isChecked()) {
        outputs.push_back(LedRingOutput::SeamDetail);
    }
    if (m_outputSeamLoopCheck->isChecked()) {
        outputs.push_back(LedRingOutput::SeamLoop);
    }
    return outputs;
}

std::vector<OutputPathResolver::Result> LedRingPage::resolveAllOutputs() const {
    const auto outputs = selectedOutputs();
    const QString sharedBase = m_outputFileNameEdit->text().trimmed();

    std::vector<OutputPathResolver::Result> results;
    results.reserve(m_sources.size() * outputs.size());

    const QString outputDir = resolveOutputDir();
    const auto policy = m_existingFileCombo->currentIndex() == 0
        ? OutputPathResolver::ExistingFilePolicy::Overwrite
        : OutputPathResolver::ExistingFilePolicy::Rename;

    QStringList protectedSources;
    for (const auto &src : m_sources) {
        protectedSources << src.path;
    }
    QStringList reservedOutputs;

    for (const auto &src : m_sources) {
        // Prázdné sdílené pole = každý zdroj používá svůj vlastní název;
        // vyplněné = stejný základ pro VŠECHNY zdroje (kolize mezi nimi
        // řeší reservedOutputs/auto-rename politika níž).
        const QString base = sharedBase.isEmpty()
            ? src.outputBaseName
            : QFileInfo(sharedBase).completeBaseName();

        for (const LedRingOutput output : outputs) {
            OutputPathResolver::Request request;
            request.outputDir = outputDir;
            request.fileName = base +
                QString::fromStdString(LedRingEncoder::fileNameSuffixFor(output)) + ".mp4";
            request.policy = policy;
            request.sourcePath = src.path;
            request.protectedSources = protectedSources;
            request.reservedOutputs = reservedOutputs;

            const auto result = OutputPathResolver::resolve(request);
            // Ať se vybrané výstupy jednoho zdroje ani zdroje mezi sebou
            // navzájem nepřepíšou v rámci jedné dávky.
            reservedOutputs << result.path;
            results.push_back(result);
        }
    }
    return results;
}

void LedRingPage::updateOutputConflictCheck() {
    m_existingFileWarningLabel->setVisible(false);
    m_hasBlockingConflict = false;

    const bool hasSources = !m_sources.empty();
    const auto outputs = selectedOutputs();

    QStringList outputDescriptions;
    for (const LedRingOutput output : outputs) {
        int w = 0, h = 0;
        LedRingEncoder::canvasSizeFor(output, w, h);
        QString name;
        switch (output) {
            case LedRingOutput::Final: name = "finální video pro LED"; break;
            case LedRingOutput::RingPreview: name = "náhled celého prstence"; break;
            case LedRingOutput::SeamDetail: name = "náhled spoje"; break;
            case LedRingOutput::SeamLoop: name = "náhled spoje ve smyčce"; break;
        }
        outputDescriptions << QString("%1 (%2×%3)").arg(name).arg(w).arg(h);
    }
    m_outputsHintLabel->setText(
        outputs.empty()
            ? QString("Vyberte aspoň jeden výstup výše.")
            : QString("Z každého videa vznikne: %1.%2")
                  .arg(outputDescriptions.join(", "))
                  .arg(hasSources
                           ? QString("  Celkem: %1 souborů.").arg(m_sources.size() * outputs.size())
                           : QString()));

    if (outputs.empty()) {
        m_buildBtn->setEnabled(false);
        return;
    }

    const QString outputDir = resolveOutputDir();
    if (!hasSources || outputDir.isEmpty() || !QDir(outputDir).exists()) {
        m_buildBtn->setEnabled(false);
        if (hasSources && (outputDir.isEmpty() || !QDir(outputDir).exists())) {
            m_existingFileWarningLabel->setText("Cílová složka není dostupná:\n" + outputDir);
            m_existingFileWarningLabel->setVisible(true);
        }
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

    m_hasBlockingConflict = blockingCount > 0;
    m_buildBtn->setEnabled(blockingCount == 0);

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

bool LedRingPage::buildJobsFromSources(std::vector<LedRingWorker::Job> &outJobs) {
    outJobs.clear();
    if (m_sources.empty()) {
        return false;
    }

    const auto outputs = selectedOutputs();
    if (outputs.empty()) {
        QMessageBox::warning(this, "LED prstenec", "Vyberte aspoň jeden výstup.");
        return false;
    }

    const QString outputDir = resolveOutputDir();
    if (outputDir.isEmpty() || !QDir(outputDir).exists()) {
        QMessageBox::warning(this, "LED prstenec",
            "Cílová složka není dostupná:\n" + outputDir);
        return false;
    }

    // Autoritativní rozhodnutí o výstupních cestách — stejná funkce jako
    // živá kontrola v UI, takže se politika "Přepsat/Přejmenovat" nedá
    // obejít tím, že se stav UI nestihl přepočítat.
    const auto results = resolveAllOutputs();
    for (const auto &result : results) {
        if (result.isBlocking()) {
            QMessageBox::warning(this, "LED prstenec", result.message);
            return false;
        }
    }

    LedRingSettings baseSettings;
    baseSettings.useH265 = m_codecCombo->currentIndex() == 1;
    baseSettings.bitrateBps = kBitrateMbitValues[std::clamp(m_bitrateCombo->currentIndex(), 0,
        static_cast<int>(std::size(kBitrateMbitValues)) - 1)] * 1'000'000;
    // Netýká se Final (v Upravit grafiku vždy false, jinak se nevytváří) —
    // jen RingPreview mění pořadí segmentů podle režimu.
    baseSettings.naturalSegmentOrder = m_modeCombo->currentIndex() != 1;

    outJobs.reserve(m_sources.size() * outputs.size());
    size_t resultIndex = 0;
    for (const auto &src : m_sources) {
        for (const LedRingOutput output : outputs) {
            LedRingWorker::Job job;
            job.sourcePath = src.path;
            job.settings = baseSettings;
            job.settings.output = output;
            job.outputPath = results[resultIndex++].path;
            job.sourceDurationMs = src.meta.durationMs;
            job.effectiveFps = VideoEncoderCommon::resolveEffectiveFps(src.meta.fps, 0);
            outJobs.push_back(std::move(job));
        }
    }
    return true;
}

void LedRingPage::onBuildOutputs() {
    std::vector<LedRingWorker::Job> jobs;
    if (!buildJobsFromSources(jobs)) {
        return;
    }
    runEncodeSession(std::move(jobs));
}

void LedRingPage::runEncodeSession(std::vector<LedRingWorker::Job> jobs) {
    m_buildBtn->setEnabled(false);
    m_addVideosBtn->setEnabled(false);

    EncodeSession::Labels labels;
    labels.progressAction = "Vytvářím obsah pro LED prstenec";
    labels.dialogTitle = "LED prstenec";
    labels.historyTool = "LED prstenec";
    labels.itemsGenitive = "souborů";
    labels.singleDone = "Soubor vytvořen: %1";

    EncodeSession::run<LedRingWorker>(this, std::move(jobs), labels);

    m_addVideosBtn->setEnabled(true);
    clearSources();
}

void LedRingPage::refreshSourceList() {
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
        // Výška seznamu podle počtu položek — ať se nikdy neroluje uvnitř
        // (stránka má vlastní scroll area).
        const int rowHeight = m_sourceList->sizeHintForRow(0);
        m_sourceList->setFixedHeight(rowHeight * m_sourceList->count() + 8);
    }
    m_removeSourceBtn->setEnabled(m_sourceList->count() > 0);
}

void LedRingPage::clearSources() {
    m_sources.clear();
    m_pendingAddPaths.clear();
    m_sourceList->clear();
    m_sourceListContainer->setVisible(false);
    m_settingsContainer->setVisible(false);
    m_metadataPanel->clear();
    m_metadataPanel->setVisible(false);
    m_player->closeVideo();
    m_playPauseBtn->setText("▶ Přehrát");
    m_isPlaying = false;
    updatePlaybackControlsState();
    updateOutputConflictCheck();
}

void LedRingPage::updatePlaybackControlsState() {
    const bool hasVideo = m_player->hasVideo();
    m_playPauseBtn->setEnabled(hasVideo);
    m_stopBtn->setEnabled(hasVideo);
}

void LedRingPage::openNextPendingPath() {
    openNextPendingVideo(m_pendingAddPaths, m_player);
}

void LedRingPage::onAddVideos() {
    const QString startDir = QSettings().value(kSettingsLastDirectoryKey).toString();
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, "Vyberte videa (1920×1080)", startDir,
        "Video (*.mp4 *.mov *.mkv *.avi *.m4v *.webm);;Všechny soubory (*)");
    if (paths.isEmpty()) {
        return;
    }
    m_pendingAddPaths += paths;
    openNextPendingPath();
}

void LedRingPage::startGuide() {
    std::vector<GuideStep> steps;
    steps.push_back({.title = "LED prstenec",
        .text = "Kruhová LED obrazovka je pás ze <b>čtyř segmentů 720×240 px</b>, které jsou ve FullHD videu "
                "uložené jako mřížka 2×2. Nástroj z takového zdroje vyrobí <b>finální video pro přehrávač</b> "
                "a kontrolní náhledy. Průvodce vás provede celým postupem — "
                "kdykoli ho můžete ukončit tlačítkem <b>Zavřít</b> nebo klávesou Esc."});
    steps.push_back({.title = "Vložení videí",
        .text = "Videa vložíte tlačítkem <b>Vložit videa</b> (jde vybrat víc souborů najednou) "
                "nebo je přetáhnete myší do plochy náhledu.",
        .target = [this] { return static_cast<QWidget *>(m_addVideosBtn); }});
    steps.push_back({.title = "Vložte video",
        .text = "Vložte do plochy náhledu aspoň jedno video — kliknutím do plochy nebo přetažením souboru. "
                "Zdroj musí mít přesně <b>1920×1080</b>, video s jiným rozlišením nástroj odmítne rovnou při vkládání. "
                "Pokud vhodné video po ruce nemáte, můžete průvodce ukončit tlačítkem <b>Zavřít</b>.",
        .target = [this] { return static_cast<QWidget *>(m_player); },
        .ready = [this] { return !m_sources.empty(); },
        .waitHint = "Průvodce pokračuje sám, jakmile je v seznamu aspoň jedno video.",
        .autoAdvance = true,
        .allowInteraction = true});
    steps.push_back({.title = "Seznam videí",
        .text = "Tady jsou všechna vložená videa. Kliknutím na položku se video přehraje v náhledu, "
                "tlačítkem <b>Odebrat vybrané</b> ho ze seznamu odstraníte.",
        .target = [this] { return static_cast<QWidget *>(m_sourceListContainer); }});
    steps.push_back({.title = "Přehrávání",
        .text = "Tlačítky <b>Přehrát</b> a <b>Zastavit</b> si zdroj v náhledu přehrajete a zkontrolujete.",
        .target = [this] { return m_playPauseBtn->parentWidget(); }});
    steps.push_back({.title = "Režim",
        .text = "<b>Zkontrolovat grafiku</b> (výchozí) nic nepřeskládává, jen vyrobí náhledy v přirozeném pořadí "
                "segmentů 1, 2, 3, 4 — finální video se v tomto režimu nevytváří. <b>Upravit grafiku</b> segmenty "
                "přeskládá do pořadí, ve kterém je čte LED prstenec, a umí vyrobit i finální video.",
        .target = [this] { return static_cast<QWidget *>(m_modeCombo); }});
    steps.push_back({.title = "Finální video",
        .text = "Video <b>1920×1080</b>, které se nahrává do přehrávače. Jde zaškrtnout jen v režimu "
                "<b>Upravit grafiku</b> — jinak je zašedlé. Segmenty jsou v něm přeskládané o jednu pozici "
                "(2, 3, 4, 1) na černém plátně.",
        .target = [this] { return static_cast<QWidget *>(m_outputFinalCheck); }});
    steps.push_back({.title = "Náhled prstence",
        .text = "Video <b>1920×160</b> s celým rozvinutým prstencem v jednom pruhu. V režimu Upravit grafiku jsou "
                "segmenty v pořadí 2, 3, 4, 1, ve Zkontrolovat grafiku v pořadí 1, 2, 3, 4.",
        .target = [this] { return static_cast<QWidget *>(m_outputRingPreviewCheck); }});
    steps.push_back({.title = "Náhledy spoje",
        .text = "<b>Náhled spoje</b> (1440×240, bez zmenšení) ukazuje konec pásu vlevo a jeho začátek vpravo — "
                "podle něj poznáte, zda spoj navazuje. <b>Náhled spoje ve smyčce</b> (1920×106) obsah poskládá dokola "
                "se žlutými svislými čárami v místech, kde se prstenec uzavírá. Oba jsou stejné v obou režimech. "
                "Popisek pod políčky vždy ukazuje, kolik souborů se vyrobí.",
        .target = [this] { return static_cast<QWidget *>(m_outputSeamDetailCheck); }});
    steps.push_back({.title = "Název souboru",
        .text = "Nepovinný společný základ názvu pro všechna vložená videa. Prázdné pole znamená, že každé video "
                "použije název podle svého zdroje. Finální video má holý název, náhledy mají rozlišovací příponu.",
        .target = [this] { return static_cast<QWidget *>(m_outputFileNameEdit); }});
    steps.push_back({.title = "Kodek",
        .text = "<b>H264</b> (výchozí) přehraje prakticky cokoli. <b>H265</b> dá při stejné kvalitě menší soubor, "
                "ale starší přehrávače ho nemusí zvládnout — vyplatí se ověřit na konkrétním zařízení.",
        .target = [this] { return static_cast<QWidget *>(m_codecCombo); }});
    steps.push_back({.title = "Datový tok",
        .text = "Strop pro množství dat za sekundu. Výchozí <b>6 Mbit/s</b> stačí — kóduje se na konstantní "
                "kvalitu, takže soubor bývá menší a datový tok se uplatní jen u nejnáročnějších scén.",
        .target = [this] { return static_cast<QWidget *>(m_bitrateCombo); }});
    steps.push_back({.title = "Kam se soubory uloží",
        .text = "Cílová složka (Downloads nebo vlastní umístění, která si přidáte tlačítkem "
                "<b>Spravovat umístění…</b>).",
        .target = [this] { return static_cast<QWidget *>(m_outputDirCombo); }});
    steps.push_back({.title = "Existující soubor",
        .text = "Co se stane, když v cílové složce už soubor stejného jména je: <b>Přejmenovat</b> (výchozí) "
                "předsadí před název „NEW_“, dokud není jméno volné, <b>Přepsat</b> existující soubor nahradí.",
        .target = [this] { return static_cast<QWidget *>(m_existingFileCombo); }});
    steps.push_back({.title = "Vytvoření výstupů",
        .text = "Tlačítko <b>Vytvořit pro LED prstenec</b> zpracuje všechna vložená videa najednou — "
                "z každého vzniknou vybrané výstupy. Zvuk se do výstupů nezapisuje a snímková frekvence se přebírá ze zdroje.",
        .target = [this] { return static_cast<QWidget *>(m_buildBtn); }});
    steps.push_back({.title = "To je vše",
        .text = "Podrobný popis všech voleb najdete v <b>Nápovědě</b>, a průvodce si můžete kdykoli pustit znovu "
                "tlačítkem <b>Průvodce</b>.",
        .target = [this] { return m_helpBtn->parentWidget(); }});

    auto *guide = new GuideOverlay(this, std::move(steps));
    guide->start();
}

void LedRingPage::onShowHelp() {
    LedRingHelpDialog dlg(this);
    dlg.exec();
}

void LedRingPage::onPlayPause() {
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

void LedRingPage::onStop() {
    m_player->pause();
    m_player->seekToMs(0);
    m_playPauseBtn->setText("▶ Přehrát");
    m_isPlaying = false;
}

void LedRingPage::onRemoveSelectedSource() {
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
    updateOutputConflictCheck();
}

void LedRingPage::onSourceRowClicked(QListWidgetItem *item) {
    const int row = m_sourceList->row(item);
    if (row < 0 || static_cast<size_t>(row) >= m_sources.size()) {
        return;
    }
    m_player->openVideo(m_sources[static_cast<size_t>(row)].path.toStdString());
}
