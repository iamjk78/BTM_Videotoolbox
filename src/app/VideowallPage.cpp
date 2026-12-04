#include "VideowallPage.hpp"
#include "GuideOverlay.hpp"
#include "ToolbarStyle.hpp"
#include "ComboBoxStyle.hpp"
#include "OutputLocations.hpp"
#include "OutputLocationsDialog.hpp"
#include "VideoPlayerWidget.hpp"
#include "FrameZoomDialog.hpp"
#include "VideowallWorker.hpp"
#include "EncodeSessionRunner.hpp"
#include "QueueDialog.hpp"
#include "VideowallHelpDialog.hpp"
#include "ScrollToTopButton.hpp"
#include "../core/VideoMetadata.hpp"
#include "../core/SystemUsageMonitor.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPushButton>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QFontMetrics>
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
#include "DockProgress.hpp"
#include "SystemNotifier.hpp"
#include "FileHistory.hpp"
#include <memory>
#include <algorithm>
#include <cmath>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastVideo/directory";

constexpr const char *kSettingsCodecKey = "videowall/codec";
constexpr const char *kSettingsBitrateKey = "videowall/bitrate";
constexpr const char *kSettingsOutputDirKey = "videowall/outputDir";
constexpr const char *kSettingsExistingFileKey = "videowall/existingFile";

constexpr int kDefaultCodecIndex = 0;        // H264
constexpr int kDefaultBitrateIndex = 1;      // 10 Mbit/s (min. volba je 6)
constexpr int kDefaultExistingFileIndex = 1; // Přejmenovat (bezpečnější — nepřepíše cizí soubor)

constexpr int kBitrateMbitValues[] = {6, 10, 15, 20, 25};

constexpr int kRequiredWidth = 1920;
constexpr int kRequiredHeight = 1080;

// Tolerance délky videí — stejná hodnota a stejný důvod jako
// ComparisonEngine.cpp (zaokrouhlení kontejneru/keyframů).
constexpr int64_t kDurationMismatchToleranceMs = 500;

const QString kSlotLabels[4] = {"Levá horní", "Pravá horní", "Levá dolní", "Pravá dolní"};

// Naměřená špička RAM při reálném 4K enkódování (veryslow + CRF18, 4
// obsazené pozice, 10s výstup) byla ~3,4 GB — nezávisle na délce/velikosti
// zdrojových souborů (x264 lookahead okno má pevnou délku, ne úměrnou
// délce videa), jen na rozlišení výstupu a presetu, které jsou u
// Videowallu vždy stejné. S rezervou počítáme se 4 GB.
constexpr uint64_t kEstimatedPeakRamBytes = 4ULL * 1024 * 1024 * 1024;

}  // namespace

VideowallPage::VideowallPage(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
    setupConnections();
}

