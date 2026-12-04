#include "ImageResizePage.hpp"
#include "GuideOverlay.hpp"
#include <QSpinBox>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QDialog>
#include <QFile>
#include <QLinearGradient>
#include <utility>
#include <QPainter>
#include <QStandardPaths>
#include "ToolbarStyle.hpp"
#include "ComboBoxStyle.hpp"
#include "OutputLocations.hpp"
#include "OutputLocationsDialog.hpp"
#include "ImageDropWidget.hpp"
#include "ImageMetadataPanel.hpp"
#include "FrameZoomDialog.hpp"
#include "ImageResizeWorker.hpp"
#include "EncodeSessionRunner.hpp"
#include "QueueDialog.hpp"
#include "ImageResizeHelpDialog.hpp"
#include "ScrollToTopButton.hpp"
#include "../core/ImageResizeEncoder.hpp"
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
#include <QImageReader>
#include "DockProgress.hpp"
#include "SystemNotifier.hpp"
#include "FileHistory.hpp"
#include <memory>
#include <algorithm>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastImage/directory";

constexpr const char *kSettingsSizeKey = "imageResize/size";
constexpr const char *kSettingsRotationKey = "imageResize/rotation";
constexpr const char *kSettingsScopeKey = "imageResize/scope";
constexpr const char *kSettingsCustomWidthKey = "imageResize/customWidth";
constexpr const char *kSettingsCustomHeightKey = "imageResize/customHeight";
constexpr const char *kSettingsOutputDirKey = "imageResize/outputDir";
constexpr const char *kSettingsExistingFileKey = "imageResize/existingFile";

constexpr int kDefaultRotationIndex = 0;     // Bez otočení
constexpr int kDefaultScopeIndex = 0;        // Nastavení platí pro všechny
constexpr int kCustomSizeIndex = 4;          // poslední položka roletky: "Vlastní zadání"
constexpr int kMinCustomSize = 16;
constexpr int kMaxCustomSize = 16384;
constexpr int kDefaultSizeIndex = 1;         // 351×200 — stejné jako Videorobot
constexpr int kDefaultExistingFileIndex = 1; // Přejmenovat (bezpečnější — nepřepíše cizí soubor)

// Obě pole se indexují společně jedním indexem z roletky — kdyby se
// při úpravě nabídky změnilo jen jedno, četlo by se mimo meze.
constexpr int kSizeWidthValues[] = {246, 351, 527, 702};
constexpr int kSizeHeightValues[] = {140, 200, 300, 400};
// Text volby "Vlastní zadání" — se zadanými rozměry, nebo výzva, dokud nejsou zadané.
QString customSizeText(int width, int height) {
    return width > 0 && height > 0 ? QString("Vlastní zadání: %1 × %2 px").arg(width).arg(height)
                                   : QString("Vlastní zadání…");
}
// Pořadí položek roletky Otočení odpovídá ImageRotation.
constexpr const char *kRotationTexts[] = {"Bez otočení", "Doleva", "Doprava", "O 180 stupňů"};
static_assert(std::size(kSizeWidthValues) == std::size(kSizeHeightValues),
              "kSizeWidthValues a kSizeHeightValues musí mít stejný počet položek");

}

ImageResizePage::ImageResizePage(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
    setupConnections();
}

