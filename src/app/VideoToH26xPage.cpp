#include "VideoToH26xPage.hpp"
#include "GuideOverlay.hpp"
#include "ToolbarStyle.hpp"
#include "ComboBoxStyle.hpp"
#include "OutputLocations.hpp"
#include "OutputLocationsDialog.hpp"
#include "VideoPlayerWidget.hpp"
#include "MetadataPanel.hpp"
#include "FrameZoomDialog.hpp"
#include "VideoToH26xWorker.hpp"
#include "EncodeSessionRunner.hpp"
#include "QueueDialog.hpp"
#include "VideoToH26xHelpDialog.hpp"
#include "ScrollToTopButton.hpp"
#include "../core/VideoToH26xEncoder.hpp"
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
#include <QFileInfo>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QSignalBlocker>
#include <QStandardItemModel>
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
#include <utility>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastVideo/directory";

constexpr const char *kSettingsRotationKey = "videoToH26x/rotation";
constexpr const char *kSettingsResizeKey = "videoToH26x/resize";
constexpr const char *kSettingsLengthKey = "videoToH26x/length";
constexpr const char *kSettingsFpsKey = "videoToH26x/fps";
constexpr const char *kSettingsBitrateKey = "videoToH26x/bitrate";
constexpr const char *kSettingsAudioKey = "videoToH26x/audio";
constexpr const char *kSettingsOutputDirKey = "videoToH26x/outputDir";
constexpr const char *kSettingsExistingFileKey = "videoToH26x/existingFile";
constexpr const char *kSettingsCodecKey = "videoToH26x/codec";

constexpr int kDefaultRotationIndex = 0;     // Bez otočení
constexpr int kDefaultResizeIndex = 0;       // Originální
constexpr int kDefaultLengthIndex = 0;       // Originální
constexpr int kDefaultFpsIndex = 0;          // 30 fps
constexpr int kDefaultExistingFileIndex = 1; // Přejmenovat (bezpečnější — nepřepíše cizí soubor)
constexpr int kDefaultCodecIndex = 0;        // H264
constexpr int kDefaultBitrateIndex = 0;      // 6 Mbit/s
constexpr int kDefaultAudioIndex = 0;        // Vypnout

constexpr int kFpsValues[] = {30, 0};  // 0 = Originální (beze změny)

// Položky roletky "Změna délky".
constexpr int kLengthOriginal = 0;
constexpr int kLengthTruncate = 1;  // Zkrátit useknutím konce
constexpr int kLengthSpeedUp = 2;   // Zkrátit zrychlením
constexpr int kLengthSlowDown = 3;  // Prodloužit zpomalením

// Zkrátit jde jen delší zdroj než cíl, prodloužit jen kratší; zdroj přesně
// na cílové délce nemá co měnit.
bool isLengthOptionAllowed(int lengthIndex, int64_t sourceDurationMs) {
    switch (lengthIndex) {
        case kLengthTruncate:
        case kLengthSpeedUp:
            return sourceDurationMs > VideoMetadata::kExpectedDurationMs;
        case kLengthSlowDown:
            return sourceDurationMs > 0 && sourceDurationMs < VideoMetadata::kExpectedDurationMs;
        default:
            return true;
    }
}
constexpr int kBitrateMbitValues[] = {6, 10, 15, 20, 25};

}

VideoToH26xPage::VideoToH26xPage(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
    setupConnections();
}