void VideowallPage::createLayout() {
    auto content = new QWidget;
    auto scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidget(content);

    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->addWidget(scrollArea);

    auto mainLayout = new QVBoxLayout(content);

    // Stejné styly tlačítek jako VideoMergePage/VideoToH26xPage — ať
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

    // Bez ostrůvku "otevřít soubor" — na rozdíl od standardu v CLAUDE.md
    // (zdokumentovaná výjimka tam): otevírání je 4 nezávislé akce
    // zabudované přímo do obsahu (klik na konkrétní prázdný slot), ne
    // jedno tlačítko v toolbaru.
    auto playbackGroup = makeIsland(this);
    auto playbackGroupLayout = islandLayout(playbackGroup);

    m_playPauseAllBtn = new QPushButton("▶ Přehrát vše", this);
    m_stopAllBtn = new QPushButton("⏹ Zastavit vše", this);
    m_playPauseAllBtn->setStyleSheet(compactBtnStyle);
    m_stopAllBtn->setStyleSheet(compactStopBtnStyle);
    m_playPauseAllBtn->setEnabled(false);  // dokud není obsazená aspoň 1 pozice
    m_stopAllBtn->setEnabled(false);
    playbackGroupLayout->addWidget(m_playPauseAllBtn);
    playbackGroupLayout->addWidget(m_stopAllBtn);

    m_buildBtn = new QPushButton("🧩 Sestavit videowall", this);
    m_buildBtn->setStyleSheet(primaryBtnStyle);
    m_buildBtn->setEnabled(false);  // dokud není obsazená aspoň 1 pozice

    auto primaryGroup = makeIsland(this, primaryGroupFrameStyle);
    auto primaryGroupLayout = islandLayout(primaryGroup);
    primaryGroupLayout->addWidget(m_buildBtn);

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
    controlsLayout->addWidget(playbackGroup, 0, Qt::AlignBottom);
    controlsLayout->addWidget(primaryGroup, 0, Qt::AlignBottom);
    controlsLayout->addWidget(queueContainer, 0, Qt::AlignBottom);
    controlsLayout->addStretch();
    controlsLayout->addWidget(helpGroup, 0, Qt::AlignBottom);

    mainLayout->addLayout(controlsLayout);

    // 2×2 mřížka slotů — každý blok je VideoPlayerWidget (reuse) + tenký
    // informační řádek (popisek pozice/soubor/délka + Odebrat).
    auto slotsGrid = new QGridLayout();
    slotsGrid->setHorizontalSpacing(12);
    slotsGrid->setVerticalSpacing(10);

    for (int i = 0; i < 4; ++i) {
        auto slotContainer = new QWidget(content);
        auto slotLayout = new QVBoxLayout(slotContainer);
        slotLayout->setContentsMargins(0, 0, 0, 0);
        slotLayout->setSpacing(4);

        m_players[static_cast<size_t>(i)] = new VideoPlayerWidget(slotContainer);
        // Výchozí nápověda zmiňuje "tlačítko nahoře" (toolbar) — u Videowallu
        // je ale tlačítko pro vložení videa ("📁 Vložit") až pod náhledem.
        m_players[static_cast<size_t>(i)]->setEmptyHintText(
            "Přetáhni sem video\nnebo použij tlačítko pod náhledem, nebo klikni sem");
        slotLayout->addWidget(m_players[static_cast<size_t>(i)]);

        auto infoRow = new QHBoxLayout();
        auto infoLabel = new QLabel(kSlotLabels[i] + " — prázdné", slotContainer);
        infoLabel->setStyleSheet("font-size: 11px; color: #6b7280;");
        m_slotInfoLabels[static_cast<size_t>(i)] = infoLabel;

        // "Vložit"/"Odebrat" se navzájem vylučují (jen jeden z nich dává v
        // daný okamžik smysl) — přepínání viditelnosti řeší updateSlotState().
        auto addBtn = new QPushButton("📁 Vložit", slotContainer);
        addBtn->setStyleSheet(baseBtnStyle);
        m_slotAddBtns[static_cast<size_t>(i)] = addBtn;

        auto removeBtn = new QPushButton("✕ Odebrat", slotContainer);
        removeBtn->setStyleSheet(baseBtnStyle);
        removeBtn->setVisible(false);
        m_slotRemoveBtns[static_cast<size_t>(i)] = removeBtn;

        infoRow->addWidget(infoLabel, 1);
        infoRow->addWidget(addBtn);
        infoRow->addWidget(removeBtn);
        slotLayout->addLayout(infoRow);

        slotsGrid->addWidget(slotContainer, i / 2, i % 2);
    }

    mainLayout->addLayout(slotsGrid);

    // Nastavení sestavení — skrytá, dokud není obsazená aspoň 1 pozice.
    m_settingsContainer = new QWidget(content);
    auto settingsContainerLayout = new QVBoxLayout(m_settingsContainer);
    settingsContainerLayout->setContentsMargins(0, 0, 0, 0);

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
    settingsGrid->addWidget(new QLabel("Kam se uloží videosoubor", this), 2, 1);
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

void VideowallPage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, &VideowallPage::backRequested);
    connect(m_playPauseAllBtn, &QPushButton::clicked, this, &VideowallPage::onPlayPauseAll);
    connect(m_stopAllBtn, &QPushButton::clicked, this, &VideowallPage::onStopAll);
    connect(m_helpBtn, &QPushButton::clicked, this, &VideowallPage::onShowHelp);
    connect(m_guideBtn, &QPushButton::clicked, this, &VideowallPage::startGuide);

    for (int i = 0; i < 4; ++i) {
        VideoPlayerWidget *player = m_players[static_cast<size_t>(i)];

        connect(player, &VideoPlayerWidget::clicked, this, [this, i] { onSlotClicked(i); });
        connect(player, &VideoPlayerWidget::errorOccurred, this, [this, i](const QString &e) {
            QMessageBox::warning(this, "Chyba — video", kSlotLabels[i] + ": " + e);
            updateSlotState(i);
        });
        connect(player, &VideoPlayerWidget::videoOpening, this, [this, i] {
            m_slotInfoLabels[static_cast<size_t>(i)]->setText(kSlotLabels[i] + " — načítám…");
            m_slotAddBtns[static_cast<size_t>(i)]->setEnabled(false);
            m_slotRemoveBtns[static_cast<size_t>(i)]->setEnabled(false);
        });
        connect(player, &VideoPlayerWidget::videoOpened, this, [this, i] {
            const VideoMetadata meta = m_players[static_cast<size_t>(i)]->metadata();
            if (meta.width != kRequiredWidth || meta.height != kRequiredHeight) {
                QMessageBox::information(this, "Přidat video",
                    QString("Video má rozlišení %1×%2, ale pozice \"%3\" vyžaduje přesně "
                            "%4×%5 (FullHD). Video nebylo přidáno.")
                        .arg(meta.width).arg(meta.height)
                        .arg(kSlotLabels[i]).arg(kRequiredWidth).arg(kRequiredHeight));
                m_players[static_cast<size_t>(i)]->closeVideo();
                updateSlotState(i);
                return;
            }
            updateSlotState(i);
            updateDefaultFileName();
            updateOutputConflictCheck();
            QSettings().setValue(kSettingsLastDirectoryKey,
                QFileInfo(QString::fromStdString(meta.filePath)).absolutePath());
        });
        connect(m_slotAddBtns[static_cast<size_t>(i)], &QPushButton::clicked, this,
            [this, i] { onAddVideoToSlot(i); });
        connect(m_slotRemoveBtns[static_cast<size_t>(i)], &QPushButton::clicked, this,
            [this, i] { onRemoveSlot(i); });
    }

    connect(m_codecCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) { saveComboSetting(kSettingsCodecKey, index); });
    connect(m_bitrateCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) { saveComboSetting(kSettingsBitrateKey, index); });
    connect(m_outputDirCombo, &QComboBox::currentIndexChanged, this,
        [this](int) {
            QSettings().setValue(kSettingsOutputDirKey, m_outputDirCombo->currentData().toString());
            updateOutputConflictCheck();
        });
    connect(m_manageLocationsBtn, &QPushButton::clicked, this, &VideowallPage::onManageOutputLocations);
    connect(m_existingFileCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            saveComboSetting(kSettingsExistingFileKey, index);
            updateOutputConflictCheck();
        });

    connect(m_outputFileNameEdit, &QLineEdit::textChanged, this,
        [this] { updateOutputConflictCheck(); });
    connect(m_outputFileNameEdit, &QLineEdit::editingFinished, this, [this] {
        const QString text = m_outputFileNameEdit->text().trimmed();
        if (!text.endsWith(".mp4", Qt::CaseInsensitive)) {
            m_outputFileNameEdit->setText(QFileInfo(text).completeBaseName() + ".mp4");
        }
    });

    connect(m_resetSettingsBtn, &QPushButton::clicked, this, &VideowallPage::onResetSettings);
    connect(m_buildBtn, &QPushButton::clicked, this, &VideowallPage::onPrimaryAction);
    connect(m_addToQueueBtn, &QPushButton::clicked, this, &VideowallPage::onAddToQueue);
    connect(m_showQueueBtn, &QPushButton::clicked, this, &VideowallPage::onShowQueue);
}

