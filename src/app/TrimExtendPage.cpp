#include "TrimExtendPage.hpp"
#include "ToolbarStyle.hpp"
#include "ComboBoxStyle.hpp"
#include "OutputLocations.hpp"
#include "OutputLocationsDialog.hpp"
#include "VideoPlayerWidget.hpp"
#include "MetadataPanel.hpp"
#include "SimpleSlider.hpp"
#include "FrameZoomDialog.hpp"
#include "TrimExtendWorker.hpp"
#include "EncodeSessionRunner.hpp"
#include "QueueDialog.hpp"
#include "TrimExtendHelpDialog.hpp"
#include "GuideOverlay.hpp"
#include "ScrollToTopButton.hpp"
#include "../core/TrimExtendEncoder.hpp"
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
#include <QFileInfo>
#include <QDir>
#include <QSettings>
#include <QThread>
#include <QSignalBlocker>
#include <QProcess>
#include <QDesktopServices>
#include <QUrl>
#include <QListWidget>
#include <QIcon>
#include <QPixmap>
#include "DockProgress.hpp"
#include "SystemNotifier.hpp"
#include "FileHistory.hpp"
#include <memory>
#include <algorithm>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastVideo/directory";

constexpr const char *kSettingsDurationKey = "trimExtend/duration";
constexpr const char *kSettingsShortenModeKey = "trimExtend/shortenMode";
constexpr const char *kSettingsFpsKey = "trimExtend/fps";
constexpr const char *kSettingsBitrateKey = "trimExtend/bitrate";
constexpr const char *kSettingsOutputDirKey = "trimExtend/outputDir";
constexpr const char *kSettingsExistingFileKey = "trimExtend/existingFile";
constexpr const char *kSettingsCodecKey = "trimExtend/codec";

constexpr int kDefaultDurationIndex = 1;     // 10 sekund
constexpr int kDefaultShortenModeIndex = 0;  // Useknout konec videa
constexpr int kDefaultFpsIndex = 0;          // 30 fps
constexpr int kDefaultExistingFileIndex = 1; // Přejmenovat (bezpečnější — nepřepíše cizí soubor)
constexpr int kDefaultCodecIndex = 0;        // H264
constexpr int kDefaultBitrateIndex = 0;      // 6 Mbit/s

// V milisekundách — indexy odpovídají položkám m_durationCombo.
constexpr int64_t kDurationMsValues[] = {5000, 10000, 20000, 30000, 60000};
constexpr int kFpsValues[] = {30, 0};  // 0 = Originální (beze změny)
constexpr int kBitrateMbitValues[] = {6, 10, 15, 20, 25};

// Krátký popisek cílové délky pro shrnutí položky ve frontě — stejné
// pořadí/hodnoty jako kDurationMsValues.
QString shortDurationLabel(int64_t ms) {
    switch (ms) {
        case 5000: return "5 s";
        case 10000: return "10 s";
        case 20000: return "20 s";
        case 30000: return "30 s";
        case 60000: return "1 min";
        default: return QString("%1 s").arg(ms / 1000.0, 0, 'f', 1);
    }
}

}

TrimExtendPage::TrimExtendPage(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
    setupConnections();
}