void VideoToH26xPage::createLayout() {
    auto content = new QWidget;
    auto scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidget(content);

    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->addWidget(scrollArea);

    auto mainLayout = new QVBoxLayout(content);

    // Stejné styly tlačítek jako ImageToVideoPage/ComparisonPage — ať
    // všechny karty vypadají jako součást jedné appky.
    auto controlsLayout = new QHBoxLayout();
    // Menší mezera než u ostatních karet (6, ne 10) — tahle karta má víc
    // skupin tlačítek v toolbaru (přehrávání navíc), ať se "Nápověda"
    // vejde celá i při pevné šířce okna appky.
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

    // Přehrát/Zastavit — stejná pozice a styl jako ExploreVideoPage/
    // ComparisonPage (skupina hned za "Vložit video", před hlavní akcí).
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

    m_convertBtn = new QPushButton("▶ Převést video", this);
    m_convertBtn->setStyleSheet(primaryBtnStyle);
    m_convertBtn->setEnabled(false);  // dokud není vloženo aspoň jedno video

    auto primaryGroup = makeIsland(this, primaryGroupFrameStyle);
    auto primaryGroupLayout = islandLayout(primaryGroup);
    primaryGroupLayout->addWidget(m_convertBtn);

    // Fronta — stejná bordovaná "pilulka" jako openGroup/playbackGroup
    // (sjednocený vzhled), navíc tím zabere v toolbaru míň místa (jedna
    // mezera controlsLayout místo dvou samostatných tlačítek).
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

    // Nápověda ve stejném "ostrůvku" jako ostatní tlačítka toolbaru —
    // jednotný vzhled napříč kartami.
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
    // ImageToVideoPage (obrázek+metadata) / dlaždice A (2 videa).
    auto contentLayout = new QHBoxLayout();

    m_player = new VideoPlayerWidget(this);
    m_metadataPanel = new MetadataPanel(this);
    m_metadataPanel->setBlinkOnDeviation(true);

    contentLayout->addWidget(m_player, 0, Qt::AlignTop);
    contentLayout->addWidget(m_metadataPanel, 1);

    mainLayout->addLayout(contentLayout);
    // Doleva — dokud je m_metadataPanel skrytý (žádné video), QHBoxLayout
    // by jinak jediný viditelný prvek (přehrávač) vycentroval doprostřed
    // řádku místo aby zůstal na stejné pozici jako náhled videa/obrázku
    // na ostatních kartách (viz stejná oprava v ExploreVideoPage).
    mainLayout->setAlignment(contentLayout, Qt::AlignLeft);
    m_metadataPanel->setVisible(false);  // dokud není video načtené

    // Seznam přidaných videí — stejný vzor jako VideoToGifPage::m_sourceList.
    // Klik na položku ji zobrazí v náhledu a zpřístupní JEJÍ vlastní
    // nastavení v roletkách níž (na rozdíl od Video na GIF, kde je
    // nastavení sdílené pro všechna videa najednou).
    m_sourceListContainer = new QWidget(content);
    auto sourceListLayout = new QVBoxLayout(m_sourceListContainer);
    sourceListLayout->setContentsMargins(0, 0, 0, 0);
    sourceListLayout->addWidget(new QLabel(
        "Videa k převodu (klik na položku zobrazí a zpřístupní její vlastní nastavení)", this));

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

    // Nastavení převodu — platí vždy pro AKTIVNÍ (vybrané) video ze
    // seznamu výš, ne globálně pro všechna vložená videa.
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

    m_lengthCombo = new QComboBox(this);
    m_lengthCombo->addItems({"Originální",
                             "Zkrátit na 10 sekund useknutím konce",
                             "Zkrátit na 10 sekund zrychlením",
                             "Prodloužit na 10 sekund zpomalením"});
    applyComboDefaultHighlight(m_lengthCombo, kDefaultLengthIndex);
    m_lengthCombo->setMinimumWidth(kComboMinWidth);
    m_lengthCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    settingsGrid->addWidget(m_lengthCombo, 2, 0);
    settingsGrid->addWidget(new QLabel("Změna délky videa", this), 2, 1);

    m_fpsCombo = new QComboBox(this);
    m_fpsCombo->addItems({"30 fps", "Originální"});
    applyComboDefaultHighlight(m_fpsCombo, kDefaultFpsIndex);
    m_fpsCombo->setMinimumWidth(kComboMinWidth);
    m_fpsCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    settingsGrid->addWidget(m_fpsCombo, 3, 0);
    settingsGrid->addWidget(new QLabel("Změna snímkové frekvence (fps)", this), 3, 1);

    m_bitrateCombo = new QComboBox(this);
    m_bitrateCombo->addItems({"6 Mbit/s", "10 Mbit/s", "15 Mbit/s", "20 Mbit/s", "25 Mbit/s"});
    applyComboDefaultHighlight(m_bitrateCombo, kDefaultBitrateIndex);
    m_bitrateCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_bitrateCombo, 4, 0);
    settingsGrid->addWidget(new QLabel("Datový tok videa", this), 4, 1);

    m_audioCombo = new QComboBox(this);
    m_audioCombo->addItems({"Vypnout", "Ponechat originální"});
    applyComboDefaultHighlight(m_audioCombo, kDefaultAudioIndex);
    m_audioCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_audioCombo, 5, 0);
    settingsGrid->addWidget(new QLabel("Zvuk", this), 5, 1);

    m_outputDirCombo = new QComboBox(this);
    m_outputDirCombo->setMinimumWidth(kComboMinWidth);
    OutputLocations::installLocationComboHighlighting(m_outputDirCombo);
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    settingsGrid->addWidget(m_outputDirCombo, 6, 0);
    settingsGrid->addWidget(new QLabel("Kam se uloží videosoubor", this), 6, 1);
    m_manageLocationsBtn = new QPushButton("⚙ Spravovat umístění…", this);
    m_manageLocationsBtn->setStyleSheet(compactBtnStyle);
    settingsGrid->addWidget(m_manageLocationsBtn, 6, 2);

    m_existingFileCombo = new QComboBox(this);
    m_existingFileCombo->addItems({"Přepsat", "Přejmenovat"});
    applyComboDefaultHighlight(m_existingFileCombo, kDefaultExistingFileIndex);
    m_existingFileCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_existingFileCombo, 7, 0);
    settingsGrid->addWidget(new QLabel("Postup v případě existujícího názvu videosouboru", this), 7, 1);

    m_codecCombo = new QComboBox(this);
    m_codecCombo->addItems({"H264", "H265"});
    applyComboDefaultHighlight(m_codecCombo, kDefaultCodecIndex);
    m_codecCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_codecCombo, 8, 0);
    settingsGrid->addWidget(new QLabel("Kodek pro video", this), 8, 1);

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