void VideowallPage::saveComboSetting(const QString &key, int index) {
    QSettings().setValue(key, index);
}

void VideowallPage::restoreComboSettings() {
    m_codecCombo->setCurrentIndex(
        clampedComboSetting(m_codecCombo, kSettingsCodecKey, kDefaultCodecIndex));
    m_bitrateCombo->setCurrentIndex(
        clampedComboSetting(m_bitrateCombo, kSettingsBitrateKey, kDefaultBitrateIndex));
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    m_existingFileCombo->setCurrentIndex(
        clampedComboSetting(m_existingFileCombo, kSettingsExistingFileKey, kDefaultExistingFileIndex));
}

void VideowallPage::onResetSettings() {
    m_codecCombo->setCurrentIndex(kDefaultCodecIndex);
    m_bitrateCombo->setCurrentIndex(kDefaultBitrateIndex);
    m_outputDirCombo->setCurrentIndex(m_outputDirCombo->findData(QString(OutputLocations::kDownloadsId)));
    m_existingFileCombo->setCurrentIndex(kDefaultExistingFileIndex);
    updateDefaultFileName();
    updateOutputConflictCheck();
}

void VideowallPage::onManageOutputLocations() {
    const QString currentId = m_outputDirCombo->currentData().toString();
    OutputLocationsDialog dialog(this);
    dialog.exec();
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, currentId);
}

QString VideowallPage::resolveOutputDir() const {
    return OutputLocations::pathForId(m_outputDirCombo->currentData().toString());
}

OutputPathResolver::Request VideowallPage::buildResolverRequest(const QString &fileName) const {
    OutputPathResolver::Request request;
    request.outputDir = resolveOutputDir();
    request.fileName = fileName;
    request.policy = m_existingFileCombo->currentIndex() == 0
        ? OutputPathResolver::ExistingFilePolicy::Overwrite
        : OutputPathResolver::ExistingFilePolicy::Rename;

    // sourcePath necháváme prázdné — obsazených pozic může být víc, všechny
    // (i zdroje/výstupy úkolů už čekajících ve frontě) jdou do
    // protectedSources/reservedOutputs, ať výstup nemůže přepsat žádnou z nich.
    for (const auto *player : m_players) {
        if (player->hasVideo()) {
            request.protectedSources << QString::fromStdString(player->metadata().filePath);
        }
    }
    for (const auto &queued : m_queue) {
        request.reservedOutputs << queued.job.outputPath;
        for (const QString &qsrc : queued.job.sourcePaths) {
            if (!qsrc.isEmpty()) {
                request.protectedSources << qsrc;
            }
        }
    }
    return request;
}

