#include "ImageToVideoPage.hpp"
#include "GuideOverlay.hpp"
#include "ToolbarStyle.hpp"
#include "ComboBoxStyle.hpp"
#include "OutputLocations.hpp"
#include "OutputLocationsDialog.hpp"
#include "ImageDropWidget.hpp"
#include "ImageMetadataPanel.hpp"
#include "FrameZoomDialog.hpp"
#include "ImageToVideoWorker.hpp"
#include "EncodeSessionRunner.hpp"
#include "QueueDialog.hpp"
#include "ImageToVideoHelpDialog.hpp"
#include "ScrollToTopButton.hpp"
#include "../core/ImageToVideoEncoder.hpp"
#include "../core/VideoEncoderCommon.hpp"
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
#include <QFile>
#include <QImageReader>
#include <QImage>
#include <QTransform>
#include <QSettings>
#include <QStandardPaths>
#include <QDir>
#include <QThread>
#include <QSignalBlocker>
#include <QProcess>
#include <QDesktopServices>
#include <QUrl>
#include <QListWidget>
#include <QIcon>
#include <QPixmap>
#include <QLinearGradient>
#include <QPainter>
#include <utility>
#include "DockProgress.hpp"
#include "SystemNotifier.hpp"
#include "FileHistory.hpp"
#include <memory>
#include <algorithm>
#include <cstring>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastImage/directory";

// Klíče pro zapamatování posledního nastavení roletek — a zároveň jejich
// výchozí (reset) hodnoty.
constexpr const char *kSettingsRotationKey = "imageToVideo/rotation";
constexpr const char *kSettingsResizeKey = "imageToVideo/resize";
constexpr const char *kSettingsDurationKey = "imageToVideo/duration";
constexpr const char *kSettingsOutputDirKey = "imageToVideo/outputDir";
constexpr const char *kSettingsExistingFileKey = "imageToVideo/existingFile";
constexpr const char *kSettingsCodecKey = "imageToVideo/codec";

constexpr int kDefaultRotationIndex = 0;    // Bez otočení
constexpr int kDefaultResizeIndex = 0;      // Originální
constexpr int kDefaultDurationIndex = 1;    // 10 sekund
constexpr int kDefaultExistingFileIndex = 1; // Přejmenovat (bezpečnější — nepřepíše cizí soubor)
constexpr int kDefaultCodecIndex = 0;       // H264

constexpr int kDurationValues[] = {5, 10, 20, 30, 60};

int rotationAngleForIndex(int rotationIndex) {
    switch (rotationIndex) {
        case 1: return -90;  // Doleva
        case 2: return 90;   // Doprava
        case 3: return 180;  // 180 stupňů
        default: return 0;   // Bez otočení
    }
}
}

ImageToVideoPage::ImageToVideoPage(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
    setupConnections();
}