void TrimExtendPage::createLayout() {
    auto content = new QWidget;
    auto scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidget(content);

    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->addWidget(scrollArea);

    auto mainLayout = new QVBoxLayout(content);

    // Stejné styly tlačítek jako ostatní karty appky.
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

    m_processBtn = new QPushButton("✂️ Úprava délky", this);
    m_processBtn->setStyleSheet(primaryBtnStyle);
    m_processBtn->setEnabled(false);  // dokud není vloženo aspoň jedno video

    auto primaryGroup = makeIsland(this, primaryGroupFrameStyle);
    auto primaryGroupLayout = islandLayout(primaryGroup);
    primaryGroupLayout->addWidget(m_processBtn);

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

    // Video a jeho metadata vedle sebe — stejné rozložení jako
    // VideoToH26xPage/ExploreVideoPage.
    auto contentLayout = new QHBoxLayout();

    m_player = new VideoPlayerWidget(this);
    m_metadataPanel = new MetadataPanel(this);

    contentLayout->addWidget(m_player, 0, Qt::AlignTop);
    contentLayout->addWidget(m_metadataPanel, 1);

    mainLayout->addLayout(contentLayout);
    // Doleva — dokud je m_metadataPanel skrytý (žádné video), QHBoxLayout
    // by jinak jediný viditelný prvek (přehrávač) vycentroval doprostřed
    // řádku místo aby zůstal na stejné pozici jako náhled na ostatních
    // kartách (viz stejná oprava v ExploreVideoPage/VideoToH26xPage).
    mainLayout->setAlignment(contentLayout, Qt::AlignLeft);
    m_metadataPanel->setVisible(false);  // dokud není video načtené

    // Seek slider — hned pod náhledem (ne až pod seznamem vložených
    // videí), skrytý, dokud není video načtené (viz metadataLoaded
    // v setupConnections()), stejný vzor jako ExploreVideoPage/ComparisonPage.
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

    // Seznam přidaných videí — stejný vzor jako VideoToH26xPage::m_sourceList.
    // Klik na položku ji zobrazí v náhledu a zpřístupní JEJÍ vlastní
    // nastavení v roletkách níž.
    m_sourceListContainer = new QWidget(content);
    auto sourceListLayout = new QVBoxLayout(m_sourceListContainer);
    sourceListLayout->setContentsMargins(0, 0, 0, 0);
    sourceListLayout->addWidget(new QLabel(
        "Videa k úpravě (klik na položku zobrazí a zpřístupní její vlastní nastavení)", this));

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

    // Informační řádek — hned řekne, co se s aktivním videem stane
    // (zkrácení vs. zpomalení), ještě před spuštěním. Skrytý dokud není
    // vybrané žádné video.
    m_durationHintLabel = new QLabel(this);
    m_durationHintLabel->setStyleSheet("font-size: 12px; color: #2b2f36; font-weight: 600;");
    m_durationHintLabel->setWordWrap(true);
    m_durationHintLabel->setVisible(false);
    mainLayout->addWidget(m_durationHintLabel);

    // Nastavení — platí vždy pro AKTIVNÍ (vybrané) video ze seznamu výš,
    // ne globálně pro všechna vložená videa.
    m_settingsContainer = new QWidget(content);
    auto settingsContainerLayout = new QVBoxLayout(m_settingsContainer);
    settingsContainerLayout->setContentsMargins(0, 0, 0, 0);

    auto settingsGrid = new QGridLayout();
    settingsGrid->setHorizontalSpacing(12);
    settingsGrid->setVerticalSpacing(10);

    constexpr int kComboMinWidth = 190;

    m_durationCombo = new QComboBox(this);
    m_durationCombo->addItems({"5 sekund", "10 sekund", "20 sekund", "30 sekund", "1 minuta"});
    applyComboDefaultHighlight(m_durationCombo, kDefaultDurationIndex);
    m_durationCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_durationCombo, 0, 0);
    settingsGrid->addWidget(new QLabel("Cílová délka videa", this), 0, 1);

    m_shortenModeCombo = new QComboBox(this);
    m_shortenModeCombo->addItems({"Useknout konec videa", "Zrychlit nebo zpomalit video"});
    applyComboDefaultHighlight(m_shortenModeCombo, kDefaultShortenModeIndex);
    m_shortenModeCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_shortenModeCombo, 1, 0);
    settingsGrid->addWidget(new QLabel(
        "Způsob zkrácení (u videa delšího než cílová délka)", this), 1, 1);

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

    m_outputDirCombo = new QComboBox(this);
    m_outputDirCombo->setMinimumWidth(kComboMinWidth);
    OutputLocations::installLocationComboHighlighting(m_outputDirCombo);
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    settingsGrid->addWidget(m_outputDirCombo, 4, 0);
    settingsGrid->addWidget(new QLabel("Kam se uloží videosoubor", this), 4, 1);
    m_manageLocationsBtn = new QPushButton("⚙ Spravovat umístění…", this);
    m_manageLocationsBtn->setStyleSheet(compactBtnStyle);
    settingsGrid->addWidget(m_manageLocationsBtn, 4, 2);

    m_existingFileCombo = new QComboBox(this);
    m_existingFileCombo->addItems({"Přepsat", "Přejmenovat"});
    applyComboDefaultHighlight(m_existingFileCombo, kDefaultExistingFileIndex);
    m_existingFileCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_existingFileCombo, 5, 0);
    settingsGrid->addWidget(new QLabel("Postup v případě existujícího názvu videosouboru", this), 5, 1);

    m_codecCombo = new QComboBox(this);
    m_codecCombo->addItems({"H264", "H265"});
    applyComboDefaultHighlight(m_codecCombo, kDefaultCodecIndex);
    m_codecCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_codecCombo, 6, 0);
    settingsGrid->addWidget(new QLabel("Kodek pro video", this), 6, 1);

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