void VideowallPage::updatePrimaryButtonQueueState(bool readyWithoutQueue) {
    updatePrimaryButtonForQueue(m_buildBtn, !m_queue.empty(), "🧩 Sestavit videowall", readyWithoutQueue);
}

void VideowallPage::onPrimaryAction() {
    if (!m_queue.empty()) {
        onProcessQueue();
    } else {
        onBuildVideowall();
    }
}

void VideowallPage::updateOutputConflictCheck() {
    m_existingFileWarningLabel->setVisible(false);
    m_hasBlockingConflict = false;

    const bool anyOccupied = std::any_of(m_players.begin(), m_players.end(),
        [](const VideoPlayerWidget *p) { return p->hasVideo(); });
    const QString fileName = QFileInfo(m_outputFileNameEdit->text().trimmed()).fileName();
    const QString outputDir = resolveOutputDir();
    if (fileName.isEmpty() || outputDir.isEmpty() || !QDir(outputDir).exists()) {
        updatePrimaryButtonQueueState(anyOccupied);
        m_addToQueueBtn->setEnabled(anyOccupied);
        return;
    }

    const auto result = OutputPathResolver::resolve(buildResolverRequest(fileName));

    m_hasBlockingConflict = result.isBlocking();
    updatePrimaryButtonQueueState(anyOccupied && !m_hasBlockingConflict);
    m_addToQueueBtn->setEnabled(anyOccupied && !m_hasBlockingConflict);

    if (!result.message.isEmpty()) {
        m_existingFileWarningLabel->setText(result.message);
        m_existingFileWarningLabel->setVisible(true);
    }

    if (result.status == OutputPathResolver::Status::Renamed) {
        const QSignalBlocker blocker(m_outputFileNameEdit);
        m_outputFileNameEdit->setText(result.fileName);
    }
}

void VideowallPage::updateDefaultFileName() {
    QString combined;
    for (const auto *player : m_players) {
        if (player->hasVideo()) {
            combined += QFileInfo(QString::fromStdString(player->metadata().filePath))
                .completeBaseName().left(5);
        }
    }
    if (!combined.isEmpty()) {
        m_outputFileNameEdit->setText(combined + ".mp4");
    }
}

void VideowallPage::updateSlotState(int slot) {
    VideoPlayerWidget *player = m_players[static_cast<size_t>(slot)];
    QLabel *label = m_slotInfoLabels[static_cast<size_t>(slot)];
    if (player->hasVideo()) {
        const VideoMetadata meta = player->metadata();
        const QString fileName = QFileInfo(QString::fromStdString(meta.filePath)).fileName();
        const QString prefix = kSlotLabels[slot] + " — ";
        const QString suffix = ", " + QString::fromStdString(meta.durationString());

        // Dlouhý název souboru (bez mezer) by jinak natáhl label přes
        // pevných 400px VideoPlayerWidgetu nad ním a rozbil by tím celou
        // 2×2 mřížku (sloupec by se roztáhl mimo okno appky). Zkrátíme
        // proto elipsou jen jméno souboru, popisek pozice a délka zůstávají
        // celé — plný název je vidět v tooltipu.
        const QFontMetrics fm(label->font());
        const int availableWidth = label->width() > 0 ? label->width() : 260;
        const int fileNameMaxWidth = std::max(0,
            availableWidth - fm.horizontalAdvance(prefix) - fm.horizontalAdvance(suffix));
        const QString elidedFileName = fm.elidedText(fileName, Qt::ElideMiddle, fileNameMaxWidth);

        label->setText(prefix + elidedFileName + suffix);
        label->setToolTip(fileName);
        m_slotAddBtns[static_cast<size_t>(slot)]->setVisible(false);
        m_slotRemoveBtns[static_cast<size_t>(slot)]->setVisible(true);
        m_slotRemoveBtns[static_cast<size_t>(slot)]->setEnabled(true);
    } else {
        label->setText(kSlotLabels[slot] + " — prázdné");
        label->setToolTip(QString());
        m_slotAddBtns[static_cast<size_t>(slot)]->setVisible(true);
        m_slotAddBtns[static_cast<size_t>(slot)]->setEnabled(true);
        m_slotRemoveBtns[static_cast<size_t>(slot)]->setVisible(false);
    }

    const bool anyOccupied = std::any_of(m_players.begin(), m_players.end(),
        [](const VideoPlayerWidget *p) { return p->hasVideo(); });
    m_playPauseAllBtn->setEnabled(anyOccupied);
    m_stopAllBtn->setEnabled(anyOccupied);
    m_settingsContainer->setVisible(anyOccupied);
    if (anyOccupied) {
        restoreComboSettings();
    } else {
        m_outputFileNameEdit->clear();
        m_existingFileWarningLabel->setVisible(false);
    }
}