void ImageResizePage::createLayout() {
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

    m_addImagesBtn = new QPushButton("🖼️ Přidat obrázky", this);
    m_addImagesBtn->setStyleSheet(groupBtnStyle);
    openGroupLayout->addWidget(m_addImagesBtn);

    m_resizeImagesBtn = new QPushButton("🖼️ Zmenšit obrázky", this);
    m_resizeImagesBtn->setStyleSheet(primaryBtnStyle);
    m_resizeImagesBtn->setEnabled(false);  // dokud není aspoň 1 obrázek

    auto primaryGroup = makeIsland(this, primaryGroupFrameStyle);
    auto primaryGroupLayout = islandLayout(primaryGroup);
    primaryGroupLayout->addWidget(m_resizeImagesBtn);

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
    controlsLayout->addWidget(primaryGroup, 0, Qt::AlignBottom);
    controlsLayout->addWidget(queueContainer, 0, Qt::AlignBottom);
    controlsLayout->addStretch();
    controlsLayout->addWidget(helpGroup, 0, Qt::AlignBottom);

    mainLayout->addLayout(controlsLayout);

    auto contentLayout = new QHBoxLayout();

    m_imageDrop = new ImageDropWidget(this);
    m_metadataPanel = new ImageMetadataPanel(this);

    contentLayout->addWidget(m_imageDrop, 0, Qt::AlignTop);
    contentLayout->addWidget(m_metadataPanel, 1);

    mainLayout->addLayout(contentLayout);
    mainLayout->setAlignment(contentLayout, Qt::AlignLeft);

    // Seznam přidaných obrázků — stejný vzor jako VideoToGifPage::m_sourceList.
    m_sourceListContainer = new QWidget(content);
    auto sourceListLayout = new QVBoxLayout(m_sourceListContainer);
    sourceListLayout->setContentsMargins(0, 0, 0, 0);
    sourceListLayout->addWidget(new QLabel("Obrázky ke zmenšení (klik na položku ji zobrazí)", this));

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

    m_sizeCombo = new QComboBox(this);
    m_sizeCombo->addItems({"246×140 px", "351×200 px (jako Videorobot)", "527×300 px", "702×400 px",
                           customSizeText(0, 0)});
    applyComboDefaultHighlight(m_sizeCombo, kDefaultSizeIndex);
    m_sizeCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_sizeCombo, 0, 0);
    settingsGrid->addWidget(new QLabel("Cílová velikost obrázku", this), 0, 1);

    m_rotationCombo = new QComboBox(this);
    m_rotationCombo->addItems({kRotationTexts[0], kRotationTexts[1], kRotationTexts[2], kRotationTexts[3]});
    applyComboDefaultHighlight(m_rotationCombo, kDefaultRotationIndex);
    m_rotationCombo->setMinimumWidth(kComboMinWidth);
    settingsGrid->addWidget(m_rotationCombo, 1, 0);
    settingsGrid->addWidget(new QLabel("Otočení obrázku", this), 1, 1);

    m_scopeCombo = new QComboBox(this);
    m_scopeCombo->addItems({"Nastavení platí pro všechny", "Nastavení pouze pro aktuální"});
    applyComboDefaultHighlight(m_scopeCombo, kDefaultScopeIndex);
    m_scopeCombo->setMinimumWidth(kComboMinWidth);
    m_scopeCombo->setToolTip("Velikost a otočení: změna platí pro všechny obrázky (zruší jejich vlastní nastavení), "
                             "nebo jen pro obrázek zobrazený v náhledu");
    settingsGrid->addWidget(m_scopeCombo, 2, 0);
    settingsGrid->addWidget(new QLabel("Platnost (velikost a otočení)", this), 2, 1);

    m_outputDirCombo = new QComboBox(this);
    m_outputDirCombo->setMinimumWidth(kComboMinWidth);
    OutputLocations::installLocationComboHighlighting(m_outputDirCombo);
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    settingsGrid->addWidget(m_outputDirCombo, 3, 0);
    settingsGrid->addWidget(new QLabel("Kam se uloží obrázky", this), 3, 1);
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