void TrimExtendPage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, &TrimExtendPage::backRequested);
    connect(m_openVideoBtn, &QPushButton::clicked, this, &TrimExtendPage::onAddVideos);
    connect(m_playPauseBtn, &QPushButton::clicked, this, &TrimExtendPage::onPlayPause);
    connect(m_stopBtn, &QPushButton::clicked, this, &TrimExtendPage::onStop);
    connect(m_helpBtn, &QPushButton::clicked, this, &TrimExtendPage::onShowHelp);
    connect(m_guideBtn, &QPushButton::clicked, this, &TrimExtendPage::startGuide);
    connect(m_removeSourceBtn, &QPushButton::clicked, this, &TrimExtendPage::onRemoveSelectedSource);
    connect(m_sourceList, &QListWidget::itemClicked, this, &TrimExtendPage::onSourceRowClicked);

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
        m_durationHintLabel->setVisible(false);
        m_seekRow->setVisible(false);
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
        if (m.durationMs > 0) {
            m_seekSlider->setRange(0, static_cast<int>(m.durationMs));
        }
        m_seekRow->setVisible(true);
    });
    connect(m_player, &VideoPlayerWidget::videoOpened, this, [this] {
        const VideoMetadata meta = m_player->metadata();
        const QString path = QString::fromStdString(meta.filePath);

        // Klik na už přidanou položku v seznamu znovu otevře stejnou cestu
        // do náhledu (jen přehrání), nesmí se ale přidat podruhé — a při
        // hromadném přidání může uživatel snadno vybrat stejný soubor dvakrát.
        const bool alreadyPresent = std::any_of(m_sources.begin(), m_sources.end(),
            [&](const TrimSource &s) { return OutputPathResolver::samePath(s.path, path); });

        if (!alreadyPresent) {
            TrimSource src;
            src.path = path;
            src.meta = meta;
            src.thumbnail = m_player->currentFrameImage().scaled(
                64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            applyDefaultsToSource(src);
            m_sources.push_back(std::move(src));
            refreshSourceList();
            m_sourceListContainer->setVisible(true);
            m_settingsContainer->setVisible(true);

            // Nově přidané video se rovnou stane aktivním, ať ho uživatel
            // hned vidí/edituje v roletkách.
            switchActiveSource(static_cast<int>(m_sources.size()) - 1);
            QSettings().setValue(kSettingsLastDirectoryKey, QFileInfo(path).absolutePath());
        }

        m_playPauseBtn->setEnabled(true);
        m_stopBtn->setEnabled(true);
        openNextPendingPath();
    });

    // Seek slider — pracuje s časem (ms), stejně jako v ExploreVideoPage.
    connect(m_player, &VideoPlayerWidget::positionChanged,
            this, [this](int64_t pos) {
                m_seekSlider->blockSignals(true);
                m_seekSlider->setValue(static_cast<int>(pos));
                m_seekSlider->blockSignals(false);

                const VideoMetadata m = m_player->metadata();
                if (m.fps > 0) {
                    int frameNum = static_cast<int>(pos * m.fps / 1000.0 + 0.5) + 1;
                    double seconds = pos / 1000.0;
                    QString infoText = QString("Snímek: %1, Čas: %2 sekund")
                        .arg(frameNum)
                        .arg(seconds, 0, 'f', 2);
                    m_seekSlider->setInfoText(infoText);
                }
            });
    connect(m_seekSlider, &SimpleSlider::sliderMoved,
            this, [this](int timeMs) {
                m_player->seekToMs(static_cast<int64_t>(timeMs));
            });

    connect(m_durationCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].durationIndex = index;
            saveComboSetting(kSettingsDurationKey, index);
            if (m_activeIndex >= 0) {
                updateDurationHint(m_sources[static_cast<size_t>(m_activeIndex)].meta);
            }
        });
    connect(m_shortenModeCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].shortenModeIndex = index;
            saveComboSetting(kSettingsShortenModeKey, index);
            if (m_activeIndex >= 0) {
                updateDurationHint(m_sources[static_cast<size_t>(m_activeIndex)].meta);
            }
        });
    connect(m_fpsCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].fpsIndex = index;
            saveComboSetting(kSettingsFpsKey, index);
        });
    connect(m_bitrateCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].bitrateIndex = index;
            saveComboSetting(kSettingsBitrateKey, index);
        });
    connect(m_outputDirCombo, &QComboBox::currentIndexChanged, this,
        [this](int) {
            const QString id = m_outputDirCombo->currentData().toString();
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].outputDirId = id;
            QSettings().setValue(kSettingsOutputDirKey, id);
            updateOutputConflictCheck();
        });
    connect(m_manageLocationsBtn, &QPushButton::clicked, this, &TrimExtendPage::onManageOutputLocations);
    connect(m_existingFileCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].existingFileIndex = index;
            saveComboSetting(kSettingsExistingFileKey, index);
            updateOutputConflictCheck();
        });
    connect(m_codecCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].codecIndex = index;
            saveComboSetting(kSettingsCodecKey, index);
        });

    connect(m_outputFileNameEdit, &QLineEdit::textChanged, this,
        [this] {
            if (m_activeIndex >= 0) {
                m_sources[static_cast<size_t>(m_activeIndex)].outputFileName = m_outputFileNameEdit->text();
            }
            updateOutputConflictCheck();
        });
    connect(m_outputFileNameEdit, &QLineEdit::editingFinished, this, [this] {
        const QString text = m_outputFileNameEdit->text().trimmed();
        if (!text.endsWith(".mp4", Qt::CaseInsensitive)) {
            m_outputFileNameEdit->setText(QFileInfo(text).completeBaseName() + ".mp4");
        }
    });

    connect(m_resetSettingsBtn, &QPushButton::clicked, this, &TrimExtendPage::onResetSettings);
    connect(m_processBtn, &QPushButton::clicked, this, &TrimExtendPage::onPrimaryAction);
    connect(m_addToQueueBtn, &QPushButton::clicked, this, &TrimExtendPage::onAddToQueue);
    connect(m_showQueueBtn, &QPushButton::clicked, this, &TrimExtendPage::onShowQueue);
}