void VideowallPage::onSlotClicked(int slot) {
    VideoPlayerWidget *player = m_players[static_cast<size_t>(slot)];
    if (!player->hasVideo()) {
        onAddVideoToSlot(slot);
        return;
    }
    auto dlg = new FrameZoomDialog(player->currentFrameImage(), "Zoom — " + kSlotLabels[slot], this);
    dlg->exec();
    delete dlg;
}

void VideowallPage::onAddVideoToSlot(int slot) {
    const QString startDir = QSettings().value(kSettingsLastDirectoryKey).toString();
    // parent = nullptr — viz stejné odůvodnění u ComparisonPage::onOpenLeftVideo
    // (nativní panel bez rodiče obchází krátký OS-level "dead zone" po
    // zavření sheetu).
    QString filePath = QFileDialog::getOpenFileName(nullptr,
        "Vybrat video — " + kSlotLabels[slot], startDir,
        "Video (*.mp4 *.mkv *.avi *.webm *.mov);;Všechny (*)");

    if (!filePath.isEmpty()) {
        m_players[static_cast<size_t>(slot)]->openVideo(filePath.toStdString());
    }
}

void VideowallPage::onRemoveSlot(int slot) {
    m_players[static_cast<size_t>(slot)]->closeVideo();
    updateSlotState(slot);
    updateDefaultFileName();
    updateOutputConflictCheck();
}

void VideowallPage::clearSlots() {
    for (int i = 0; i < 4; ++i) {
        m_players[static_cast<size_t>(i)]->closeVideo();
        updateSlotState(i);
    }
    m_outputFileNameEdit->clear();
    m_existingFileWarningLabel->setVisible(false);
    m_settingsContainer->setVisible(false);
    m_buildBtn->setEnabled(false);
    m_addToQueueBtn->setEnabled(false);
}