void ImageResizePage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, &ImageResizePage::backRequested);
    connect(m_addImagesBtn, &QPushButton::clicked, this, &ImageResizePage::onAddImages);
    connect(m_helpBtn, &QPushButton::clicked, this, &ImageResizePage::onShowHelp);
    connect(m_guideBtn, &QPushButton::clicked, this, &ImageResizePage::startGuide);
    connect(m_removeSourceBtn, &QPushButton::clicked, this, &ImageResizePage::onRemoveSelectedSource);
    connect(m_sourceList, &QListWidget::itemClicked, this, &ImageResizePage::onSourceRowClicked);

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
            // Zbylé dropnuté soubory se do seznamu jen zaevidují (rozměry +
            // náhled bez plného dekódování) — do náhledu se otevírá jen ten
            // první, který si widget otevřel sám.
            addSourcePaths(remainingPaths);
        });
    connect(m_imageDrop, &ImageDropWidget::errorOccurred, this, [this](const QString &e) {
        QMessageBox::warning(this, "Chyba — obrázek", e);
    });
    connect(m_imageDrop, &ImageDropWidget::imageOpening, this, [this] {
        m_metadataPanel->clear();
    });
    connect(m_imageDrop, &ImageDropWidget::imageOpened, this, [this] {
        m_metadataPanel->setImage(m_imageDrop->currentImage(), m_imageDrop->currentFilePath());
        // Sem se dostane i soubor, který widget otevřel sám (první z
        // drag&dropu) — addSourcePaths() duplicity odfiltruje, takže klik
        // na už přidanou položku seznam nerozšíří.
        addSourcePaths({m_imageDrop->currentFilePath()});
        syncSettingCombos();  // roletky ukážou nastavení zdroje, který je teď v náhledu
    });

    // activated (ne currentIndexChanged): dialog pro "Vlastní zadání" se má otevřít i při
    // opětovném výběru téže položky, a jen na akci uživatele (ne při programové změně).
    connect(m_sizeCombo, &QComboBox::activated, this, [this](int index) {
        if (index == kCustomSizeIndex) {
            int width = m_displayCustomWidth > 0 ? m_displayCustomWidth : 800;
            int height = m_displayCustomHeight > 0 ? m_displayCustomHeight : 600;
            if (!askCustomSize(width, height)) {
                syncSettingCombos();  // zrušeno — vrátit předchozí volbu
                return;
            }
            m_displayCustomWidth = width;
            m_displayCustomHeight = height;
            m_sizeCombo->setItemText(kCustomSizeIndex, customSizeText(width, height));
        }
        onSizeOrRotationChanged();
    });
    connect(m_rotationCombo, &QComboBox::currentIndexChanged, this, &ImageResizePage::onSizeOrRotationChanged);
    connect(m_scopeCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) { saveComboSetting(kSettingsScopeKey, index); });
    connect(m_outputDirCombo, &QComboBox::currentIndexChanged, this,
        [this](int) {
            QSettings().setValue(kSettingsOutputDirKey, m_outputDirCombo->currentData().toString());
            updateOutputConflictCheck();
        });
    connect(m_manageLocationsBtn, &QPushButton::clicked, this, &ImageResizePage::onManageOutputLocations);
    connect(m_existingFileCombo, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            saveComboSetting(kSettingsExistingFileKey, index);
            updateOutputConflictCheck();
        });

    connect(m_resetSettingsBtn, &QPushButton::clicked, this, &ImageResizePage::onResetSettings);
    connect(m_resizeImagesBtn, &QPushButton::clicked, this, &ImageResizePage::onPrimaryAction);
    connect(m_addToQueueBtn, &QPushButton::clicked, this, &ImageResizePage::onAddToQueue);
    connect(m_showQueueBtn, &QPushButton::clicked, this, &ImageResizePage::onShowQueue);
}

void ImageResizePage::saveComboSetting(const QString &key, int index) {
    QSettings().setValue(key, index);
}