void TrimExtendPage::saveComboSetting(const QString &key, int index) {
    QSettings().setValue(key, index);
}

void TrimExtendPage::applyDefaultsToSource(TrimSource &src) {
    src.durationIndex = clampedComboSetting(m_durationCombo, kSettingsDurationKey, kDefaultDurationIndex);
    src.shortenModeIndex = clampedComboSetting(
        m_shortenModeCombo, kSettingsShortenModeKey, kDefaultShortenModeIndex);
    src.fpsIndex = clampedComboSetting(m_fpsCombo, kSettingsFpsKey, kDefaultFpsIndex);
    src.bitrateIndex = clampedComboSetting(m_bitrateCombo, kSettingsBitrateKey, kDefaultBitrateIndex);
    src.outputDirId = OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId);
    src.existingFileIndex = clampedComboSetting(
        m_existingFileCombo, kSettingsExistingFileKey, kDefaultExistingFileIndex);
    src.codecIndex = clampedComboSetting(m_codecCombo, kSettingsCodecKey, kDefaultCodecIndex);
    src.outputFileName = QFileInfo(src.path).completeBaseName() + ".mp4";
}

void TrimExtendPage::switchActiveSource(int newIndex) {
    if (newIndex < 0 || static_cast<size_t>(newIndex) >= m_sources.size()) {
        m_activeIndex = -1;
        return;
    }
    m_activeIndex = newIndex;
    const TrimSource &src = m_sources[static_cast<size_t>(newIndex)];

    { const QSignalBlocker b(m_durationCombo); m_durationCombo->setCurrentIndex(src.durationIndex); }
    { const QSignalBlocker b(m_shortenModeCombo); m_shortenModeCombo->setCurrentIndex(src.shortenModeIndex); }
    { const QSignalBlocker b(m_fpsCombo); m_fpsCombo->setCurrentIndex(src.fpsIndex); }
    { const QSignalBlocker b(m_bitrateCombo); m_bitrateCombo->setCurrentIndex(src.bitrateIndex); }
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, src.outputDirId);
    { const QSignalBlocker b(m_existingFileCombo); m_existingFileCombo->setCurrentIndex(src.existingFileIndex); }
    { const QSignalBlocker b(m_codecCombo); m_codecCombo->setCurrentIndex(src.codecIndex); }
    { const QSignalBlocker b(m_outputFileNameEdit); m_outputFileNameEdit->setText(src.outputFileName); }
    refreshComboDefaultHighlight(m_durationCombo, kDefaultDurationIndex);
    refreshComboDefaultHighlight(m_shortenModeCombo, kDefaultShortenModeIndex);
    refreshComboDefaultHighlight(m_fpsCombo, kDefaultFpsIndex);
    refreshComboDefaultHighlight(m_bitrateCombo, kDefaultBitrateIndex);
    refreshComboDefaultHighlight(m_existingFileCombo, kDefaultExistingFileIndex);
    refreshComboDefaultHighlight(m_codecCombo, kDefaultCodecIndex);

    m_fpsCombo->setItemText(1, QString("Originální (%1 fps)").arg(src.meta.fps, 0, 'f', 2));
    updateDurationHint(src.meta);
    updateOutputConflictCheck();
}

void TrimExtendPage::onResetSettings() {
    if (m_activeIndex < 0) {
        return;
    }
    TrimSource &src = m_sources[static_cast<size_t>(m_activeIndex)];
    src.durationIndex = kDefaultDurationIndex;
    src.shortenModeIndex = kDefaultShortenModeIndex;
    src.fpsIndex = kDefaultFpsIndex;
    src.bitrateIndex = kDefaultBitrateIndex;
    src.outputDirId = OutputLocations::kDownloadsId;
    src.existingFileIndex = kDefaultExistingFileIndex;
    src.codecIndex = kDefaultCodecIndex;
    src.outputFileName = QFileInfo(src.path).completeBaseName() + ".mp4";

    // Reset musí přepsat i zapamatované "naposledy použité" hodnoty
    // v QSettings — jinak by po restartu appky zůstaly staré (před
    // resetem nastavené) hodnoty místo výchozích.
    saveComboSetting(kSettingsDurationKey, kDefaultDurationIndex);
    saveComboSetting(kSettingsShortenModeKey, kDefaultShortenModeIndex);
    saveComboSetting(kSettingsFpsKey, kDefaultFpsIndex);
    saveComboSetting(kSettingsBitrateKey, kDefaultBitrateIndex);
    QSettings().setValue(kSettingsOutputDirKey, QString(OutputLocations::kDownloadsId));
    saveComboSetting(kSettingsExistingFileKey, kDefaultExistingFileIndex);
    saveComboSetting(kSettingsCodecKey, kDefaultCodecIndex);

    switchActiveSource(m_activeIndex);
}