void ImageToVideoPage::createLayout() {
    auto content = new QWidget;
    auto scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidget(content);

    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->addWidget(scrollArea);

    auto mainLayout = new QVBoxLayout(content);

    // Stejné styly tlačítek jako ComparisonPage — ať obě karty vypadají
    // jako součást jedné appky, ne dva různé kusy.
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

    // Stejný "ostrůvek" (bordovaná pilulka) jako u seskupených tlačítek
    // v ComparisonPage — i když je tu tlačítko samo, vzhled musí sedět.
    auto openGroup = makeIsland(this);
    auto openGroupLayout = islandLayout(openGroup);

    m_openImageBtn = new QPushButton("🖼️ Vložit obrázky", this);
    m_openImageBtn->setStyleSheet(groupBtnStyle);
    openGroupLayout->addWidget(m_openImageBtn);

    m_createVideoBtn = new QPushButton("🎬 Vytvořit video", this);
    m_createVideoBtn->setStyleSheet(primaryBtnStyle);
    m_createVideoBtn->setEnabled(false);  // dokud není vložen aspoň jeden obrázek

    auto primaryGroup = makeIsland(this, primaryGroupFrameStyle);
    auto primaryGroupLayout = islandLayout(primaryGroup);
    primaryGroupLayout->addWidget(m_createVideoBtn);

    // Fronta — stejná bordovaná "pilulka" jako openGroup (sjednocený
    // vzhled napříč kartami, viz VideoToH26xPage).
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
    controlsLayout->addWidget(primaryGroup, 0, Qt::AlignBottom);
    controlsLayout->addWidget(queueContainer, 0, Qt::AlignBottom);
    controlsLayout->addStretch();
    controlsLayout->addWidget(helpGroup, 0, Qt::AlignBottom);

    mainLayout->addLayout(controlsLayout);

    // Obrázek a jeho metadata vedle sebe — stejné rozložení jako dvojice
    // video přehrávačů na dlaždici A.
    auto contentLayout = new QHBoxLayout();

    m_imageDrop = new ImageDropWidget(this);
    m_imageMetadata = new ImageMetadataPanel(this);

    contentLayout->addWidget(m_imageDrop, 0, Qt::AlignTop);
    contentLayout->addWidget(m_imageMetadata, 1);

    mainLayout->addLayout(contentLayout);

    // Seznam přidaných obrázků — stejný vzor jako VideoToH26xPage::m_sourceList.
    // Klik na položku ji zobrazí v náhledu a zpřístupní JEJÍ vlastní
    // nastavení v roletkách níž.
    m_sourceListContainer = new QWidget(content);
    auto sourceListLayout = new QVBoxLayout(m_sourceListContainer);
    sourceListLayout->setContentsMargins(0, 0, 0, 0);
    sourceListLayout->addWidget(new QLabel(
        "Obrázky k převodu (klik na položku zobrazí a zpřístupní její vlastní nastavení)", this));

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

    // Nastavení převodu — platí vždy pro AKTIVNÍ (vybraný) obrázek ze
    // seznamu výš, ne globálně pro všechny vložené obrázky. Celá sekce
    // je schovaná v m_settingsContainer, dokud není vložen aspoň jeden.
    m_settingsContainer = new QWidget(content);
    auto settingsContainerLayout = new QVBoxLayout(m_settingsContainer);
    settingsContainerLayout->setContentsMargins(0, 0, 0, 0);

    auto settingsGrid = new QGridLayout();
    settingsGrid->setHorizontalSpacing(12);
    settingsGrid->setVerticalSpacing(10);

    // Dost široké na nejdelší očekávaný text (Originální (9999×9999 px)),
    // ať se položka po doplnění rozlišení neořezává.
    constexpr int kComboMinWidth = 190;

    m_rotationCombo = new QComboBox(this);
    m_rotationCombo->addItems({"Bez otočení", "Doleva", "Doprava", "180 stupňů"});
    applyComboDefaultHighlight(m_rotationCombo, kDefaultRotationIndex);
    m_rotationCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_rotationCombo, 0, 0);
    settingsGrid->addWidget(new QLabel("Otočení obrázku do videa", this), 0, 1);

    m_resizeCombo = new QComboBox(this);
    m_resizeCombo->addItems({"Originální", "FullHD", "4K", "1280×1024", "1920×870"});
    applyComboDefaultHighlight(m_resizeCombo, kDefaultResizeIndex);
    m_resizeCombo->setMinimumWidth(kComboMinWidth);
    m_resizeCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    settingsGrid->addWidget(m_resizeCombo, 1, 0);
    settingsGrid->addWidget(new QLabel("Změna rozlišení", this), 1, 1);

    m_durationCombo = new QComboBox(this);
    m_durationCombo->addItems({"5 sekund", "10 sekund", "20 sekund", "30 sekund", "60 sekund"});
    applyComboDefaultHighlight(m_durationCombo, kDefaultDurationIndex);
    m_durationCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_durationCombo, 2, 0);
    settingsGrid->addWidget(new QLabel("Délka videa", this), 2, 1);

    m_outputDirCombo = new QComboBox(this);
    m_outputDirCombo->setMinimumWidth(kComboMinWidth);
    OutputLocations::installLocationComboHighlighting(m_outputDirCombo);
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    settingsGrid->addWidget(m_outputDirCombo, 3, 0);
    settingsGrid->addWidget(new QLabel("Kam se uloží videosoubor", this), 3, 1);
    m_manageLocationsBtn = new QPushButton("⚙ Spravovat umístění…", this);
    m_manageLocationsBtn->setStyleSheet(compactBtnStyle);
    settingsGrid->addWidget(m_manageLocationsBtn, 3, 2);

    m_existingFileCombo = new QComboBox(this);
    m_existingFileCombo->addItems({"Přepsat", "Přejmenovat"});
    applyComboDefaultHighlight(m_existingFileCombo, kDefaultExistingFileIndex);
    m_existingFileCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_existingFileCombo, 4, 0);
    settingsGrid->addWidget(new QLabel("Postup v případě existujícího názvu videosouboru", this), 4, 1);

    m_codecCombo = new QComboBox(this);
    m_codecCombo->addItems({"H264", "H265"});
    applyComboDefaultHighlight(m_codecCombo, kDefaultCodecIndex);
    m_codecCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_codecCombo, 5, 0);
    settingsGrid->addWidget(new QLabel("Kodek pro video", this), 5, 1);

    settingsGrid->setColumnStretch(1, 1);  // popisky mají zbylý prostor, roletky ne
    settingsContainerLayout->addLayout(settingsGrid);

    // Reset — stejný "ostrůvek" (bordovaná pilulka) jako Vložit obrázek.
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
    m_settingsContainer->setVisible(false);  // dokud není obrázek načtený

    auto filler = new QWidget(content);
    mainLayout->addWidget(filler, 1);

    new ScrollToTopButton(this, scrollArea);
}