void VideoToH26xPage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, &VideoToH26xPage::backRequested);
    connect(m_openVideoBtn, &QPushButton::clicked, this, &VideoToH26xPage::onAddVideos);
    connect(m_playPauseBtn, &QPushButton::clicked, this, &VideoToH26xPage::onPlayPause);
    connect(m_stopBtn, &QPushButton::clicked, this, &VideoToH26xPage::onStop);
    connect(m_helpBtn, &QPushButton::clicked, this, &VideoToH26xPage::onShowHelp);
    connect(m_guideBtn, &QPushButton::clicked, this, &VideoToH26xPage::startGuide);
    connect(m_removeSourceBtn, &QPushButton::clicked, this, &VideoToH26xPage::onRemoveSelectedSource);
    connect(m_sourceList, &QListWidget::itemClicked, this, &VideoToH26xPage::onSourceRowClicked);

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
    });
    connect(m_player, &VideoPlayerWidget::videoOpened, this, [this] {
        const VideoMetadata meta = m_player->metadata();
        const QString path = QString::fromStdString(meta.filePath);

        // Klik na už přidanou položku v seznamu znovu otevře stejnou cestu
        // do náhledu (jen přehrání), nesmí se ale přidat podruhé — a při
        // hromadném přidání může uživatel snadno vybrat stejný soubor dvakrát.
        const bool alreadyPresent = std::any_of(m_sources.begin(), m_sources.end(),
            [&](const H26xSource &s) { return OutputPathResolver::samePath(s.path, path); });

        if (!alreadyPresent) {
            H26xSource src;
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

    connect(m_rotationCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].rotationIndex = index;
            saveComboSetting(kSettingsRotationKey, index);
            applyRotationPreview();
        });
    connect(m_resizeCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].resizeIndex = index;
            saveComboSetting(kSettingsResizeKey, index);
        });
    connect(m_lengthCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].lengthIndex = index;
            saveComboSetting(kSettingsLengthKey, index);
            updateLengthCombo();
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
    connect(m_audioCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].audioIndex = index;
            saveComboSetting(kSettingsAudioKey, index);
        });
    connect(m_outputDirCombo, &QComboBox::currentIndexChanged, this,
        [this](int) {
            const QString id = m_outputDirCombo->currentData().toString();
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].outputDirId = id;
            QSettings().setValue(kSettingsOutputDirKey, id);
            updateOutputConflictCheck();
        });
    connect(m_manageLocationsBtn, &QPushButton::clicked, this, &VideoToH26xPage::onManageOutputLocations);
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

    connect(m_resetSettingsBtn, &QPushButton::clicked, this, &VideoToH26xPage::onResetSettings);
    connect(m_convertBtn, &QPushButton::clicked, this, &VideoToH26xPage::onPrimaryAction);
    connect(m_addToQueueBtn, &QPushButton::clicked, this, &VideoToH26xPage::onAddToQueue);
    connect(m_showQueueBtn, &QPushButton::clicked, this, &VideoToH26xPage::onShowQueue);
}

void VideoToH26xPage::saveComboSetting(const QString &key, int index) {
    QSettings().setValue(key, index);
}

void VideoToH26xPage::applyDefaultsToSource(H26xSource &src) {
    src.rotationIndex = clampedComboSetting(m_rotationCombo, kSettingsRotationKey, kDefaultRotationIndex);
    src.resizeIndex = clampedComboSetting(m_resizeCombo, kSettingsResizeKey, kDefaultResizeIndex);
    // Naposledy zvolená délka se přenese jen na zdroj, pro který dává smysl
    // (např. "Zkrátit" se nepoužije na 5s video); jinak zůstane Originální.
    src.lengthIndex = clampedComboSetting(m_lengthCombo, kSettingsLengthKey, kDefaultLengthIndex);
    if (!isLengthOptionAllowed(src.lengthIndex, src.meta.durationMs)) {
        src.lengthIndex = kDefaultLengthIndex;
    }
    src.fpsIndex = clampedComboSetting(m_fpsCombo, kSettingsFpsKey, kDefaultFpsIndex);
    src.bitrateIndex = clampedComboSetting(m_bitrateCombo, kSettingsBitrateKey, kDefaultBitrateIndex);
    src.audioIndex = clampedComboSetting(m_audioCombo, kSettingsAudioKey, kDefaultAudioIndex);
    src.outputDirId = OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId);
    src.existingFileIndex = clampedComboSetting(
        m_existingFileCombo, kSettingsExistingFileKey, kDefaultExistingFileIndex);
    src.codecIndex = clampedComboSetting(m_codecCombo, kSettingsCodecKey, kDefaultCodecIndex);
    src.outputFileName = QFileInfo(src.path).completeBaseName() + ".mp4";
}