bool ImageResizePage::askCustomSize(int &width, int &height) {
    QDialog dialog(this);
    dialog.setWindowTitle("Vlastní velikost obrázku");
    auto *layout = new QVBoxLayout(&dialog);
    auto *note = new QLabel("Zadaná šířka × výška je rámeček — stejně jako u přednastavených velikostí: "
                            "obrázky na šířku dostanou zadanou šířku, obrázky na výšku zadanou výšku, "
                            "druhý rozměr se dopočítá podle poměru stran.", &dialog);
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

void ImageResizePage::setSettingCombos(int sizeIndex, int rotationIndex, int customWidth, int customHeight) {
    const QSignalBlocker sizeBlocker(m_sizeCombo);
    const QSignalBlocker rotationBlocker(m_rotationCombo);
    m_displayCustomWidth = customWidth;
    m_displayCustomHeight = customHeight;
    m_sizeCombo->setItemText(kCustomSizeIndex, customSizeText(customWidth, customHeight));
    m_sizeCombo->setCurrentIndex(sizeIndex);
    m_rotationCombo->setCurrentIndex(rotationIndex);
}

int ImageResizePage::currentSourceIndex() const {
    const QString current = m_imageDrop->currentFilePath();
    if (current.isEmpty()) return -1;
    for (size_t i = 0; i < m_sources.size(); ++i) {
        if (OutputPathResolver::samePath(m_sources[i].path, current)) return static_cast<int>(i);
    }
    return -1;
}

ImageResizeSettings ImageResizePage::settingsFor(const ImageSource &source) const {
    int sizeIndex = std::clamp(source.own ? source.own->sizeIndex : m_globalSizeIndex, 0, kCustomSizeIndex);
    const int customWidth = source.own ? source.own->customWidth : m_globalCustomWidth;
    const int customHeight = source.own ? source.own->customHeight : m_globalCustomHeight;
    if (sizeIndex == kCustomSizeIndex && (customWidth <= 0 || customHeight <= 0)) {
        sizeIndex = kDefaultSizeIndex;  // vlastní velikost ještě nebyla zadaná
    }
    const int rotationIndex = std::clamp(source.own ? source.own->rotationIndex : m_globalRotationIndex, 0,
        static_cast<int>(std::size(kRotationTexts)) - 1);
    ImageResizeSettings settings;
    settings.targetWidth = sizeIndex == kCustomSizeIndex ? customWidth : kSizeWidthValues[sizeIndex];
    settings.targetHeight = sizeIndex == kCustomSizeIndex ? customHeight : kSizeHeightValues[sizeIndex];
    settings.rotation = static_cast<ImageRotation>(rotationIndex);
    return settings;
}

void ImageResizePage::syncSettingCombos() {
    const int index = currentSourceIndex();
    if (index >= 0 && m_sources[static_cast<size_t>(index)].own) {
        const OwnSettings &own = *m_sources[static_cast<size_t>(index)].own;
        setSettingCombos(own.sizeIndex, own.rotationIndex, own.customWidth, own.customHeight);
    } else {
        setSettingCombos(m_globalSizeIndex, m_globalRotationIndex, m_globalCustomWidth, m_globalCustomHeight);
    }
}

void ImageResizePage::onSizeOrRotationChanged() {
    const int sizeIndex = m_sizeCombo->currentIndex();
    const int rotationIndex = m_rotationCombo->currentIndex();
    if (m_scopeCombo->currentIndex() == 0) {
        // Pro všechny: společné nastavení, vlastní nastavení zdrojů se ruší.
        m_globalSizeIndex = sizeIndex;
        m_globalRotationIndex = rotationIndex;
        m_globalCustomWidth = m_displayCustomWidth;
        m_globalCustomHeight = m_displayCustomHeight;
        saveComboSetting(kSettingsSizeKey, sizeIndex);
        saveComboSetting(kSettingsRotationKey, rotationIndex);
        saveComboSetting(kSettingsCustomWidthKey, m_globalCustomWidth);
        saveComboSetting(kSettingsCustomHeightKey, m_globalCustomHeight);
        for (ImageSource &src : m_sources) src.own.reset();
    } else {
        const int index = currentSourceIndex();
        if (index < 0) {
            syncSettingCombos();  // není komu nastavení přiřadit
            return;
        }
        m_sources[static_cast<size_t>(index)].own = OwnSettings{sizeIndex, rotationIndex, m_displayCustomWidth, m_displayCustomHeight};
    }
    refreshSourceList();
    updateOutputConflictCheck();
}

void ImageResizePage::restoreComboSettings() {
    m_globalSizeIndex = clampedComboSetting(m_sizeCombo, kSettingsSizeKey, kDefaultSizeIndex);
    m_globalCustomWidth = QSettings().value(kSettingsCustomWidthKey, 0).toInt();
    m_globalCustomHeight = QSettings().value(kSettingsCustomHeightKey, 0).toInt();
    if (m_globalSizeIndex == kCustomSizeIndex && (m_globalCustomWidth <= 0 || m_globalCustomHeight <= 0)) {
        m_globalSizeIndex = kDefaultSizeIndex;  // uložená volba bez rozměrů
    }
    m_globalRotationIndex = clampedComboSetting(m_rotationCombo, kSettingsRotationKey, kDefaultRotationIndex);
    {
        const QSignalBlocker scopeBlocker(m_scopeCombo);
        m_scopeCombo->setCurrentIndex(clampedComboSetting(m_scopeCombo, kSettingsScopeKey, kDefaultScopeIndex));
    }
    syncSettingCombos();
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
    m_existingFileCombo->setCurrentIndex(
        clampedComboSetting(m_existingFileCombo, kSettingsExistingFileKey, kDefaultExistingFileIndex));
}

void ImageResizePage::onResetSettings() {
    m_globalSizeIndex = kDefaultSizeIndex;
    m_globalRotationIndex = kDefaultRotationIndex;
    m_globalCustomWidth = 0;
    m_globalCustomHeight = 0;
    saveComboSetting(kSettingsSizeKey, kDefaultSizeIndex);
    saveComboSetting(kSettingsRotationKey, kDefaultRotationIndex);
    saveComboSetting(kSettingsCustomWidthKey, 0);
    saveComboSetting(kSettingsCustomHeightKey, 0);
    for (ImageSource &src : m_sources) src.own.reset();
    setSettingCombos(kDefaultSizeIndex, kDefaultRotationIndex, 0, 0);
    m_scopeCombo->setCurrentIndex(kDefaultScopeIndex);
    refreshSourceList();
    m_outputDirCombo->setCurrentIndex(m_outputDirCombo->findData(QString(OutputLocations::kDownloadsId)));
    m_existingFileCombo->setCurrentIndex(kDefaultExistingFileIndex);
    updateOutputConflictCheck();
}

void ImageResizePage::onManageOutputLocations() {
    const QString currentId = m_outputDirCombo->currentData().toString();
    OutputLocationsDialog dialog(this);
    dialog.exec();
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, currentId);
}