void VideowallPage::startGuide() {
    auto anySlotFilled = [this] {
        return std::any_of(m_players.begin(), m_players.end(),
            [](VideoPlayerWidget *p) { return p->hasVideo(); });
    };

    std::vector<GuideStep> steps;
    steps.push_back({.title = "Videowall 2×2",
        .text = "Nástroj vloží <b>1 až 4 videa</b> do čtyř pozic mřížky a složí je do jednoho "
                "<b>4K (3840×2160)</b> videa. Průvodce vás provede celým postupem — kdykoli ho můžete "
                "ukončit tlačítkem <b>Zavřít</b> nebo klávesou Esc."});
    steps.push_back({.title = "Čtyři pozice",
        .text = "Mřížka má čtyři pozice: <b>levá horní, pravá horní, levá dolní, pravá dolní</b>. Každé vložené "
                "video zabere přesně jednu čtvrtinu obrazu (4K je přesně 2×2 FullHD). Vyplnit nemusíte všechny — "
                "neobsazená pozice zůstane ve výsledku černá.",
        .target = [this] { return m_players[0]->parentWidget(); }});
    steps.push_back({.title = "Vložení videa do pozice",
        .text = "Video vložíte kliknutím na prázdnou plochu, tlačítkem <b>Vložit</b> pod náhledem, nebo "
                "přetažením souboru myší. Každý způsob otevře výběr souboru <b>jen pro tu konkrétní pozici</b>. "
                "Obsazenou pozici vyprázdníte tlačítkem <b>Odebrat</b>.",
        .target = [this] { return static_cast<QWidget *>(m_slotAddBtns[0]); }});
    steps.push_back({.title = "Vložte video",
        .text = "Vložte aspoň jedno video do některé pozice. <b>Každé video musí mít přesně rozlišení "
                "1920×1080 (FullHD)</b> — jiné appka odmítne. Nemáte-li vhodné video po ruce, "
                "můžete průvodce tlačítkem <b>Zavřít</b> ukončit.",
        .target = [this] { return m_players[0]->parentWidget(); },
        .ready = anySlotFilled,
        .waitHint = "Průvodce pokračuje sám, jakmile je obsazená aspoň jedna pozice.",
        .autoAdvance = true,
        .allowInteraction = true});
    steps.push_back({.title = "Ostatní pozice",
        .text = "Podle potřeby doplňte i zbylé pozice. Pod každým náhledem vidíte název pozice, soubor a délku "
                "videa. Mají-li obsazené pozice různou délku, appka se při spuštění zeptá, jestli výstup "
                "zkrátit na délku nejkratšího videa, nebo akci zrušit.",
        .target = [this] { return m_players[1]->parentWidget(); }});
    steps.push_back({.title = "Přehrávání náhledu",
        .text = "Tlačítky <b>Přehrát vše</b> a <b>Zastavit vše</b> si můžete hrubě zkontrolovat, co je "
                "v jednotlivých pozicích vložené — přehrají a zastaví všechny obsazené pozice najednou.",
        .target = [this] { return m_playPauseAllBtn->parentWidget(); }});
    steps.push_back({.title = "Kodek pro video",
        .text = "Způsob komprese obrazu. Doporučeno <b>H264</b> — nejširší kompatibilita se staršími a levnými "
                "zařízeními. H265 dá menší soubor při stejné kvalitě, ale ne všechny starší přehrávače ho zvládnou.",
        .target = [this] { return static_cast<QWidget *>(m_codecCombo); }});
    steps.push_back({.title = "Datový tok videa",
        .text = "Kolik dat za sekundu smí výstup zabírat (strop, ne pevný průměr). Doporučeno <b>10 Mbit/s</b> — "
                "4K obraz složený ze čtyř videí potřebuje víc než běžné FullHD; <b>6 Mbit/s</b> volte jen "
                "u jednoduššího obsahu.",
        .target = [this] { return static_cast<QWidget *>(m_bitrateCombo); }});
    steps.push_back({.title = "Kam se výsledek uloží",
        .text = "Cílová složka (Downloads, sdílená síťová složka nebo vlastní umístění, která si přidáte "
                "tlačítkem <b>Spravovat umístění…</b>). Výsledek je vždy bez slyšitelného zvuku.",
        .target = [this] { return static_cast<QWidget *>(m_outputDirCombo); }});
    steps.push_back({.title = "Existující soubor",
        .text = "Co se stane, když v cílové složce už soubor stejného jména je: <b>Přepsat</b> ho nahradí, "
                "<b>Přejmenovat</b> před název předsadí „NEW_“. Appka navíc nikdy nepřepíše žádné ze vložených "
                "zdrojových videí.",
        .target = [this] { return static_cast<QWidget *>(m_existingFileCombo); }});
    steps.push_back({.title = "Název souboru",
        .text = "Appka navrhne název sama z prvních 5 znaků názvu každé obsazené pozice (v pořadí levá horní, "
                "pravá horní, levá dolní, pravá dolní). Název můžete kdykoli ručně přepsat. "
                "<b>Reset nastavení</b> vrátí roletky na doporučené hodnoty.",
        .target = [this] { return static_cast<QWidget *>(m_outputFileNameEdit); }});
    steps.push_back({.title = "Sestavení videowallu",
        .text = "Tlačítko <b>Sestavit videowall</b> spustí skládání. Průběh jde kdykoli pozastavit nebo zrušit; "
                "po dokončení appka výsledný soubor ověří.",
        .target = [this] { return static_cast<QWidget *>(m_buildBtn); }});
    steps.push_back({.title = "Fronta úkolů",
        .text = "Chcete-li nachystat víc sestav, tlačítkem <b>Přidat</b> zařadíte aktuální sestavu do fronty "
                "(všechny pozice se vyprázdní a můžete začít další). <b>Zobrazit</b> ukáže přehled fronty "
                "a <b>Zpracovat</b> ji spustí.",
        .target = [this] { return m_addToQueueBtn->parentWidget()->parentWidget(); }});
    steps.push_back({.title = "To je vše",
        .text = "Podrobný popis všech voleb najdete v <b>Nápovědě</b>, a průvodce si můžete kdykoli pustit znovu "
                "tlačítkem <b>Průvodce</b>.",
        .target = [this] { return m_helpBtn->parentWidget(); }});

    auto *guide = new GuideOverlay(this, std::move(steps));
    guide->start();
}

void VideowallPage::onShowHelp() {
    VideowallHelpDialog dlg(this);
    dlg.exec();
}

void VideowallPage::onPlayPauseAll() {
    if (m_isPlayingAll) {
        for (auto *player : m_players) {
            if (player->hasVideo()) player->pause();
        }
        m_playPauseAllBtn->setText("▶ Přehrát vše");
        m_isPlayingAll = false;
    } else {
        for (auto *player : m_players) {
            if (player->hasVideo()) player->play();
        }
        m_playPauseAllBtn->setText("⏸ Pozastavit vše");
        m_isPlayingAll = true;
    }
}