void TrimExtendPage::onManageOutputLocations() {
    const QString currentId = m_outputDirCombo->currentData().toString();
    OutputLocationsDialog dialog(this);
    dialog.exec();
    // Dialog mohl přidat/odebrat vlastní umístění — combo znovu naplnit;
    // pokud aktuálně vybrané umístění mezitím zaniklo, populate spadne
    // na Downloads sám.
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, currentId);
}

void TrimExtendPage::updateDurationHint(const VideoMetadata &meta) {
    if (meta.durationMs <= 0) {
        m_durationHintLabel->setVisible(false);
        return;
    }
    const int64_t targetMs = kDurationMsValues[std::clamp(m_durationCombo->currentIndex(), 0,
        static_cast<int>(std::size(kDurationMsValues)) - 1)];
    const QString targetLabel = shortDurationLabel(targetMs);

    QString text;
    if (meta.durationMs > targetMs) {
        const bool speedUp = m_shortenModeCombo->currentIndex() == 1;
        if (speedUp) {
            const double ratio = static_cast<double>(meta.durationMs) / targetMs;
            text = QString("Video je delší než %1 → bude zrychleno na %1 (%2× rychleji).")
                .arg(targetLabel).arg(ratio, 0, 'f', 1);
        } else {
            text = QString("Video je delší než %1 → bude zkráceno (ořez konce na %1).")
                .arg(targetLabel);
        }
    } else if (meta.durationMs < targetMs) {
        const double ratio = targetMs / static_cast<double>(meta.durationMs);
        text = QString("Video je kratší než %1 → bude zpomaleno na %1 (%2× pomaleji).")
            .arg(targetLabel).arg(ratio, 0, 'f', 1);
    } else {
        text = QString("Video už má přesně %1 — délka se nezmění.").arg(targetLabel);
    }
    m_durationHintLabel->setText(text);
    m_durationHintLabel->setVisible(true);
}

std::vector<OutputPathResolver::Result> TrimExtendPage::resolveAllOutputs() const {
    std::vector<OutputPathResolver::Result> results;
    results.reserve(m_sources.size());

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
        request.outputDir = OutputLocations::pathForId(src.outputDirId);
        QString fileName = QFileInfo(src.outputFileName.trimmed()).fileName();
        if (!fileName.endsWith(".mp4", Qt::CaseInsensitive)) {
            fileName = QFileInfo(fileName).completeBaseName() + ".mp4";
        }
        request.fileName = fileName;
        request.policy = src.existingFileIndex == 0
            ? OutputPathResolver::ExistingFilePolicy::Overwrite
            : OutputPathResolver::ExistingFilePolicy::Rename;
        request.sourcePath = src.path;
        request.protectedSources = protectedSources;
        request.reservedOutputs = reservedOutputs;

        const auto result = OutputPathResolver::resolve(request);
        reservedOutputs << result.path;
        results.push_back(result);
    }
    return results;
}

void TrimExtendPage::updatePrimaryButtonQueueState(bool readyWithoutQueue) {
    updatePrimaryButtonForQueue(m_processBtn, !m_queue.empty(), "✂️ Úprava délky", readyWithoutQueue);
}

void TrimExtendPage::onPrimaryAction() {
    if (!m_queue.empty()) {
        onProcessQueue();
    } else {
        onProcessVideo();
    }
}