QString ImageResizePage::resolveOutputDir() const {
    return OutputLocations::pathForId(m_outputDirCombo->currentData().toString());
}

std::vector<OutputPathResolver::Result> ImageResizePage::resolveAllOutputs() const {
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
    // Zdroje úkolů čekajících ve frontě se chrání stejně jako u video
    // nástrojů: worker je čte z disku až při zpracování, takže by je výstup
    // dřív zpracovaného úkolu mohl podříznout.
    QStringList reservedOutputs;
    for (const auto &queued : m_queue) {
        reservedOutputs << queued.job.outputPath;
        protectedSources << queued.job.sourcePath;
    }

    for (const auto &src : m_sources) {
        OutputPathResolver::Request request;
        request.outputDir = outputDir;
        request.fileName = QFileInfo(src.path).completeBaseName() + ".jpg";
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

void ImageResizePage::updatePrimaryButtonQueueState(bool readyWithoutQueue) {
    updatePrimaryButtonForQueue(m_resizeImagesBtn, !m_queue.empty(), "🖼️ Zmenšit obrázky", readyWithoutQueue);
}

void ImageResizePage::onPrimaryAction() {
    if (!m_queue.empty()) {
        onProcessQueue();
    } else {
        onResizeImages();
    }
}

void ImageResizePage::updateOutputConflictCheck() {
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

void ImageResizePage::refreshSourceList() {
    const int previousRow = m_sourceList->currentRow();
    m_sourceList->clear();
    for (const auto &src : m_sources) {
        QString summary = QString("%1  —  %2×%3")
            .arg(QFileInfo(src.path).fileName())
            .arg(src.width).arg(src.height);
        if (src.own) {
            const ImageResizeSettings own = settingsFor(src);
            summary += QString("   ·   vlastní: %1×%2 px, %3").arg(own.targetWidth).arg(own.targetHeight)
                .arg(QString::fromUtf8(kRotationTexts[src.own->rotationIndex]).toLower());
        }
        auto item = new QListWidgetItem(QIcon(QPixmap::fromImage(src.thumbnail)), summary);
        m_sourceList->addItem(item);
    }
    if (previousRow >= 0 && previousRow < m_sourceList->count()) m_sourceList->setCurrentRow(previousRow);

    if (m_sourceList->count() > 0) {
        const int rowHeight = m_sourceList->sizeHintForRow(0);
        const int frame = 2 * m_sourceList->frameWidth();
        m_sourceList->setFixedHeight(rowHeight * m_sourceList->count() + frame + 4);
    }
}

void ImageResizePage::addSourcePaths(const QStringList &paths) {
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

        // Rozměry i náhled přes QImageReader — u JPEG umí knihovna číst rovnou
        // zmenšeně, takže se plný obrázek vůbec nedekóduje. Načtení dávky je
        // tím pádem rychlé a nezávislé na tom, jak velké fotky to jsou.
        // Bez EXIF auto-rotace, stejně jako ImageDropWidget (task #16).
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
        m_sources.push_back(src);
        added = true;

        QSettings().setValue(kSettingsLastDirectoryKey, QFileInfo(path).absolutePath());
    }

    if (added) {
        refreshSourceList();
        m_sourceListContainer->setVisible(true);
        m_settingsContainer->setVisible(true);
        restoreComboSettings();
        updateOutputConflictCheck();
    }

    // Souhrnně, ne modální okno na každý nečitelný soubor zvlášť — při
    // dropnutí celé složky by jinak uživatel odklikával desítky hlášení.
    if (!unreadable.isEmpty()) {
        QMessageBox::warning(this, "Přidat obrázky",
            QString("Tyto soubory se nepodařilo načíst jako obrázek (%1):\n%2")
                .arg(unreadable.size())
                .arg(unreadable.join('\n')));
    }
}

void ImageResizePage::onSourceRowClicked(QListWidgetItem *item) {
    const int row = m_sourceList->row(item);
    if (row < 0 || static_cast<size_t>(row) >= m_sources.size()) {
        return;
    }
    m_imageDrop->openImage(m_sources[static_cast<size_t>(row)].path.toStdString());
}

void ImageResizePage::onRemoveSelectedSource() {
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

void ImageResizePage::clearSources() {
    m_sources.clear();
    m_sourceList->clear();
    m_sourceListContainer->setVisible(false);
    m_settingsContainer->setVisible(false);
    m_imageDrop->clearImage();
    m_metadataPanel->clear();
    m_existingFileWarningLabel->setVisible(false);
    updatePrimaryButtonQueueState(false);  // s neprázdnou frontou zůstává aktivní
    m_addToQueueBtn->setEnabled(false);
}

void ImageResizePage::onAddImages() {
    // Filtr sestavený ze stejného seznamu formátů, které umí přečíst Qt
    // (viz ImageDropWidget::isImageFile) — dialog i drag&drop tak vždycky
    // přijímají přesně tytéž formáty.
    QStringList patterns;
    for (const QByteArray &format : QImageReader::supportedImageFormats()) {
        patterns << "*." + QString::fromUtf8(format);
    }
    const QString filter = QString("Obrázek (%1);;Všechny (*)").arg(patterns.join(' '));
    const QString startDir = QSettings().value(kSettingsLastDirectoryKey).toString();

    QStringList filePaths = QFileDialog::getOpenFileNames(nullptr,
        "Přidat obrázky", startDir, filter);

    if (filePaths.isEmpty()) {
        return;
    }
    // Do seznamu se zaevidují všechny (levně, bez plného dekódování), do
    // náhledu se načte jen první — zbytek až na kliknutí v seznamu.
    addSourcePaths(filePaths);
    m_imageDrop->openImage(filePaths.first().toStdString());
}

void ImageResizePage::startGuide() {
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
    steps.push_back({.title = "Zmenšení obrázků",
        .text = "Nástroj <b>hromadně zmenší obrázky</b> na zvolenou velikost, případně je předtím otočí, "
                "a každý uloží jako samostatný JPEG. Průvodce vás provede celým postupem — "
                "kdykoli ho můžete ukončit tlačítkem <b>Zavřít</b> nebo klávesou Esc."});
    steps.push_back({.title = "Přidání obrázků",
        .text = "Obrázky přidáte tlačítkem <b>Přidat obrázky</b> (jde vybrat víc souborů najednou) "
                "nebo je přetáhnete myší do plochy náhledu.",
        .target = [this] { return static_cast<QWidget *>(m_addImagesBtn); }});
    steps.push_back({.title = "Vložte obrázek",
        .text = "Přidejte do plochy náhledu aspoň jeden obrázek — kliknutím do plochy, přetažením souboru, "
                "nebo tlačítkem níže, které vloží ukázkový obrázek.",
        .target = [this] { return static_cast<QWidget *>(m_imageDrop); },
        .ready = [this] { return !m_sources.empty(); },
        .waitHint = "Průvodce pokračuje sám, jakmile je v seznamu aspoň jeden obrázek.",
        .autoAdvance = true,
        .allowInteraction = true,
        .actionLabel = "Vložit ukázkový obrázek",
        .action = addSampleImage});
    steps.push_back({.title = "Seznam obrázků",
        .text = "Tady jsou všechny přidané obrázky s náhledem a rozlišením. Kliknutím na položku se obrázek "
                "zobrazí v náhledu, tlačítkem <b>Odebrat vybrané</b> ho ze seznamu vyřadíte.",
        .target = [this] { return static_cast<QWidget *>(m_sourceListContainer); }});
    steps.push_back({.title = "Cílová velikost",
        .text = "Velikost, na kterou se obrázek zmenší. Obrázky na šířku dostanou cílovou šířku, "
                "obrázky na výšku cílovou výšku — druhý rozměr se dopočítá podle poměru stran. "
                "Výchozí <b>351×200 px</b> odpovídá nástroji Videorobot. Volba <b>Vlastní zadání</b> otevře dialog, "
                "kde zadáte vlastní šířku a výšku v pixelech; zadaná hodnota se zapíše do názvu volby.",
        .target = [this] { return static_cast<QWidget *>(m_sizeCombo); }});
    steps.push_back({.title = "Otočení obrázku",
        .text = "Obrázek se může před zmenšením otočit: <b>doleva</b>, <b>doprava</b> (o 90°) nebo "
                "<b>o 180 stupňů</b>. Cílová velikost se pak počítá z orientace po otočení.",
        .target = [this] { return static_cast<QWidget *>(m_rotationCombo); }});
    steps.push_back({.title = "Platnost nastavení",
        .text = "<b>Platí pro všechny</b>: změna velikosti nebo otočení se použije u všech obrázků "
                "v seznamu. <b>Pouze pro aktuální</b>: změna se uloží jen obrázku, který je právě v náhledu — "
                "ostatní zůstanou beze změny a obrázek s vlastním nastavením je v seznamu označený.",
        .target = [this] { return static_cast<QWidget *>(m_scopeCombo); }});
    steps.push_back({.title = "Kam se výsledek uloží",
        .text = "Cílová složka (Downloads nebo vlastní umístění, která si přidáte tlačítkem "
                "<b>Spravovat umístění…</b>). Název výsledku je jméno zdroje s příponou <b>.jpg</b>.",
        .target = [this] { return static_cast<QWidget *>(m_outputDirCombo); }});
    steps.push_back({.title = "Existující soubor",
        .text = "Co se stane, když v cílové složce už soubor stejného jména je: <b>Přepsat</b> ho nahradí "
                "(až po úspěšném zpracování), <b>Přejmenovat</b> přidá k novému souboru předponu a nic nepřepíše.",
        .target = [this] { return static_cast<QWidget *>(m_existingFileCombo); }});
    steps.push_back({.title = "Zmenšení",
        .text = "Tlačítko <b>Zmenšit obrázky</b> zpracuje všechny obrázky v seznamu najednou. "
                "Ukázkový obrázek se po skončení průvodce ze seznamu sám odebere.",
        .target = [this] { return static_cast<QWidget *>(m_resizeImagesBtn); }});
    steps.push_back({.title = "Fronta úkolů",
        .text = "Chcete-li postupně nachystat víc dávek s různým nastavením, tlačítkem <b>Přidat</b> zařadíte "
                "aktuální obrázky jako úkoly do fronty a můžete rovnou načítat další. <b>Zobrazit</b> ukáže "
                "přehled fronty a <b>Zpracovat</b> ji spustí.",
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
        m_sources.erase(it);
        if (m_sources.empty()) {
            clearSources();
        } else {
            refreshSourceList();
            m_imageDrop->openImage(m_sources.front().path.toStdString());
            updateOutputConflictCheck();
        }
        QFile::remove(sample);
    };
    auto *guide = new GuideOverlay(this, std::move(steps), removeSample);
    guide->start();
}

void ImageResizePage::onShowHelp() {
    ImageResizeHelpDialog dlg(this);
    dlg.exec();
}

bool ImageResizePage::buildJobsFromSources(std::vector<ImageResizeWorker::Job> &outJobs, bool warnOnUpscale) {
    outJobs.clear();
    if (m_sources.empty()) {
        return false;
    }

    const QString outputDir = resolveOutputDir();
    if (outputDir.isEmpty() || !QDir(outputDir).exists()) {
        QMessageBox::warning(this, "Zmenšit obrázky",
            "Cílová složka není dostupná:\n" + outputDir);
        return false;
    }

    if (warnOnUpscale) {
        bool anyUpscale = false;
        for (const auto &src : m_sources) {
            int w = 0, h = 0;
            ImageResizeEncoder::computeTargetSize(src.width, src.height, settingsFor(src), w, h);
            // Zvětšení se posuzuje proti rozměrům zdroje po otočení.
            const bool turned = settingsFor(src).rotation == ImageRotation::Left ||
                                settingsFor(src).rotation == ImageRotation::Right;
            const int srcW = turned ? src.height : src.width;
            const int srcH = turned ? src.width : src.height;
            if (w > srcW || h > srcH) {
                anyUpscale = true;
                break;
            }
        }
        if (anyUpscale) {
            const auto answer = QMessageBox::warning(this, "Zmenšit obrázky",
                "Zvolená velikost je větší než rozlišení aspoň jednoho z obrázků — "
                "výstup bude zvětšený a může být rozmazaný.\n\n"
                "Chcete přesto pokračovat?",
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
            QMessageBox::warning(this, "Zmenšit obrázky", results[i].message);
            outJobs.clear();
            return false;
        }
    }

    outJobs.reserve(m_sources.size());
    for (size_t i = 0; i < m_sources.size(); ++i) {
        const ImageSource &src = m_sources[i];

        const ImageResizeSettings settings = settingsFor(src);
        int expW = 0, expH = 0;
        ImageResizeEncoder::computeTargetSize(src.width, src.height, settings, expW, expH);

        ImageResizeWorker::Job job;
        job.sourcePath = src.path;  // pixely načte worker z disku až při zpracování
        job.settings = settings;
        job.outputPath = results[i].path;
        job.expectedWidth = expW;
        job.expectedHeight = expH;
        outJobs.push_back(std::move(job));
    }
    return true;
}

void ImageResizePage::onResizeImages() {
    std::vector<ImageResizeWorker::Job> jobs;
    if (!buildJobsFromSources(jobs, /*warnOnUpscale=*/true)) {
        return;
    }
    clearSources();
    runEncodeSession(std::move(jobs));
}

void ImageResizePage::onAddToQueue() {
    std::vector<ImageResizeWorker::Job> jobs;
    if (!buildJobsFromSources(jobs, /*warnOnUpscale=*/true)) {
        return;
    }

    // buildJobsFromSources() zachovává pořadí m_sources 1:1 do jobs, takže
    // thumbnail lze přiřadit podle indexu bez dalšího hledání.
    for (size_t i = 0; i < jobs.size(); ++i) {
        QueuedItem item;
        item.summary = QString("%1  —  %2×%3")
            .arg(QFileInfo(jobs[i].outputPath).fileName())
            .arg(jobs[i].expectedWidth)
            .arg(jobs[i].expectedHeight);
        item.thumbnail = m_sources[i].thumbnail;
        item.job = std::move(jobs[i]);
        m_queue.push_back(std::move(item));
    }

    clearSources();
    updatePrimaryButtonQueueState(false);
    m_showQueueBtn->setEnabled(true);
    refreshQueueDialog();
}

void ImageResizePage::onProcessQueue() {
    if (m_queue.empty()) {
        return;
    }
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

    std::vector<ImageResizeWorker::Job> jobs;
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

void ImageResizePage::clearQueue() {
    m_queue.clear();
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(false);
    if (m_queueDialog) {
        m_queueDialog->close();
    }
}

void ImageResizePage::refreshQueueDialog() {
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

void ImageResizePage::onShowQueue() {
    refreshQueueDialog();
    if (m_queueDialog) {
        m_queueDialog->show();
        m_queueDialog->raise();
    }
}

void ImageResizePage::runEncodeSession(std::vector<ImageResizeWorker::Job> jobs) {
    // Průběh, vlákno, historie, notifikace i otevření Finderu řeší
    // sdílený EncodeSession::run() — tady zbývá jen stav tlačítek
    // stránky, ten má každá dlaždice vlastní.
    m_backBtn->setEnabled(false);
    m_resizeImagesBtn->setEnabled(false);
    m_addToQueueBtn->setEnabled(false);
    m_showQueueBtn->setEnabled(false);

    EncodeSession::run<ImageResizeWorker>(this, std::move(jobs), {
        "Zmenšuji obrázek",
        "Zmenšit obrázky",
        "Zmenšení obrázků",
        "obrázků",
        "Obrázek vytvořen: %1",
    });

    m_backBtn->setEnabled(true);
    m_resizeImagesBtn->setEnabled(!m_sources.empty());
    m_addToQueueBtn->setEnabled(!m_sources.empty());
    updateOutputConflictCheck();
    m_showQueueBtn->setEnabled(!m_queue.empty());
}