void VideowallPage::onStopAll() {
    for (auto *player : m_players) {
        if (player->hasVideo()) {
            player->pause();
            player->seekToMs(0);
        }
    }
    m_playPauseAllBtn->setText("▶ Přehrát vše");
    m_isPlayingAll = false;
}

bool VideowallPage::buildJobFromSlots(VideowallWorker::Job &outJob) {
    QStringList lines;
    int64_t minDurationMs = -1;
    for (int i = 0; i < 4; ++i) {
        const VideoPlayerWidget *player = m_players[static_cast<size_t>(i)];
        if (!player->hasVideo()) continue;
        const VideoMetadata meta = player->metadata();
        if (minDurationMs < 0 || meta.durationMs < minDurationMs) {
            minDurationMs = meta.durationMs;
        }
        lines << QString("%1: %2 (%3)")
            .arg(kSlotLabels[i])
            .arg(QFileInfo(QString::fromStdString(meta.filePath)).fileName())
            .arg(QString::fromStdString(meta.durationString()));
    }
    if (minDurationMs < 0) {
        return false;  // žádná pozice obsazená — tlačítka by to neměla dovolit
    }

    bool mismatch = false;
    for (const auto *player : m_players) {
        if (!player->hasVideo()) continue;
        if (std::abs(player->metadata().durationMs - minDurationMs) > kDurationMismatchToleranceMs) {
            mismatch = true;
            break;
        }
    }

    int64_t targetDurationMs = minDurationMs;
    if (mismatch) {
        VideoMetadata tmp;
        tmp.durationMs = minDurationMs;
        const QString targetStr = QString::fromStdString(tmp.durationString());

        QMessageBox box(QMessageBox::Question, "Sestavit videowall",
            "Vložená videa mají různou délku:\n\n" + lines.join('\n') +
            QString("\n\nChcete výstup zkrátit na nejkratší z nich (%1) a pokračovat?")
                .arg(targetStr),
            QMessageBox::NoButton, this);
        QPushButton *shortenBtn = box.addButton(
            QString("Zkrátit na nejkratší (%1) a pokračovat").arg(targetStr), QMessageBox::AcceptRole);
        QPushButton *cancelBtn = box.addButton("Zrušit", QMessageBox::RejectRole);
        box.setDefaultButton(cancelBtn);
        box.exec();
        if (box.clickedButton() != shortenBtn) {
            return false;
        }
    }

    const QString outputDir = resolveOutputDir();
    if (outputDir.isEmpty() || !QDir(outputDir).exists()) {
        QMessageBox::warning(this, "Sestavit videowall",
            "Cílová složka není dostupná:\n" + outputDir);
        return false;
    }

    QString fileName = QFileInfo(m_outputFileNameEdit->text().trimmed()).fileName();
    if (fileName.isEmpty()) {
        QMessageBox::warning(this, "Sestavit videowall", "Zadejte název výstupního souboru.");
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
        QMessageBox::warning(this, "Sestavit videowall", resolved.message);
        return false;
    }

    VideowallSettings settings;
    settings.useH265 = m_codecCombo->currentIndex() == 1;
    settings.bitrateBps = kBitrateMbitValues[std::clamp(m_bitrateCombo->currentIndex(), 0,
        static_cast<int>(std::size(kBitrateMbitValues)) - 1)] * 1'000'000;

    for (int i = 0; i < 4; ++i) {
        const VideoPlayerWidget *player = m_players[static_cast<size_t>(i)];
        outJob.sourcePaths[static_cast<size_t>(i)] = player->hasVideo()
            ? QString::fromStdString(player->metadata().filePath) : QString();
    }
    outJob.settings = settings;
    outJob.outputPath = resolved.path;
    outJob.targetDurationMs = targetDurationMs;
    return true;
}

bool VideowallPage::hasEnoughMemoryForEncode() {
    const uint64_t availableBytes = SystemUsageMonitor::sampleAvailableSystemMemoryBytes();
    if (availableBytes == 0 || availableBytes >= kEstimatedPeakRamBytes) {
        // 0 = nezjištěno (platforma to nepodporuje) — nekontrolujeme naslepo.
        return true;
    }

    const double availableGb = availableBytes / (1024.0 * 1024.0 * 1024.0);
    QMessageBox box(QMessageBox::Warning, "Sestavit videowall",
        QString("Skládání 4K videa dočasně využívá až ~4 GB RAM. Momentálně je volných "
                "jen %1 GB — enkódování by mohlo výrazně zpomalit (systém začne "
                "odkládat paměť na disk), nebo appku shodit.\n\n"
                "Doporučujeme zavřít některé další aplikace a zkusit to znovu.")
            .arg(availableGb, 0, 'f', 1),
        QMessageBox::NoButton, this);
    QPushButton *continueBtn = box.addButton("Přesto pokračovat", QMessageBox::AcceptRole);
    QPushButton *cancelBtn = box.addButton("Zrušit", QMessageBox::RejectRole);
    box.setDefaultButton(cancelBtn);
    box.exec();
    return box.clickedButton() == continueBtn;
}