void VideoToH26xPage::switchActiveSource(int newIndex) {
    if (newIndex < 0 || static_cast<size_t>(newIndex) >= m_sources.size()) {
        m_activeIndex = -1;
        return;
    }
    m_activeIndex = newIndex;
    const H26xSource &src = m_sources[static_cast<size_t>(newIndex)];

    { const QSignalBlocker b(m_rotationCombo); m_rotationCombo->setCurrentIndex(src.rotationIndex); }
    { const QSignalBlocker b(m_resizeCombo); m_resizeCombo->setCurrentIndex(src.resizeIndex); }
    { const QSignalBlocker b(m_lengthCombo); m_lengthCombo->setCurrentIndex(src.lengthIndex); }
    { const QSignalBlocker b(m_fpsCombo); m_fpsCombo->setCurrentIndex(src.fpsIndex); }
    { const QSignalBlocker b(m_bitrateCombo); m_bitrateCombo->setCurrentIndex(src.bitrateIndex); }
    { const QSignalBlocker b(m_audioCombo); m_audioCombo->setCurrentIndex(src.audioIndex); }
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, src.outputDirId);
    { const QSignalBlocker b(m_existingFileCombo); m_existingFileCombo->setCurrentIndex(src.existingFileIndex); }
    { const QSignalBlocker b(m_codecCombo); m_codecCombo->setCurrentIndex(src.codecIndex); }
    refreshComboDefaultHighlight(m_rotationCombo, kDefaultRotationIndex);
    refreshComboDefaultHighlight(m_resizeCombo, kDefaultResizeIndex);
    refreshComboDefaultHighlight(m_lengthCombo, kDefaultLengthIndex);
    refreshComboDefaultHighlight(m_fpsCombo, kDefaultFpsIndex);
    refreshComboDefaultHighlight(m_bitrateCombo, kDefaultBitrateIndex);
    refreshComboDefaultHighlight(m_audioCombo, kDefaultAudioIndex);
    refreshComboDefaultHighlight(m_existingFileCombo, kDefaultExistingFileIndex);
    refreshComboDefaultHighlight(m_codecCombo, kDefaultCodecIndex);
    { const QSignalBlocker b(m_outputFileNameEdit); m_outputFileNameEdit->setText(src.outputFileName); }

    applyRotationPreview();
    m_fpsCombo->setItemText(1, QString("Originální (%1 fps)").arg(src.meta.fps, 0, 'f', 2));
    updateLengthCombo();
    updateOutputConflictCheck();
}

void VideoToH26xPage::updateLengthCombo() {
    if (m_activeIndex < 0) {
        return;
    }
    H26xSource &src = m_sources[static_cast<size_t>(m_activeIndex)];

    m_lengthCombo->setItemText(kLengthOriginal, QString("Originální (%1)")
        .arg(QString::fromStdString(src.meta.durationSecondsString())));
    if (auto *model = qobject_cast<QStandardItemModel *>(m_lengthCombo->model())) {
        for (int i = 0; i < m_lengthCombo->count(); ++i) {
            if (QStandardItem *item = model->item(i)) {
                item->setEnabled(isLengthOptionAllowed(i, src.meta.durationMs));
            }
        }
    }

    // Zvuk se kopíruje celý a bez úpravy, takže při jakékoli změně délky by
    // nesouhlasil s obrazem — "Ponechat originální" je pak nedostupné.
    const bool lengthChanges = src.lengthIndex != kLengthOriginal;
    if (auto *model = qobject_cast<QStandardItemModel *>(m_audioCombo->model())) {
        if (QStandardItem *item = model->item(1)) {
            item->setEnabled(!lengthChanges);
        }
    }
    if (lengthChanges && src.audioIndex == 1) {
        src.audioIndex = 0;
        { const QSignalBlocker b(m_audioCombo); m_audioCombo->setCurrentIndex(0); }
        refreshComboDefaultHighlight(m_audioCombo, kDefaultAudioIndex);
    }
}

void VideoToH26xPage::onResetSettings() {
    if (m_activeIndex < 0) {
        return;
    }
    H26xSource &src = m_sources[static_cast<size_t>(m_activeIndex)];
    src.rotationIndex = kDefaultRotationIndex;
    src.resizeIndex = kDefaultResizeIndex;
    src.lengthIndex = kDefaultLengthIndex;
    src.fpsIndex = kDefaultFpsIndex;
    src.bitrateIndex = kDefaultBitrateIndex;
    src.audioIndex = kDefaultAudioIndex;
    src.outputDirId = OutputLocations::kDownloadsId;
    src.existingFileIndex = kDefaultExistingFileIndex;
    src.codecIndex = kDefaultCodecIndex;
    src.outputFileName = QFileInfo(src.path).completeBaseName() + ".mp4";

    saveComboSetting(kSettingsRotationKey, kDefaultRotationIndex);
    saveComboSetting(kSettingsResizeKey, kDefaultResizeIndex);
    saveComboSetting(kSettingsLengthKey, kDefaultLengthIndex);
    saveComboSetting(kSettingsFpsKey, kDefaultFpsIndex);
    saveComboSetting(kSettingsBitrateKey, kDefaultBitrateIndex);
    saveComboSetting(kSettingsAudioKey, kDefaultAudioIndex);
    QSettings().setValue(kSettingsOutputDirKey, QString(OutputLocations::kDownloadsId));
    saveComboSetting(kSettingsExistingFileKey, kDefaultExistingFileIndex);
    saveComboSetting(kSettingsCodecKey, kDefaultCodecIndex);

    switchActiveSource(m_activeIndex);
}