void ImageToVideoPage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, &ImageToVideoPage::backRequested);
    connect(m_openImageBtn, &QPushButton::clicked, this, &ImageToVideoPage::onAddImages);
    connect(m_helpBtn, &QPushButton::clicked, this, &ImageToVideoPage::onShowHelp);
    connect(m_guideBtn, &QPushButton::clicked, this, &ImageToVideoPage::startGuide);
    connect(m_removeSourceBtn, &QPushButton::clicked, this, &ImageToVideoPage::onRemoveSelectedSource);
    connect(m_sourceList, &QListWidget::itemClicked, this, &ImageToVideoPage::onSourceRowClicked);

    // Klik na prázdnou plochu otevře stejný dialog jako tlačítko nahoře,
    // klik na načtený obrázek ho zvětší.
    connect(m_imageDrop, &ImageDropWidget::clicked, this, [this] {
        if (!m_imageDrop->hasImage()) {
            onAddImages();
            return;
        }
        auto dlg = new FrameZoomDialog(m_imageDrop->currentImage(), "Zoom — Obrázek", this);
        dlg->exec();
        delete dlg;
    });
    connect(m_imageDrop, &ImageDropWidget::multipleFilesDropped, this,
        [this](const QStringList &remainingPaths) {
            addSourcePaths(remainingPaths);
        });
    connect(m_imageDrop, &ImageDropWidget::errorOccurred, this, [this](const QString &e) {
        QMessageBox::warning(this, "Chyba — obrázek", e);
    });
    connect(m_imageDrop, &ImageDropWidget::imageOpening, this, [this] {
        m_imageMetadata->clear();
    });
    connect(m_imageDrop, &ImageDropWidget::imageOpened, this, [this] {
        const QString path = m_imageDrop->currentFilePath();
        const bool alreadyPresent = std::any_of(m_sources.begin(), m_sources.end(),
            [&](const ImageSource &s) { return OutputPathResolver::samePath(s.path, path); });

        if (!alreadyPresent) {
            ImageSource src;
            src.path = path;
            const QSize size = m_imageDrop->currentImage().size();
            src.width = size.width();
            src.height = size.height();
            src.thumbnail = m_imageDrop->currentImage().scaled(
                64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            applyDefaultsToSource(src);
            m_sources.push_back(std::move(src));
            refreshSourceList();
            m_sourceListContainer->setVisible(true);
            m_settingsContainer->setVisible(true);

            // Nově přidaný obrázek se rovnou stane aktivním, ať ho uživatel
            // hned vidí/edituje v roletkách. Obrázek je už načtený v
            // m_imageDrop (openImage právě dokončil), takže stačí jen
            // synchronizovat UI, ne volat openImage() znovu.
            m_activeIndex = static_cast<int>(m_sources.size()) - 1;
            syncUiFromActiveSource();
            QSettings().setValue(kSettingsLastDirectoryKey, QFileInfo(path).absolutePath());
        }
        // alreadyPresent == true: switchActiveSource() právě zavolala
        // openImage() pro tenhle už existující zdroj — pokračuje po
        // návratu odsud, není tu co dalšího dělat.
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
    connect(m_durationCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].durationIndex = index;
            saveComboSetting(kSettingsDurationKey, index);
        });
    connect(m_outputDirCombo, &QComboBox::currentIndexChanged, this,
        [this](int) {
            const QString id = m_outputDirCombo->currentData().toString();
            if (m_activeIndex >= 0) m_sources[static_cast<size_t>(m_activeIndex)].outputDirId = id;
            QSettings().setValue(kSettingsOutputDirKey, id);
            updateOutputConflictCheck();
        });
    connect(m_manageLocationsBtn, &QPushButton::clicked, this, &ImageToVideoPage::onManageOutputLocations);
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

    connect(m_resetSettingsBtn, &QPushButton::clicked, this, &ImageToVideoPage::onResetSettings);
    connect(m_createVideoBtn, &QPushButton::clicked, this, &ImageToVideoPage::onPrimaryAction);
    connect(m_addToQueueBtn, &QPushButton::clicked, this, &ImageToVideoPage::onAddToQueue);
    connect(m_showQueueBtn, &QPushButton::clicked, this, &ImageToVideoPage::onShowQueue);
}

void ImageToVideoPage::saveComboSetting(const QString &key, int index) {
    QSettings().setValue(key, index);
}

void ImageToVideoPage::applyDefaultsToSource(ImageSource &src) {
    src.rotationIndex = clampedComboSetting(m_rotationCombo, kSettingsRotationKey, kDefaultRotationIndex);
    src.resizeIndex = clampedComboSetting(m_resizeCombo, kSettingsResizeKey, kDefaultResizeIndex);
    src.durationIndex = clampedComboSetting(m_durationCombo, kSettingsDurationKey, kDefaultDurationIndex);
    src.outputDirId = OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId);
    src.existingFileIndex = clampedComboSetting(
        m_existingFileCombo, kSettingsExistingFileKey, kDefaultExistingFileIndex);
    src.codecIndex = clampedComboSetting(m_codecCombo, kSettingsCodecKey, kDefaultCodecIndex);
    src.outputFileName = QFileInfo(src.path).completeBaseName() + ".mp4";
}

void ImageToVideoPage::switchActiveSource(int newIndex) {
    if (newIndex < 0 || static_cast<size_t>(newIndex) >= m_sources.size()) {
        m_activeIndex = -1;
        return;
    }
    m_activeIndex = newIndex;
    // Synchronní — imageOpened se vypálí hned, uvidí alreadyPresent==true
    // (zdroj už v m_sources je) a nic dalšího neudělá; syncUiFromActiveSource
    // se zavolá až tady, po návratu.
    m_imageDrop->openImage(m_sources[static_cast<size_t>(newIndex)].path.toStdString());
    syncUiFromActiveSource();
}