void VideowallPage::onBuildVideowall() {
    const bool anyOccupied = std::any_of(m_players.begin(), m_players.end(),
        [](const VideoPlayerWidget *p) { return p->hasVideo(); });
    if (!anyOccupied) return;

    VideowallWorker::Job job;
    if (!buildJobFromSlots(job)) {
        return;
    }
    if (!hasEnoughMemoryForEncode()) {
        return;
    }

    // Po úspěšném předání jobu se všechny sloty vyprázdní — stejný důvod
    // jako u "Spojování videí": obsazené pozice tvoří jeden spotřebovaný
    // úkol, job je od téhle chvíle na nich nezávislý (vlastní kopie cest).
    clearSlots();

    std::vector<VideowallWorker::Job> jobs;
    jobs.push_back(std::move(job));
    runEncodeSession(std::move(jobs));
}

void VideowallPage::onAddToQueue() {
    const bool anyOccupied = std::any_of(m_players.begin(), m_players.end(),
        [](const VideoPlayerWidget *p) { return p->hasVideo(); });
    if (!anyOccupied) return;

    VideowallWorker::Job job;
    if (!buildJobFromSlots(job)) {
        return;
    }

    // Kolize výstupu se zdroji i výstupy už čekajících úkolů řeší
    // OutputPathResolver uvnitř buildJobFromSlots() (dostane frontu přes
    // buildResolverRequest). Zbývá jen opačný směr: existující úkol ve
    // frontě by přepsal některý ZE ZDROJŮ toho nového.
    for (const auto &queued : m_queue) {
        for (const QString &newSrc : job.sourcePaths) {
            if (newSrc.isEmpty()) continue;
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

    int occupiedCount = 0;
    QImage thumbnail;
    for (int i = 0; i < 4; ++i) {
        if (!job.sourcePaths[static_cast<size_t>(i)].isEmpty()) {
            ++occupiedCount;
            if (thumbnail.isNull()) {
                thumbnail = m_players[static_cast<size_t>(i)]->currentFrameImage().scaled(
                    64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
        }
    }

    QueuedItem item;
    item.thumbnail = thumbnail;
    item.summary = QString("%1 video(a) → %2  —  3840×2160")
        .arg(occupiedCount)
        .arg(QFileInfo(job.outputPath).fileName());
    item.job = std::move(job);
    m_queue.push_back(std::move(item));

    clearSlots();

    updatePrimaryButtonQueueState(false);
    m_showQueueBtn->setEnabled(true);
    refreshQueueDialog();
}

void VideowallPage::onProcessQueue() {
    if (m_queue.empty()) {
        return;
    }
    // Obranná kontrola i tady, pro jistotu, kdyby se fronta mezitím změnila
    // jinak než přes UI (odebrání položek v QueueDialog) — projít všechny
    // dvojice: žádný úkol nesmí přepsat žádný ZE ZDROJŮ ani výstup jiného úkolu.
    for (size_t i = 0; i < m_queue.size(); ++i) {
        for (size_t j = 0; j < m_queue.size(); ++j) {
            if (i == j) continue;
            bool conflict = false;
            for (const QString &src : m_queue[j].job.sourcePaths) {
                if (src.isEmpty()) continue;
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

    if (!hasEnoughMemoryForEncode()) {
        return;
    }

    std::vector<VideowallWorker::Job> jobs;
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

void VideowallPage::clearQueue() {
    m_queue.clear();
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(false);
    if (m_queueDialog) {
        m_queueDialog->close();
    }
}

void VideowallPage::refreshQueueDialog() {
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

void VideowallPage::onShowQueue() {
    refreshQueueDialog();
    if (m_queueDialog) {
        m_queueDialog->show();
        m_queueDialog->raise();
    }
}

void VideowallPage::runEncodeSession(std::vector<VideowallWorker::Job> jobs) {
    // Průběh, vlákno, historie, notifikace i otevření Finderu řeší
    // sdílený EncodeSession::run() — tady zbývá jen stav tlačítek
    // stránky, ten má každá dlaždice vlastní.
    m_backBtn->setEnabled(false);
    m_buildBtn->setEnabled(false);
    m_addToQueueBtn->setEnabled(false);
    m_showQueueBtn->setEnabled(false);

    EncodeSession::run<VideowallWorker>(this, std::move(jobs), {
        "Skládám videostěnu",
        "Sestavit videowall",
        "Videowall 2×2",
        "videí",
        "Video vytvořeno: %1",
    });

    m_backBtn->setEnabled(true);
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(!m_queue.empty());
}