void VideoToH26xPage::onManageOutputLocations() {
    const QString currentId = m_outputDirCombo->currentData().toString();
    OutputLocationsDialog dialog(this);
    dialog.exec();
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, currentId);
}

void VideoToH26xPage::applyRotationPreview() {
    int degrees = 0;
    switch (m_rotationCombo->currentIndex()) {
        case 1: degrees = -90; break;  // Doleva
        case 2: degrees = 90; break;   // Doprava
        case 3: degrees = 180; break;  // 180 stupňů
        default: degrees = 0; break;
    }
    // Vizuální otočení náhledu (VideoPlayerWidget) — nezávislé na tom,
    // jestli je video zrovna načtené, ať se nastaví hned při příštím
    // otevření.
    m_player->setPreviewRotationDegrees(degrees);

    if (m_activeIndex < 0) {
        return;
    }
    const VideoMetadata &meta = m_sources[static_cast<size_t>(m_activeIndex)].meta;
    const bool swapDims = (degrees == 90 || degrees == -90);
    const int rotatedW = swapDims ? meta.height : meta.width;
    const int rotatedH = swapDims ? meta.width : meta.height;
    updateResizeComboLabels(rotatedW, rotatedH);
}

void VideoToH26xPage::updateResizeComboLabels(int sourceW, int sourceH) {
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

void VideoToH26xPage::computeTargetSize(int resizeIndex, int sourceW, int sourceH,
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

std::vector<OutputPathResolver::Result> VideoToH26xPage::resolveAllOutputs() const {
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
        reservedOutputs << result.path;  // ať se v rámci téhle dávky navzájem nekolidují
        results.push_back(result);
    }
    return results;
}

void VideoToH26xPage::updateOutputConflictCheck() {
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

    // Aktivní zdroj: pokud ho resolver přejmenoval, promítnout do pole i
    // do struktury (zablokovaný signál při switchActiveSource by zápis do
    // m_sources sám neudělal).
    if (m_activeIndex >= 0 && static_cast<size_t>(m_activeIndex) < results.size()) {
        const auto &activeResult = results[static_cast<size_t>(m_activeIndex)];
        if (activeResult.status == OutputPathResolver::Status::Renamed) {
            m_sources[static_cast<size_t>(m_activeIndex)].outputFileName = activeResult.fileName;
            const QSignalBlocker blocker(m_outputFileNameEdit);
            m_outputFileNameEdit->setText(activeResult.fileName);
        }
    }
}

void VideoToH26xPage::updatePrimaryButtonQueueState(bool readyWithoutQueue) {
    updatePrimaryButtonForQueue(m_convertBtn, !m_queue.empty(), "▶ Převést video", readyWithoutQueue);
}

void VideoToH26xPage::onPrimaryAction() {
    if (!m_queue.empty()) {
        onProcessQueue();
    } else {
        onConvertVideo();
    }
}

void VideoToH26xPage::onAddVideos() {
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

void VideoToH26xPage::openNextPendingPath() {
    openNextPendingVideo(m_pendingAddPaths, m_player);
}

void VideoToH26xPage::refreshSourceList() {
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

void VideoToH26xPage::onSourceRowClicked(QListWidgetItem *item) {
    const int row = m_sourceList->row(item);
    if (row < 0 || static_cast<size_t>(row) >= m_sources.size()) {
        return;
    }
    switchActiveSource(row);
    m_player->openVideo(m_sources[static_cast<size_t>(row)].path.toStdString());
}

void VideoToH26xPage::onRemoveSelectedSource() {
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

void VideoToH26xPage::clearSources() {
    m_sources.clear();
    m_activeIndex = -1;
    m_sourceList->clear();
    m_sourceListContainer->setVisible(false);
    m_settingsContainer->setVisible(false);
    m_metadataPanel->clear();
    m_metadataPanel->setVisible(false);
    m_player->closeVideo();
    m_existingFileWarningLabel->setVisible(false);
    updatePrimaryButtonQueueState(false);  // s neprázdnou frontou zůstává aktivní
    m_addToQueueBtn->setEnabled(false);
    m_playPauseBtn->setEnabled(false);
    m_stopBtn->setEnabled(false);
}

void VideoToH26xPage::startGuide() {
    std::vector<GuideStep> steps;
    steps.push_back({.title = "Převod videa do H264/H265",
        .text = "Nástroj z existujícího videa vyrobí <b>novou kopii</b> v jiném kodeku, rozlišení, snímkové "
                "frekvenci nebo s otočením — hodí se ke sjednocení videí z různých zdrojů pro přehrávače. "
                "Průvodce vás provede celým postupem — kdykoli ho můžete ukončit tlačítkem <b>Zavřít</b> "
                "nebo klávesou Esc."});
    steps.push_back({.title = "Vložení videí",
        .text = "Videa vložíte tlačítkem <b>Vložit videa</b> (jde vybrat víc souborů najednou) "
                "nebo je přetáhnete myší do plochy náhledu.",
        .target = [this] { return static_cast<QWidget *>(m_openVideoBtn); }});
    steps.push_back({.title = "Vložte video",
        .text = "Vložte do plochy náhledu aspoň jedno vlastní video — kliknutím do plochy nebo přetažením souboru. "
                "Ukázkové video průvodce nevytváří.",
        .target = [this] { return static_cast<QWidget *>(m_player); },
        .ready = [this] { return !m_sources.empty(); },
        .waitHint = "Průvodce pokračuje sám, jakmile je v seznamu aspoň jedno video.",
        .autoAdvance = true,
        .allowInteraction = true});
    steps.push_back({.title = "Seznam videí",
        .text = "Tady jsou všechna vložená videa. <b>Kliknutím na položku</b> se video zobrazí v náhledu "
                "a zpřístupní se <b>jeho vlastní nastavení</b> — každé video si tak může nést jiné rozlišení, "
                "fps i kodek. Tlačítkem <b>Odebrat vybrané</b> video ze seznamu vyřadíte.",
        .target = [this] { return static_cast<QWidget *>(m_sourceListContainer); }});
    steps.push_back({.title = "Otočení videa",
        .text = "Výstup se může otočit <b>doleva</b>, <b>doprava</b> (o 90°) nebo <b>o 180 stupňů</b> — bez ohledu "
                "na to, jestli zdroj nese metadata o pootočení. Doporučeno <b>Bez otočení</b>, pokud video už "
                "vypadá správně.",
        .target = [this] { return static_cast<QWidget *>(m_rotationCombo); }});
    steps.push_back({.title = "Změna rozlišení",
        .text = "<b>Originální</b> nechá rozlišení beze změny, jinak vybíráte z <b>FullHD</b>, <b>4K</b>, "
                "<b>1280×1024</b> a <b>1920×870</b>. Video se do rámečku vejde se zachováním poměru stran "
                "(nikdy se neroztáhne ani neořízne), u videa na výšku se rámeček prohodí. Roletka ukazuje "
                "skutečný výsledný rozměr; zvětšení appka před spuštěním upozorní.",
        .target = [this] { return static_cast<QWidget *>(m_resizeCombo); }});
    steps.push_back({.title = "Změna délky",
        .text = "<b>Originální</b> nechá délku videa beze změny (v roletce je vidět skutečná délka). Ostatní volby "
                "upraví výstup na přesných <b>10 sekund</b>: <b>Zkrátit useknutím konce</b> zahodí vše za 10. sekundou, "
                "<b>Zkrátit zrychlením</b> video zrychlí, <b>Prodloužit zpomalením</b> ho zpomalí. Zkrátit jde jen "
                "video delší než 10 s, prodloužit jen kratší; u videa přesně na 10 s je nabídka šedá. "
                "Se změnou délky se zvuk neponechává.",
        .target = [this] { return static_cast<QWidget *>(m_lengthCombo); }});
    steps.push_back({.title = "Snímková frekvence",
        .text = "Kolik snímků za sekundu bude mít výstup. Výchozích <b>30 fps</b> sjednotí videa z různých zdrojů; "
                "<b>Originální</b> zachová přesně snímkovou frekvenci zdroje.",
        .target = [this] { return static_cast<QWidget *>(m_fpsCombo); }});
    steps.push_back({.title = "Datový tok",
        .text = "Kolik dat za sekundu smí výstup zabírat — je to strop, skutečná velikost souboru může být nižší. "
                "Doporučeno <b>6 Mbit/s</b>; vyšší hodnoty (10–25 Mbit/s) volte jen pro náročnější obsah "
                "nebo výkonnější přehrávače.",
        .target = [this] { return static_cast<QWidget *>(m_bitrateCombo); }});
    steps.push_back({.title = "Zvuk",
        .text = "<b>Vypnout</b> vyrobí video bez zvuku (doporučeno pro signage smyčky), <b>Ponechat originální</b> "
                "převezme zvukovou stopu zdroje beze změny.",
        .target = [this] { return static_cast<QWidget *>(m_audioCombo); }});
    steps.push_back({.title = "Kam se video uloží",
        .text = "Cílová složka (Downloads, sdílená síťová složka, nebo vlastní umístění, která si přidáte "
                "tlačítkem <b>Spravovat umístění…</b>).",
        .target = [this] { return static_cast<QWidget *>(m_outputDirCombo); }});
    steps.push_back({.title = "Existující soubor",
        .text = "Co se stane, když v cílové složce už soubor stejného jména je: <b>Přepsat</b> ho nahradí, "
                "<b>Přejmenovat</b> předsadí před název <b>NEW_</b>, dokud není unikátní. Appka navíc nikdy "
                "nedovolí přepsat zdrojové video — takovou kombinaci názvu a složky zablokuje.",
        .target = [this] { return static_cast<QWidget *>(m_existingFileCombo); }});
    steps.push_back({.title = "Kodek",
        .text = "<b>H264</b> je doporučený — nejširší kompatibilita se staršími a levnými zařízeními. "
                "<b>H265</b> (HEVC) dá při stejné kvalitě menší soubor, ale ne všechny starší přehrávače "
                "ho zvládnou.",
        .target = [this] { return static_cast<QWidget *>(m_codecCombo); }});
    steps.push_back({.title = "Název souboru a reset",
        .text = "<b>Název souboru</b> je přednastavený podle jména zdroje; příponu appka doplní sama. "
                "Tlačítko <b>Reset nastavení</b> vrátí všechny roletky na výchozí hodnoty.",
        .target = [this] { return static_cast<QWidget *>(m_outputFileNameEdit); }});
    steps.push_back({.title = "Převod videa",
        .text = "Tlačítko <b>Převést video</b> zpracuje všechna vložená videa najednou, každé s jeho vlastním "
                "nastavením. Průběh jde pozastavit nebo zrušit; hotový soubor appka ještě ověří.",
        .target = [this] { return static_cast<QWidget *>(m_convertBtn); }});
    steps.push_back({.title = "Fronta úkolů",
        .text = "Chcete-li postupně nachystat víc dávek, tlačítkem <b>Přidat</b> zařadíte všechna vložená "
                "videa do fronty a můžete rovnou vkládat další. <b>Zobrazit</b> ukáže přehled fronty "
                "a hlavní tlačítko se pak změní na zpracování celé fronty.",
        .target = [this] { return m_addToQueueBtn->parentWidget()->parentWidget(); }});
    steps.push_back({.title = "To je vše",
        .text = "Podrobný popis všech voleb najdete v <b>Nápovědě</b>, a průvodce si můžete kdykoli pustit znovu "
                "tlačítkem <b>Průvodce</b>.",
        .target = [this] { return m_helpBtn->parentWidget(); }});

    auto *guide = new GuideOverlay(this, std::move(steps));
    guide->start();
}

void VideoToH26xPage::onShowHelp() {
    VideoToH26xHelpDialog dlg(this);
    dlg.exec();
}

void VideoToH26xPage::onPlayPause() {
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

void VideoToH26xPage::onStop() {
    m_player->pause();
    m_player->seekToMs(0);
    m_playPauseBtn->setText("▶ Přehrát");
    m_isPlaying = false;
}

bool VideoToH26xPage::buildJobsFromSources(std::vector<VideoToH26xWorker::Job> &outJobs, bool warnOnUpscale) {
    outJobs.clear();
    if (m_sources.empty()) {
        return false;
    }

    for (const auto &src : m_sources) {
        const QString dir = OutputLocations::pathForId(src.outputDirId);
        if (dir.isEmpty() || !QDir(dir).exists()) {
            QMessageBox::warning(this, "Převést video",
                "Cílová složka není dostupná:\n" + dir);
            return false;
        }
    }

    if (warnOnUpscale) {
        const bool anyUpscale = std::any_of(m_sources.begin(), m_sources.end(),
            [this](const H26xSource &src) {
                const bool swapDims = (src.rotationIndex == 1 || src.rotationIndex == 2);
                const int rotatedW = swapDims ? src.meta.height : src.meta.width;
                const int rotatedH = swapDims ? src.meta.width : src.meta.height;
                int targetW = 0, targetH = 0;
                computeTargetSize(src.resizeIndex, rotatedW, rotatedH, targetW, targetH);
                return targetW > rotatedW || targetH > rotatedH;
            });
        if (anyUpscale) {
            const auto answer = QMessageBox::warning(this, "Převést video",
                "Zvolené rozlišení je u některých videí větší než jejich zdrojové "
                "rozlišení — výstup bude zvětšený a může být rozmazaný.\n\n"
                "Chcete přesto pokračovat?",
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (answer != QMessageBox::Yes) {
                return false;
            }
        }
    }

    // Autoritativní rozhodnutí o výstupní cestě — stejná funkce jako živá
    // kontrola v UI, takže se politika "Přepsat/Přejmenovat" ani kolize
    // s frontou nedají obejít tím, že se stav UI nestihl přepočítat.
    const auto results = resolveAllOutputs();
    for (const auto &result : results) {
        if (result.isBlocking()) {
            QMessageBox::warning(this, "Převést video", result.message);
            return false;
        }
    }

    outJobs.reserve(m_sources.size());
    for (size_t i = 0; i < m_sources.size(); ++i) {
        const H26xSource &src = m_sources[i];

        const bool swapDims = (src.rotationIndex == 1 || src.rotationIndex == 2);
        const int rotatedW = swapDims ? src.meta.height : src.meta.width;
        const int rotatedH = swapDims ? src.meta.width : src.meta.height;
        int targetW = 0, targetH = 0;
        computeTargetSize(src.resizeIndex, rotatedW, rotatedH, targetW, targetH);

        VideoToH26xSettings settings;
        settings.targetWidth = targetW;
        settings.targetHeight = targetH;
        settings.targetFps = kFpsValues[std::clamp(src.fpsIndex, 0,
            static_cast<int>(std::size(kFpsValues)) - 1)];
        settings.bitrateBps = kBitrateMbitValues[std::clamp(src.bitrateIndex, 0,
            static_cast<int>(std::size(kBitrateMbitValues)) - 1)] * 1'000'000;
        switch (src.rotationIndex) {
            case 1: settings.rotationDegrees = -90; break;  // Doleva
            case 2: settings.rotationDegrees = 90; break;   // Doprava
            case 3: settings.rotationDegrees = 180; break;  // 180 stupňů
            default: settings.rotationDegrees = 0; break;
        }
        settings.useH265 = src.codecIndex == 1;
        if (src.lengthIndex != kLengthOriginal) {
            settings.targetDurationMs = static_cast<int>(VideoMetadata::kExpectedDurationMs);
            settings.stretchToTarget = src.lengthIndex == kLengthSpeedUp || src.lengthIndex == kLengthSlowDown;
        }
        settings.keepAudio = src.audioIndex == 1 && src.lengthIndex == kLengthOriginal;

        VideoToH26xWorker::Job job;
        job.sourcePath = src.path;
        job.settings = settings;
        job.outputPath = results[i].path;
        job.expectedDurationMs = VideoToH26xEncoder::outputDurationMs(settings, src.meta.durationMs);
        job.effectiveFps = VideoToH26xEncoder::resolveEffectiveFps(src.meta.fps, settings.targetFps);
        outJobs.push_back(job);
    }
    return true;
}

void VideoToH26xPage::onConvertVideo() {
    std::vector<VideoToH26xWorker::Job> jobs;
    if (!buildJobsFromSources(jobs, /*warnOnUpscale=*/true)) {
        return;
    }
    clearSources();
    runEncodeSession(std::move(jobs));
}

void VideoToH26xPage::onAddToQueue() {
    std::vector<VideoToH26xWorker::Job> jobs;
    if (!buildJobsFromSources(jobs, /*warnOnUpscale=*/true)) {
        return;
    }

    // Kolize výstupu se zdroji i výstupy už čekajících úkolů řeší
    // OutputPathResolver uvnitř resolveAllOutputs(). Zbývá jen opačný
    // směr: existující úkol ve frontě by přepsal zdroj některého z
    // nových úkolů — ten resolver z principu vyřešit nemůže, protože by
    // musel měnit už zařazený úkol.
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
        const H26xSource *matchedSrc = nullptr;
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
        item.summary = QString("%1  —  %2×%3, %4 fps")
            .arg(QFileInfo(job.outputPath).fileName())
            .arg(job.settings.targetWidth > 0 ? job.settings.targetWidth
                                               : (matchedSrc ? matchedSrc->meta.width : 0))
            .arg(job.settings.targetHeight > 0 ? job.settings.targetHeight
                                                : (matchedSrc ? matchedSrc->meta.height : 0))
            .arg(job.effectiveFps);
        item.job = std::move(job);
        m_queue.push_back(std::move(item));
    }

    clearSources();
    updatePrimaryButtonQueueState(false);
    m_showQueueBtn->setEnabled(true);
    refreshQueueDialog();
}

void VideoToH26xPage::onProcessQueue() {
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

    std::vector<VideoToH26xWorker::Job> jobs;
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

void VideoToH26xPage::clearQueue() {
    m_queue.clear();
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(false);
    if (m_queueDialog) {
        m_queueDialog->close();
    }
}

void VideoToH26xPage::refreshQueueDialog() {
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

void VideoToH26xPage::onShowQueue() {
    refreshQueueDialog();
    if (m_queueDialog) {
        m_queueDialog->show();
        m_queueDialog->raise();
    }
}

QString VideoToH26xPage::resolveOutputDir() const {
    return OutputLocations::pathForId(m_outputDirCombo->currentData().toString());
}

void VideoToH26xPage::runEncodeSession(std::vector<VideoToH26xWorker::Job> jobs) {
    // Průběh, vlákno, historie, notifikace i otevření Finderu řeší
    // sdílený EncodeSession::run() — tady zbývá jen stav tlačítek
    // stránky, ten má každá dlaždice vlastní.
    m_backBtn->setEnabled(false);
    m_convertBtn->setEnabled(false);
    m_addToQueueBtn->setEnabled(false);
    m_showQueueBtn->setEnabled(false);

    EncodeSession::run<VideoToH26xWorker>(this, std::move(jobs), {
        "Převádím video",
        "Převést video",
        "Převod videa do H264/H265",
        "videí",
        "Video vytvořeno: %1",
    });

    m_backBtn->setEnabled(true);
    updateOutputConflictCheck();
    m_playPauseBtn->setEnabled(m_player->hasVideo());
    m_stopBtn->setEnabled(m_player->hasVideo());
    m_showQueueBtn->setEnabled(!m_queue.empty());
}