void ImageToVideoPage::syncUiFromActiveSource() {
    if (m_activeIndex < 0) {
        return;
    }
    const ImageSource &src = m_sources[static_cast<size_t>(m_activeIndex)];

    { const QSignalBlocker b(m_rotationCombo); m_rotationCombo->setCurrentIndex(src.rotationIndex); }
    { const QSignalBlocker b(m_resizeCombo); m_resizeCombo->setCurrentIndex(src.resizeIndex); }
    { const QSignalBlocker b(m_durationCombo); m_durationCombo->setCurrentIndex(src.durationIndex); }
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, src.outputDirId);
    { const QSignalBlocker b(m_existingFileCombo); m_existingFileCombo->setCurrentIndex(src.existingFileIndex); }
    { const QSignalBlocker b(m_codecCombo); m_codecCombo->setCurrentIndex(src.codecIndex); }
    refreshComboDefaultHighlight(m_rotationCombo, kDefaultRotationIndex);
    refreshComboDefaultHighlight(m_resizeCombo, kDefaultResizeIndex);
    refreshComboDefaultHighlight(m_durationCombo, kDefaultDurationIndex);
    refreshComboDefaultHighlight(m_existingFileCombo, kDefaultExistingFileIndex);
    refreshComboDefaultHighlight(m_codecCombo, kDefaultCodecIndex);
    { const QSignalBlocker b(m_outputFileNameEdit); m_outputFileNameEdit->setText(src.outputFileName); }

    // openImage() resetuje náhledové otočení na 0 — applyRotationPreview()
    // ho níž znovu nastaví podle m_rotationCombo (už nastaveného výš na
    // src.rotationIndex).
    applyRotationPreview();
    updateOutputConflictCheck();
}

void ImageToVideoPage::onResetSettings() {
    if (m_activeIndex < 0) {
        return;
    }
    ImageSource &src = m_sources[static_cast<size_t>(m_activeIndex)];
    src.rotationIndex = kDefaultRotationIndex;
    src.resizeIndex = kDefaultResizeIndex;
    src.durationIndex = kDefaultDurationIndex;
    src.outputDirId = OutputLocations::kDownloadsId;
    src.existingFileIndex = kDefaultExistingFileIndex;
    src.codecIndex = kDefaultCodecIndex;
    src.outputFileName = QFileInfo(src.path).completeBaseName() + ".mp4";

    saveComboSetting(kSettingsRotationKey, kDefaultRotationIndex);
    saveComboSetting(kSettingsResizeKey, kDefaultResizeIndex);
    saveComboSetting(kSettingsDurationKey, kDefaultDurationIndex);
    QSettings().setValue(kSettingsOutputDirKey, QString(OutputLocations::kDownloadsId));
    saveComboSetting(kSettingsExistingFileKey, kDefaultExistingFileIndex);
    saveComboSetting(kSettingsCodecKey, kDefaultCodecIndex);

    syncUiFromActiveSource();
}

void ImageToVideoPage::onManageOutputLocations() {
    const QString currentId = m_outputDirCombo->currentData().toString();
    OutputLocationsDialog dialog(this);
    dialog.exec();
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, currentId);
}

void ImageToVideoPage::applyRotationPreview() {
    if (!m_imageDrop->hasImage()) {
        return;
    }
    // Widget si otočení nese jako vlastní nezávislý stav (na rozdíl od
    // VideoPlayerWidget u ostatních nástrojů) — musí se nastavit TADY, ne
    // jen v syncUiFromActiveSource() (při přepnutí zdroje), jinak
    // currentImage() níž vrátí obraz podle STARÉHO otočení, když uživatel
    // změní roletku otočení u právě aktivního obrázku, aniž by přepnul
    // zdroj. Skutečné kódování (buildJobsFromSources) na tomhle widgetu
    // nezávisí, čte rotationIndex přímo ze zdroje — bug se týkal jen
    // náhledu a z něj odvozených popisků v roletce rozlišení.
    m_imageDrop->setRotationDegrees(rotationAngleForIndex(m_rotationCombo->currentIndex()));
    // currentImage() vrací obraz VČETNĚ náhledového otočení — rozlišení
    // a poměr stran v metadata panelu se tak automaticky přepočítají podle
    // otočených rozměrů.
    const QImage rotated = m_imageDrop->currentImage();
    m_imageMetadata->setImage(rotated, m_imageDrop->currentFilePath());
    updateResizeComboLabels(rotated.width(), rotated.height());
}