void TrimExtendPage::updateOutputConflictCheck() {
    m_existingFileWarningLabel->setVisible(false);
    m_hasBlockingConflict = false;

    if (m_sources.empty()) {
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

    m_hasBlockingConflict = blockingCount > 0;
    updatePrimaryButtonQueueState(!m_hasBlockingConflict);
    m_addToQueueBtn->setEnabled(!m_hasBlockingConflict);

    if (blockingCount > 0) {
        m_existingFileWarningLabel->setText(
            QString("%1 (a případně další videa mají podobnou kolizi)").arg(firstBlockingMessage));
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

    if (m_activeIndex >= 0 && static_cast<size_t>(m_activeIndex) < results.size()) {
        const auto &activeResult = results[static_cast<size_t>(m_activeIndex)];
        if (activeResult.status == OutputPathResolver::Status::Renamed) {
            m_sources[static_cast<size_t>(m_activeIndex)].outputFileName = activeResult.fileName;
            const QSignalBlocker blocker(m_outputFileNameEdit);
            m_outputFileNameEdit->setText(activeResult.fileName);
        }
    }
}

void TrimExtendPage::onAddVideos() {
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

void TrimExtendPage::openNextPendingPath() {
    openNextPendingVideo(m_pendingAddPaths, m_player);
}

void TrimExtendPage::refreshSourceList() {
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

void TrimExtendPage::onSourceRowClicked(QListWidgetItem *item) {
    const int row = m_sourceList->row(item);
    if (row < 0 || static_cast<size_t>(row) >= m_sources.size()) {
        return;
    }
    switchActiveSource(row);
    m_player->openVideo(m_sources[static_cast<size_t>(row)].path.toStdString());
}

void TrimExtendPage::onRemoveSelectedSource() {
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

void TrimExtendPage::clearSources() {
    m_sources.clear();
    m_activeIndex = -1;
    m_sourceList->clear();
    m_sourceListContainer->setVisible(false);
    m_settingsContainer->setVisible(false);
    m_metadataPanel->clear();
    m_metadataPanel->setVisible(false);
    m_durationHintLabel->setVisible(false);
    m_seekRow->setVisible(false);
    m_player->closeVideo();
    m_existingFileWarningLabel->setVisible(false);
    updatePrimaryButtonQueueState(false);  // s neprázdnou frontou zůstává aktivní
    m_addToQueueBtn->setEnabled(false);
    m_playPauseBtn->setEnabled(false);
    m_stopBtn->setEnabled(false);
}

void TrimExtendPage::startGuide() {
    std::vector<GuideStep> steps;
    steps.push_back({.title = "Zkrácení a prodloužení videa",
        .text = "Nástroj upraví délku videa na <b>přesně zvolenou cílovou délku</b>: delší video zkrátí, "
                "kratší rovnoměrně zpomalí. Hodí se na sjednocení délky klipů pro signage smyčky. Průvodce vás "
                "provede celým postupem — kdykoli ho můžete ukončit tlačítkem <b>Zavřít</b> nebo klávesou Esc."});
    steps.push_back({.title = "Vložení videí",
        .text = "Videa vložíte tlačítkem <b>Vložit videa</b> (jde označit víc souborů najednou) nebo je "
                "přetáhnete myší do plochy náhledu.",
        .target = [this] { return static_cast<QWidget *>(m_openVideoBtn); }});
    steps.push_back({.title = "Vložte video",
        .text = "Vložte do plochy náhledu aspoň jedno video — kliknutím do plochy nebo přetažením souboru. "
                "Nemáte-li video po ruce, můžete průvodce tlačítkem <b>Zavřít</b> ukončit.",
        .target = [this] { return static_cast<QWidget *>(m_player); },
        .ready = [this] { return !m_sources.empty(); },
        .waitHint = "Průvodce pokračuje sám, jakmile je v seznamu aspoň jedno video.",
        .autoAdvance = true,
        .allowInteraction = true});
    steps.push_back({.title = "Seznam videí",
        .text = "Tady jsou všechna vložená videa. <b>Klik na položku</b> ji zobrazí v náhledu a zpřístupní "
                "<b>její vlastní nastavení</b> v roletkách níž — každé video si tak může nést jinou cílovou délku "
                "i nastavení. Nepotřebné video odeberete tlačítkem <b>Odebrat vybrané</b>.",
        .target = [this] { return static_cast<QWidget *>(m_sourceListContainer); }});
    steps.push_back({.title = "Co se s videem stane",
        .text = "Řádek pod náhledem hned ukáže, co se s vybraným videem stane — jestli bude zkráceno, nebo "
                "prodlouženo zpomalením, a o kolik.",
        .target = [this] { return static_cast<QWidget *>(m_durationHintLabel); }});
    steps.push_back({.title = "Přehrávání náhledu",
        .text = "Tlačítky <b>Přehrát</b> a <b>Zastavit</b> a posuvníkem <b>Pozice</b> si můžete zobrazené video "
                "rovnou přehrát.",
        .target = [this] { return m_playPauseBtn->parentWidget(); }});
    steps.push_back({.title = "Cílová délka videa",
        .text = "Na jakou přesnou délku appka výstup upraví: 5 s, 10 s, 20 s, 30 s nebo 1 min. Doporučeno "
                "<b>10 sekund</b> — typická délka spotu pro signage smyčky.",
        .target = [this] { return static_cast<QWidget *>(m_durationCombo); }});
    steps.push_back({.title = "Způsob zkrácení",
        .text = "Platí u videa delšího než cílová délka. <b>Useknout konec videa</b> video ořízne, rychlost zůstane "
                "beze změny. <b>Zrychlit nebo zpomalit video</b> zachová celý obsah a rovnoměrně změní jeho "
                "rychlost. Kratší video se vždy zpomalí, bez ohledu na tuhle volbu.",
        .target = [this] { return static_cast<QWidget *>(m_shortenModeCombo); }});
    steps.push_back({.title = "Snímková frekvence",
        .text = "Kolik snímků za sekundu bude mít výstup. Doporučeno <b>30 fps</b>; <b>Originální</b> zachová "
                "snímkovou frekvenci zdroje.",
        .target = [this] { return static_cast<QWidget *>(m_fpsCombo); }});
    steps.push_back({.title = "Datový tok videa",
        .text = "Kolik dat za sekundu smí výstup zabírat (strop, ne pevný průměr). Doporučeno <b>6 Mbit/s</b> — "
                "nad touhle hranicí mívají slabší přehrávače problém s plynulostí. Výstup je vždy bez slyšitelného zvuku.",
        .target = [this] { return static_cast<QWidget *>(m_bitrateCombo); }});
    steps.push_back({.title = "Kam se výsledek uloží",
        .text = "Cílová složka (Downloads, sdílená síťová složka nebo vlastní umístění, která si přidáte "
                "tlačítkem <b>Spravovat umístění…</b>).",
        .target = [this] { return static_cast<QWidget *>(m_outputDirCombo); }});
    steps.push_back({.title = "Existující soubor",
        .text = "Co se stane, když v cílové složce už soubor stejného jména je: <b>Přepsat</b> ho nahradí, "
                "<b>Přejmenovat</b> před název předsadí „NEW_“. Appka navíc nikdy nepřepíše zdrojové video.",
        .target = [this] { return static_cast<QWidget *>(m_existingFileCombo); }});
    steps.push_back({.title = "Kodek pro video",
        .text = "Způsob komprese obrazu. Doporučeno <b>H264</b> — nejširší kompatibilita se staršími a levnými "
                "zařízeními. H265 dá menší soubor při stejné kvalitě, ale ne všechny starší přehrávače ho zvládnou.",
        .target = [this] { return static_cast<QWidget *>(m_codecCombo); }});
    steps.push_back({.title = "Název souboru",
        .text = "Název výstupního souboru, který appka navrhne sama; můžete ho kdykoli přepsat. Platí pro právě "
                "vybrané video. <b>Reset nastavení</b> vrátí roletky na doporučené hodnoty.",
        .target = [this] { return static_cast<QWidget *>(m_outputFileNameEdit); }});
    steps.push_back({.title = "Úprava délky",
        .text = "Tlačítko <b>Úprava délky</b> zpracuje <b>všechna vložená videa najednou</b>, každé s jeho vlastním "
                "nastavením. Průběh jde kdykoli pozastavit nebo zrušit.",
        .target = [this] { return static_cast<QWidget *>(m_processBtn); }});
    steps.push_back({.title = "Fronta úkolů",
        .text = "Tlačítkem <b>Přidat</b> zařadíte všechna vložená videa do fronty (seznam se vyprázdní a můžete "
                "vložit další skupinu). <b>Zobrazit</b> ukáže přehled fronty a <b>Zpracovat</b> ji spustí.",
        .target = [this] { return m_addToQueueBtn->parentWidget()->parentWidget(); }});
    steps.push_back({.title = "To je vše",
        .text = "Podrobný popis všech voleb najdete v <b>Nápovědě</b>, a průvodce si můžete kdykoli pustit znovu "
                "tlačítkem <b>Průvodce</b>.",
        .target = [this] { return m_helpBtn->parentWidget(); }});

    auto *guide = new GuideOverlay(this, std::move(steps));
    guide->start();
}

void TrimExtendPage::onShowHelp() {
    TrimExtendHelpDialog dlg(this);
    dlg.exec();
}

void TrimExtendPage::onPlayPause() {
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

void TrimExtendPage::onStop() {
    m_player->pause();
    m_player->seekToMs(0);
    m_playPauseBtn->setText("▶ Přehrát");
    m_isPlaying = false;
}

bool TrimExtendPage::buildJobsFromSources(std::vector<TrimExtendWorker::Job> &outJobs) {
    outJobs.clear();
    if (m_sources.empty()) {
        return false;
    }

    for (const auto &src : m_sources) {
        const QString dir = OutputLocations::pathForId(src.outputDirId);
        if (dir.isEmpty() || !QDir(dir).exists()) {
            QMessageBox::warning(this, "Úprava délky videa",
                "Cílová složka není dostupná:\n" + dir);
            return false;
        }
    }

    // Autoritativní rozhodnutí o výstupní cestě — stejná funkce jako živá
    // kontrola v UI, takže se politika "Přepsat/Přejmenovat" ani kolize
    // s frontou nedají obejít tím, že se stav UI nestihl přepočítat.
    const auto results = resolveAllOutputs();
    for (const auto &result : results) {
        if (result.isBlocking()) {
            QMessageBox::warning(this, "Úprava délky videa", result.message);
            return false;
        }
    }

    outJobs.reserve(m_sources.size());
    for (size_t i = 0; i < m_sources.size(); ++i) {
        const TrimSource &src = m_sources[i];

        TrimExtendSettings settings;
        settings.targetDurationMs = kDurationMsValues[std::clamp(src.durationIndex, 0,
            static_cast<int>(std::size(kDurationMsValues)) - 1)];
        settings.shortenMode = src.shortenModeIndex == 1
            ? TrimExtendSettings::ShortenMode::SpeedUp
            : TrimExtendSettings::ShortenMode::Cut;
        settings.targetFps = kFpsValues[std::clamp(src.fpsIndex, 0,
            static_cast<int>(std::size(kFpsValues)) - 1)];
        settings.bitrateBps = kBitrateMbitValues[std::clamp(src.bitrateIndex, 0,
            static_cast<int>(std::size(kBitrateMbitValues)) - 1)] * 1'000'000;
        settings.useH265 = src.codecIndex == 1;

        TrimExtendWorker::Job job;
        job.sourcePath = src.path;
        job.settings = settings;
        job.outputPath = results[i].path;
        job.effectiveFps = TrimExtendEncoder::resolveEffectiveFps(src.meta.fps, settings.targetFps);
        outJobs.push_back(job);
    }
    return true;
}

void TrimExtendPage::onProcessVideo() {
    std::vector<TrimExtendWorker::Job> jobs;
    if (!buildJobsFromSources(jobs)) {
        return;
    }
    clearSources();
    runEncodeSession(std::move(jobs));
}

void TrimExtendPage::onAddToQueue() {
    std::vector<TrimExtendWorker::Job> jobs;
    if (!buildJobsFromSources(jobs)) {
        return;
    }

    // Kolize výstupu se zdroji i výstupy už čekajících úkolů řeší
    // OutputPathResolver uvnitř resolveAllOutputs(). Zbývá jen opačný
    // směr: existující úkol ve frontě by přepsal zdroj některého z
    // nových úkolů.
    for (const auto &job : jobs) {
        for (const auto &queued : m_queue) {
            if (OutputPathResolver::samePath(queued.job.outputPath, job.sourcePath)) {
                QMessageBox::warning(this, "Přidat do fronty",
                    QString("Úkol už čekající ve frontě (%1) by přepsal zdrojové video "
                            "jednoho z nových úkolů — zvolte pro něj jiný název nebo "
                            "frontu nejdřív zpracujte.")
                        .arg(QFileInfo(queued.job.outputPath).fileName()));
                return;
            }
        }
    }

    for (auto &job : jobs) {
        const TrimSource *matchedSrc = nullptr;
        for (const auto &src : m_sources) {
            if (OutputPathResolver::samePath(src.path, job.sourcePath)) {
                matchedSrc = &src;
                break;
            }
        }
        QueuedItem item;
        if (matchedSrc) {
            item.thumbnail = matchedSrc->thumbnail;
        }
        item.summary = QString("%1  —  %2, %3 fps")
            .arg(QFileInfo(job.outputPath).fileName())
            .arg(shortDurationLabel(job.settings.targetDurationMs))
            .arg(job.effectiveFps);
        item.job = std::move(job);
        m_queue.push_back(std::move(item));
    }

    clearSources();
    updatePrimaryButtonQueueState(false);
    m_showQueueBtn->setEnabled(true);
    refreshQueueDialog();
}

void TrimExtendPage::onProcessQueue() {
    if (m_queue.empty()) {
        return;
    }
    // Obranná kontrola i tady, pro jistotu, kdyby se fronta mezitím změnila
    // jinak než přes UI (odebrání položek v QueueDialog) — projít všechny
    // dvojice: žádný úkol nesmí přepsat zdroj ani výstup jiného úkolu.
    for (size_t i = 0; i < m_queue.size(); ++i) {
        for (size_t j = 0; j < m_queue.size(); ++j) {
            if (i == j) continue;
            if (OutputPathResolver::samePath(m_queue[i].job.outputPath, m_queue[j].job.sourcePath)) {
                QMessageBox::warning(this, "Zpracovat frontu",
                    QString("Úkol %1 by přepsal zdrojové video úkolu %2 — frontu nelze "
                            "spustit. Opravte název/cestu a zkuste to znovu.")
                        .arg(QFileInfo(m_queue[i].job.outputPath).fileName())
                        .arg(QFileInfo(m_queue[j].job.sourcePath).fileName()));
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

    std::vector<TrimExtendWorker::Job> jobs;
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

void TrimExtendPage::clearQueue() {
    m_queue.clear();
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(false);
    if (m_queueDialog) {
        m_queueDialog->close();
    }
}

void TrimExtendPage::refreshQueueDialog() {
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

void TrimExtendPage::onShowQueue() {
    refreshQueueDialog();
    if (m_queueDialog) {
        m_queueDialog->show();
        m_queueDialog->raise();
    }
}

QString TrimExtendPage::resolveOutputDir() const {
    return OutputLocations::pathForId(m_outputDirCombo->currentData().toString());
}

void TrimExtendPage::runEncodeSession(std::vector<TrimExtendWorker::Job> jobs) {
    // Průběh, vlákno, historie, notifikace i otevření Finderu řeší
    // sdílený EncodeSession::run() — tady zbývá jen stav tlačítek
    // stránky, ten má každá dlaždice vlastní.
    m_backBtn->setEnabled(false);
    m_processBtn->setEnabled(false);
    m_addToQueueBtn->setEnabled(false);
    m_showQueueBtn->setEnabled(false);

    EncodeSession::run<TrimExtendWorker>(this, std::move(jobs), {
        "Upravuji délku videa",
        "Úprava délky videa",
        "Zkrácení a prodloužení videa",
        "videí",
        "Video vytvořeno: %1",
    });

    m_backBtn->setEnabled(true);
    m_processBtn->setEnabled(!m_sources.empty() && !m_hasBlockingConflict);
    m_addToQueueBtn->setEnabled(!m_sources.empty() && !m_hasBlockingConflict);
    m_playPauseBtn->setEnabled(m_player->hasVideo());
    m_stopBtn->setEnabled(m_player->hasVideo());
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(!m_queue.empty());
}