void ImageToVideoPage::updateResizeComboLabels(int sourceW, int sourceH) {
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

void ImageToVideoPage::computeTargetSize(int resizeIndex, int sourceW, int sourceH,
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

std::vector<OutputPathResolver::Result> ImageToVideoPage::resolveAllOutputs() const {
    std::vector<OutputPathResolver::Result> results;
    results.reserve(m_sources.size());

    // sourcePath/protectedSources zůstávají prázdné — zdrojem je obrázek,
    // který appka do paměti (RGBA) přečte znovu z disku až při sestavení
    // úkolu, ne za běhu kódování, takže výstup zdrojový soubor přepsat
    // nemůže. Kolize výstupů mezi úkoly ve frontě i v rámci téhle dávky
    // ale hrozí stejně jako u videa.
    QStringList reservedOutputs;
    for (const auto &queued : m_queue) {
        reservedOutputs << queued.job.outputPath;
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
        request.reservedOutputs = reservedOutputs;

        const auto result = OutputPathResolver::resolve(request);
        reservedOutputs << result.path;  // ať se v rámci téhle dávky navzájem nekolidují
        results.push_back(result);
    }
    return results;
}

void ImageToVideoPage::updatePrimaryButtonQueueState(bool readyWithoutQueue) {
    updatePrimaryButtonForQueue(m_createVideoBtn, !m_queue.empty(), "🎬 Vytvořit video", readyWithoutQueue);
}

void ImageToVideoPage::onPrimaryAction() {
    if (!m_queue.empty()) {
        onProcessQueue();
    } else {
        onCreateVideo();
    }
}

void ImageToVideoPage::updateOutputConflictCheck() {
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
            QString("%1 (a případně další obrázky mají podobnou kolizi)").arg(firstBlockingMessage));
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

void ImageToVideoPage::addSourcePaths(const QStringList &paths) {
    QStringList unreadable;
    bool added = false;

    for (const QString &path : paths) {
        if (path.isEmpty()) {
            continue;
        }
        const bool alreadyPresent = std::any_of(m_sources.begin(), m_sources.end(),
            [&](const ImageSource &s) { return OutputPathResolver::samePath(s.path, path); });
        if (alreadyPresent) {
            continue;
        }

        // Rozměry i náhled přes QImageReader — bez plného dekódování (stejný
        // vzor jako ImageResizePage::addSourcePaths), bez EXIF auto-rotace
        // (stejně jako ImageDropWidget).
        QImageReader sizeReader(path);
        sizeReader.setAutoTransform(false);
        const QSize size = sizeReader.size();
        if (!size.isValid() || size.isEmpty()) {
            unreadable << QFileInfo(path).fileName();
            continue;
        }

        QImageReader thumbReader(path);
        thumbReader.setAutoTransform(false);
        thumbReader.setScaledSize(size.scaled(64, 64, Qt::KeepAspectRatio));
        const QImage thumbnail = thumbReader.read();
        if (thumbnail.isNull()) {
            unreadable << QFileInfo(path).fileName();
            continue;
        }

        ImageSource src;
        src.path = path;
        src.width = size.width();
        src.height = size.height();
        src.thumbnail = thumbnail;
        applyDefaultsToSource(src);
        m_sources.push_back(std::move(src));
        added = true;

        QSettings().setValue(kSettingsLastDirectoryKey, QFileInfo(path).absolutePath());
    }

    if (added) {
        refreshSourceList();
        m_sourceListContainer->setVisible(true);
        m_settingsContainer->setVisible(true);
        updateOutputConflictCheck();
    }

    // Souhrnně, ne modální okno na každý nečitelný soubor zvlášť.
    if (!unreadable.isEmpty()) {
        QMessageBox::warning(this, "Přidat obrázky",
            QString("Tyto soubory se nepodařilo načíst jako obrázek (%1):\n%2")
                .arg(unreadable.size())
                .arg(unreadable.join('\n')));
    }
}

void ImageToVideoPage::onAddImages() {
    // Filtr sestavený ze stejného seznamu formátů, které umí přečíst Qt
    // (viz ImageDropWidget::isImageFile) — dialog i drag&drop tak vždycky
    // přijímají přesně tytéž formáty.
    QStringList patterns;
    for (const QByteArray &format : QImageReader::supportedImageFormats()) {
        patterns << "*." + QString::fromUtf8(format);
    }
    const QString filter = QString("Obrázek (%1);;Všechny (*)").arg(patterns.join(' '));
    const QString startDir = QSettings().value(kSettingsLastDirectoryKey).toString();

    QStringList filePaths = QFileDialog::getOpenFileNames(this, "Přidat obrázky", startDir, filter);

    if (filePaths.isEmpty()) {
        return;
    }
    addSourcePaths(filePaths);
    // Aktivovat první z právě vybraných (i kdyby byl už dřív přidaný) —
    // uživatel ho rovnou vidí/edituje.
    for (size_t i = 0; i < m_sources.size(); ++i) {
        if (OutputPathResolver::samePath(m_sources[i].path, filePaths.first())) {
            switchActiveSource(static_cast<int>(i));
            break;
        }
    }
}

void ImageToVideoPage::startGuide() {
    // Ukázkový obrázek pro uživatele, který zrovna žádný nemá po ruce — vygeneruje se
    // v dočasné složce (žádný soubor navíc v instalaci).
    auto addSampleImage = [this] {
        QImage image(1600, 1200, QImage::Format_RGB32);
        QPainter painter(&image);
        QLinearGradient gradient(0, 0, 1600, 1200);
        gradient.setColorAt(0.0, QColor("#2f78d6"));
        gradient.setColorAt(1.0, QColor("#e2793d"));
        painter.fillRect(image.rect(), gradient);
        painter.setPen(Qt::white);
        QFont font = painter.font();
        font.setPixelSize(120);
        font.setBold(true);
        painter.setFont(font);
        painter.drawText(image.rect(), Qt::AlignCenter, "Ukázkový obrázek\n1600×1200");
        painter.end();
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/BTMVideotoolboxGuide";
        QDir().mkpath(dir);
        const QString path = dir + "/ukazkovy_obrazek.png";
        if (image.save(path)) {
            m_guideSamplePath = path;
            addSourcePaths({path});
            m_imageDrop->openImage(path.toStdString());
        }
    };

    std::vector<GuideStep> steps;
    steps.push_back({.title = "Obrázek na video",
        .text = "Nástroj z <b>jednoho statického obrázku vyrobí MP4 video</b> zadané délky (obrázek se po celou "
                "dobu jen opakuje) — typicky pro přehrávače, které umí přehrávat jen video. "
                "Průvodce vás provede celým postupem — kdykoli ho můžete ukončit tlačítkem <b>Zavřít</b> "
                "nebo klávesou Esc."});
    steps.push_back({.title = "Vložení obrázků",
        .text = "Obrázky vložíte tlačítkem <b>Vložit obrázky</b> (jde vybrat víc souborů najednou) "
                "nebo je přetáhnete myší do plochy náhledu.",
        .target = [this] { return static_cast<QWidget *>(m_openImageBtn); }});
    steps.push_back({.title = "Vložte obrázek",
        .text = "Vložte do plochy náhledu aspoň jeden obrázek — kliknutím do plochy, přetažením souboru, "
                "nebo tlačítkem níže, které vloží ukázkový obrázek.",
        .target = [this] { return static_cast<QWidget *>(m_imageDrop); },
        .ready = [this] { return !m_sources.empty(); },
        .waitHint = "Průvodce pokračuje sám, jakmile je v seznamu aspoň jeden obrázek.",
        .autoAdvance = true,
        .allowInteraction = true,
        .actionLabel = "Vložit ukázkový obrázek",
        .action = addSampleImage});
    steps.push_back({.title = "Seznam obrázků",
        .text = "Tady jsou všechny vložené obrázky. <b>Kliknutím na položku</b> se obrázek zobrazí v náhledu "
                "a zpřístupní se <b>jeho vlastní nastavení</b> — každý obrázek si tak může nést jinou délku "
                "i kodek. Tlačítkem <b>Odebrat vybrané</b> obrázek ze seznamu vyřadíte.",
        .target = [this] { return static_cast<QWidget *>(m_sourceListContainer); }});
    steps.push_back({.title = "Otočení obrázku",
        .text = "Obrázek se může do videa otočit <b>doleva</b>, <b>doprava</b> (o 90°) nebo "
                "<b>o 180 stupňů</b>. Otočí se náhled i výsledné video, původní soubor ani jeho EXIF "
                "se nemění.",
        .target = [this] { return static_cast<QWidget *>(m_rotationCombo); }});
    steps.push_back({.title = "Změna rozlišení",
        .text = "<b>Originální</b> nechá rozlišení beze změny, jinak vybíráte z <b>FullHD</b>, <b>4K</b>, "
                "<b>1280×1024</b> a <b>1920×870</b>. Obrázek se do zvoleného rámečku vejde se zachováním "
                "poměru stran (nikdy se neroztáhne ani neořízne), u obrázku na výšku se rámeček prohodí. "
                "Roletka ukazuje skutečný výsledný rozměr; pokud by se obrázek musel zvětšit, appka upozorní.",
        .target = [this] { return static_cast<QWidget *>(m_resizeCombo); }});
    steps.push_back({.title = "Délka videa",
        .text = "Jak dlouho video bude trvat — <b>5 až 60 sekund</b>. Obraz se po celou dobu nemění.",
        .target = [this] { return static_cast<QWidget *>(m_durationCombo); }});
    steps.push_back({.title = "Kam se video uloží",
        .text = "Cílová složka (Downloads, nebo vlastní umístění, například síťová složka, která si "
                "přidáte tlačítkem <b>Spravovat umístění…</b>).",
        .target = [this] { return static_cast<QWidget *>(m_outputDirCombo); }});
    steps.push_back({.title = "Existující soubor",
        .text = "Co se stane, když v cílové složce už soubor stejného jména je: <b>Přepsat</b> ho nahradí "
                "(objeví se červené upozornění), <b>Přejmenovat</b> přidá k novému souboru předponu <b>NEW_</b> "
                "a nic nepřepíše.",
        .target = [this] { return static_cast<QWidget *>(m_existingFileCombo); }});
    steps.push_back({.title = "Kodek",
        .text = "<b>H264</b> je výchozí a nejkompatibilnější se starými i levnými přehrávači. <b>H265</b> "
                "(HEVC) dá při podobné kvalitě menší soubor a hodí se pro modernější přehrávače.",
        .target = [this] { return static_cast<QWidget *>(m_codecCombo); }});
    steps.push_back({.title = "Název souboru a reset",
        .text = "<b>Název souboru</b> je přednastavený podle jména obrázku; příponu <b>.mp4</b> appka doplní "
                "sama. Tlačítko <b>Reset nastavení</b> vrátí všechny roletky na výchozí hodnoty.",
        .target = [this] { return static_cast<QWidget *>(m_outputFileNameEdit); }});
    steps.push_back({.title = "Vytvoření videa",
        .text = "Tlačítko <b>Vytvořit video</b> zpracuje všechny vložené obrázky najednou, každý s jeho vlastním "
                "nastavením. Kódování běží na pozadí, můžete ho pozastavit nebo zrušit. "
                "Ukázkový obrázek se po skončení průvodce ze seznamu sám odebere.",
        .target = [this] { return static_cast<QWidget *>(m_createVideoBtn); }});
    steps.push_back({.title = "Fronta úkolů",
        .text = "Chcete-li postupně nachystat víc dávek, tlačítkem <b>Přidat</b> zařadíte všechny vložené "
                "obrázky do fronty a můžete rovnou vkládat další. <b>Zobrazit</b> ukáže přehled fronty "
                "a hlavní tlačítko se pak změní na <b>Zpracovat úkoly ve frontě</b>.",
        .target = [this] { return m_addToQueueBtn->parentWidget()->parentWidget(); }});
    steps.push_back({.title = "To je vše",
        .text = "Podrobný popis všech voleb najdete v <b>Nápovědě</b>, a průvodce si můžete kdykoli pustit znovu "
                "tlačítkem <b>Průvodce</b>.",
        .target = [this] { return m_helpBtn->parentWidget(); }});

    // Po skončení průvodce zmizí ukázkový obrázek ze seznamu (jen pomůcka, ne uživatelova data).
    auto removeSample = [this] {
        if (m_guideSamplePath.isEmpty()) return;
        const QString sample = std::exchange(m_guideSamplePath, QString());
        const auto it = std::find_if(m_sources.begin(), m_sources.end(),
            [&](const ImageSource &s) { return OutputPathResolver::samePath(s.path, sample); });
        if (it == m_sources.end()) return;
        const int row = static_cast<int>(it - m_sources.begin());
        m_sources.erase(it);
        if (m_sources.empty()) {
            clearSources();
        } else {
            refreshSourceList();
            switchActiveSource(std::min(row, static_cast<int>(m_sources.size()) - 1));
        }
        QFile::remove(sample);
    };
    auto *guide = new GuideOverlay(this, std::move(steps), removeSample);
    guide->start();
}

void ImageToVideoPage::onShowHelp() {
    ImageToVideoHelpDialog dlg(this);
    dlg.exec();
}

void ImageToVideoPage::refreshSourceList() {
    m_sourceList->clear();
    for (const auto &src : m_sources) {
        const QString summary = QString("%1  —  %2×%3")
            .arg(QFileInfo(src.path).fileName())
            .arg(src.width).arg(src.height);
        auto item = new QListWidgetItem(QIcon(QPixmap::fromImage(src.thumbnail)), summary);
        m_sourceList->addItem(item);
    }

    if (m_sourceList->count() > 0) {
        const int rowHeight = m_sourceList->sizeHintForRow(0);
        const int frame = 2 * m_sourceList->frameWidth();
        m_sourceList->setFixedHeight(rowHeight * m_sourceList->count() + frame + 4);
    }
}

void ImageToVideoPage::onSourceRowClicked(QListWidgetItem *item) {
    const int row = m_sourceList->row(item);
    if (row < 0 || static_cast<size_t>(row) >= m_sources.size()) {
        return;
    }
    switchActiveSource(row);
}

void ImageToVideoPage::onRemoveSelectedSource() {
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
}

void ImageToVideoPage::clearSources() {
    m_sources.clear();
    m_activeIndex = -1;
    m_sourceList->clear();
    m_sourceListContainer->setVisible(false);
    m_settingsContainer->setVisible(false);
    m_imageDrop->clearImage();
    m_imageMetadata->clear();
    m_existingFileWarningLabel->setVisible(false);
    updatePrimaryButtonQueueState(false);  // s neprázdnou frontou zůstává aktivní
    m_addToQueueBtn->setEnabled(false);
}

bool ImageToVideoPage::buildJobsFromSources(std::vector<ImageToVideoWorker::Job> &outJobs, bool warnOnUpscale) {
    outJobs.clear();
    if (m_sources.empty()) {
        return false;
    }

    for (const auto &src : m_sources) {
        const QString dir = OutputLocations::pathForId(src.outputDirId);
        if (dir.isEmpty() || !QDir(dir).exists()) {
            QMessageBox::warning(this, "Vytvořit video",
                "Cílová složka není dostupná:\n" + dir);
            return false;
        }
    }

    if (warnOnUpscale) {
        bool anyUpscale = false;
        for (const auto &src : m_sources) {
            const bool swapDims = (src.rotationIndex == 1 || src.rotationIndex == 2);
            const int rotatedW = swapDims ? src.height : src.width;
            const int rotatedH = swapDims ? src.width : src.height;
            int targetW = 0, targetH = 0;
            computeTargetSize(src.resizeIndex, rotatedW, rotatedH, targetW, targetH);
            if (targetW > rotatedW || targetH > rotatedH) {
                anyUpscale = true;
                break;
            }
        }
        if (anyUpscale) {
            const auto answer = QMessageBox::warning(this, "Vytvořit video",
                "Zvolené rozlišení je u některých obrázků větší než jejich "
                "zdrojové rozlišení — video bude zvětšené a může být "
                "rozmazané.\n\nChcete přesto pokračovat?",
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (answer != QMessageBox::Yes) {
                return false;
            }
        }
    }

    const auto results = resolveAllOutputs();
    for (const auto &result : results) {
        if (result.isBlocking()) {
            QMessageBox::warning(this, "Vytvořit video", result.message);
            return false;
        }
    }

    outJobs.reserve(m_sources.size());
    for (size_t i = 0; i < m_sources.size(); ++i) {
        const ImageSource &src = m_sources[i];

        // Znovu načíst obrázek z disku (appka mezi zdroji nedrží plné
        // QImage v paměti, jen cestu+náhled — viz komentář u m_sources).
        QImageReader reader(src.path);
        reader.setAutoTransform(false);
        QImage source = reader.read();
        if (source.isNull()) {
            QMessageBox::warning(this, "Vytvořit video",
                "Obrázek se nepodařilo znovu načíst:\n" + src.path);
            outJobs.clear();
            return false;
        }
        const int angle = rotationAngleForIndex(src.rotationIndex);
        if (angle != 0) {
            QTransform t;
            t.rotate(angle);
            source = source.transformed(t, Qt::SmoothTransformation);
        }

        int targetW = 0, targetH = 0;
        computeTargetSize(src.resizeIndex, source.width(), source.height(), targetW, targetH);

        const QImage rgba = source.convertToFormat(QImage::Format_RGBA8888);
        FrameConverter::RgbaImage image;
        image.width = rgba.width();
        image.height = rgba.height();
        image.pixels.resize(static_cast<size_t>(image.width) * image.height * 4);
        for (int y = 0; y < image.height; ++y) {
            std::memcpy(image.pixels.data() + static_cast<size_t>(y) * image.width * 4,
                       rgba.constScanLine(y), static_cast<size_t>(image.width) * 4);
        }

        ImageToVideoSettings settings;
        settings.targetWidth = targetW;
        settings.targetHeight = targetH;
        settings.durationSeconds = kDurationValues[std::clamp(src.durationIndex, 0,
            static_cast<int>(std::size(kDurationValues)) - 1)];
        settings.useH265 = src.codecIndex == 1;

        ImageToVideoWorker::Job job;
        job.image = std::move(image);
        job.settings = settings;
        job.outputPath = results[i].path;
        outJobs.push_back(std::move(job));
    }
    return true;
}

void ImageToVideoPage::onCreateVideo() {
    std::vector<ImageToVideoWorker::Job> jobs;
    if (!buildJobsFromSources(jobs, /*warnOnUpscale=*/true)) {
        return;
    }
    clearSources();
    runEncodeSession(std::move(jobs));
}

void ImageToVideoPage::onAddToQueue() {
    std::vector<ImageToVideoWorker::Job> jobs;
    if (!buildJobsFromSources(jobs, /*warnOnUpscale=*/true)) {
        return;
    }

    for (size_t i = 0; i < jobs.size() && i < m_sources.size(); ++i) {
        QueuedItem item;
        item.thumbnail = m_sources[i].thumbnail;
        item.summary = QString("%1  —  %2×%3, %4 s")
            .arg(QFileInfo(jobs[i].outputPath).fileName())
            .arg(jobs[i].settings.targetWidth > 0 ? jobs[i].settings.targetWidth : jobs[i].image.width)
            .arg(jobs[i].settings.targetHeight > 0 ? jobs[i].settings.targetHeight : jobs[i].image.height)
            .arg(jobs[i].settings.durationSeconds);
        item.job = std::move(jobs[i]);
        m_queue.push_back(std::move(item));
    }

    clearSources();
    updatePrimaryButtonQueueState(false);
    m_showQueueBtn->setEnabled(true);
    refreshQueueDialog();
}

void ImageToVideoPage::onProcessQueue() {
    if (m_queue.empty()) {
        return;
    }

    // Obranná kontrola, kdyby se fronta změnila jinak než přes UI (odebrání
    // položek v QueueDialog) — dva úkoly mířící na stejný soubor by po sobě
    // zanechaly jen polovinu práce.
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

    std::vector<ImageToVideoWorker::Job> jobs;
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

void ImageToVideoPage::clearQueue() {
    m_queue.clear();
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(false);
    if (m_queueDialog) {
        m_queueDialog->close();
    }
}

void ImageToVideoPage::refreshQueueDialog() {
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

void ImageToVideoPage::onShowQueue() {
    refreshQueueDialog();
    if (m_queueDialog) {
        m_queueDialog->show();
        m_queueDialog->raise();
    }
}

QString ImageToVideoPage::resolveOutputDir() const {
    return OutputLocations::pathForId(m_outputDirCombo->currentData().toString());
}

void ImageToVideoPage::runEncodeSession(std::vector<ImageToVideoWorker::Job> jobs) {
    // Průběh, vlákno, historie, notifikace i otevření Finderu řeší
    // sdílený EncodeSession::run() — tady zbývá jen stav tlačítek
    // stránky, ten má každá dlaždice vlastní.
    m_backBtn->setEnabled(false);
    m_createVideoBtn->setEnabled(false);
    m_addToQueueBtn->setEnabled(false);
    m_showQueueBtn->setEnabled(false);

    EncodeSession::run<ImageToVideoWorker>(this, std::move(jobs), {
        "Vytvářím video",
        "Vytvořit video",
        "Obrázek na video",
        "videí",
        "Video vytvořeno: %1",
    });

    m_backBtn->setEnabled(true);
    m_createVideoBtn->setEnabled(!m_sources.empty() && !m_hasBlockingConflict);
    m_addToQueueBtn->setEnabled(!m_sources.empty() && !m_hasBlockingConflict);
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(!m_queue.empty());
}
