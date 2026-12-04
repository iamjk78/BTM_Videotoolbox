#include "LedShopfrontPage.hpp"
#include "GuideOverlay.hpp"
#include <QStandardPaths>
#include <QSaveFile>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <QDir>
#include "ImageDropWidget.hpp"
#include "ComboBoxStyle.hpp"
#include "EncodeSessionRunner.hpp"
#include "LedShopfrontHelpDialog.hpp"
#include "ComplexVideoWorker.hpp"
#include "../core/ComplexVideoEncoder.hpp"
#include "LedShopfrontWorker.hpp"
#include "KodovaniWidget.hpp"
#include "KontrolaWidget.hpp"
#include "MediaPoolStore.hpp"
#include "ScenarioWidget.hpp"
#include "MediaPoolWidget.hpp"
#include "OutputLocations.hpp"
#include "OutputLocationsDialog.hpp"
#include "OutputPathResolver.hpp"
#include "SimpleSlider.hpp"
#include "ToolbarStyle.hpp"
#include "TotemSourcePanel.hpp"
#include "VideoPlayerWidget.hpp"
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QPlainTextEdit>
#include <QMouseEvent>
#include <QScreen>
#include <QTabWidget>
#include <QStackedWidget>
#include <QButtonGroup>
#include <functional>
#include <QTimer>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QThread>
#include <QApplication>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <cstring>

namespace {
constexpr const char *kSaveFormat = "btm-shopfront-content";
constexpr const char *kScenarioNames[3] = {"Levá", "Pravá", "Center"};

// Umístění Spotu ve snímku 3840×2160 (měřeno na dosavadních hotových videích):
// Levá a Pravá mají vlastní pozici, do Center se Spoty nevkládají.
ComplexSpotRect spotRectFor(int part) {
    if (part == 0) return {true, 262, 322, 724, 1284};
    if (part == 1) return {true, 568, 322, 724, 1284};
    return {};
}

// Obrázky načítá Qt (FFmpeg v téhle sestavě nemá dekodér PNG); volá se na vlákně kódování.
std::function<bool(const std::string &, FrameConverter::RgbaImage &)> qtStillLoader() {
    return [](const std::string &path, FrameConverter::RgbaImage &image) {
        QImageReader reader(QString::fromStdString(path));
        reader.setAutoTransform(true);
        const QImage rgba = reader.read().convertToFormat(QImage::Format_RGBA8888);
        if (rgba.isNull()) return false;
        image.width = rgba.width();
        image.height = rgba.height();
        image.pixels.resize(static_cast<size_t>(image.width) * image.height * 4);
        for (int y = 0; y < image.height; ++y) {
            std::memcpy(image.pixels.data() + static_cast<size_t>(y) * image.width * 4, rgba.constScanLine(y),
                        static_cast<size_t>(image.width) * 4);
        }
        return true;
    };
}

// Bloky scénáře pro kódování (bloky bez Pozadí se přeskočí); do `paths` doplní použité soubory.
std::vector<ComplexBlock> complexBlocksFrom(const ScenarioWidget *scenario, QStringList &paths) {
    auto convert = [](const ScenarioItemInfo &item) {
        ComplexItem result;
        result.path = item.path.toStdString();
        result.isVideo = item.isVideo;
        result.width = item.width;
        result.height = item.height;
        result.durationMs = item.durationMs;
        return result;
    };
    std::vector<ComplexBlock> blocks;
    for (const ScenarioBlockInfo &b : scenario->snapshot()) {
        if (!b.hasBackground) continue;
        ComplexBlock block;
        block.background = convert(b.background);
        paths << b.background.path;
        for (const ScenarioItemInfo &spot : b.spots) {
            block.spots.push_back(convert(spot));
            paths << spot.path;
        }
        blocks.push_back(std::move(block));
    }
    return blocks;
}

constexpr const char *kSettingsLastDirectoryKey = "lastTotemTest/directory";

constexpr const char *kSettingsCodecKey = "ledShopfront/codec";
constexpr const char *kSettingsResolutionKey = "ledShopfront/resolution";
constexpr const char *kSettingsBitrateKey = "ledShopfront/bitrate";
constexpr const char *kSettingsContentTabKey = "ledShopfront/contentTab";
constexpr const char *kSettingsPoolVisibleKey = "ledShopfront/poolVisible";
constexpr const char *kSettingsPoolWidthKey = "ledShopfront/poolWidth";
constexpr int kMinPoolWidth = 200;
constexpr int kMaxPoolWidth = 700;
constexpr int kHandleWidth = 6;

// Lišta mezi poolem a scénářem: tažením mění šířku poolu (a tím okna).
class PoolResizeHandle : public QWidget {
public:
    explicit PoolResizeHandle(std::function<void(int)> onDrag, QWidget *parent = nullptr)
        : QWidget(parent), m_onDrag(std::move(onDrag))
    {
        setFixedWidth(kHandleWidth);
        setCursor(Qt::SplitHCursor);
        setStyleSheet("background: #e3e5e8;");
        setToolTip("Tažením změníte šířku poolu (okno se rozšíří)");
    }

protected:
    void mousePressEvent(QMouseEvent *e) override { m_lastX = e->globalPosition().x(); }
    void mouseMoveEvent(QMouseEvent *e) override {
        const double x = e->globalPosition().x();
        const int dx = static_cast<int>(x - m_lastX);
        if (dx != 0) {
            m_lastX = x;
            m_onDrag(dx);
        }
    }

private:
    std::function<void(int)> m_onDrag;
    double m_lastX = 0;
};
constexpr const char *kSettingsPerformanceKey = "ledShopfront/performance";
constexpr const char *kSettingsOutputDirKey = "ledShopfront/outputDir";

constexpr int kDefaultCodecIndex = 0;       // H264
constexpr int kDefaultResolutionIndex = 1;  // Scale to 1080px
constexpr int kDefaultBitrateIndex = 1;     // 10 Mbit/s
constexpr int kDefaultPerformanceIndex = 0; // Plný
constexpr int kBitrateMbitValues[] = {6, 10, 15, 20, 25};
constexpr const char *kDefaultOutputBaseName = "LED_Shopfront_vizualizace";

// Jediné rozlišení, které karta přijímá — jiný zdroj appka odmítne.
constexpr int kRequiredWidth = 3840;
constexpr int kRequiredHeight = 2160;

// Šířka plochy náhledu: roste s oknem do 400 px; pod 230 px by se do
// panelu nevešel nadpis s tlačítkem, tam už nastoupí posuvník.
constexpr int kMaxPanelWidth = 400;
constexpr int kMinPanelWidth = 230;
constexpr int kPanelSpacing = 12;
// Okraje stránky, záložky a posuvné plochy kolem řádku s plochami.
constexpr int kPageMargins = 60;

bool isSupportedFile(const QString &path) {
    return VideoPlayerWidget::isVideoFile(path) || ImageDropWidget::isImageFile(path);
}

// První podporovaný lokální soubor z dropu (prázdný řetězec = žádný).
QString firstSupportedPath(const QMimeData *mime) {
    if (!mime->hasUrls()) {
        return {};
    }
    for (const QUrl &url : mime->urls()) {
        if (url.isLocalFile() && isSupportedFile(url.toLocalFile())) {
            return url.toLocalFile();
        }
    }
    return {};
}

// Obsah záložky v posuvné ploše — tři plochy vedle sebe se na užší okno
// nevejdou.
QWidget *wrapInScrollArea(QWidget *content) {
    auto scrollArea = new QScrollArea;
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidget(content);
    return scrollArea;
}
}

// Podzáložky Tvorby obsahu jako "segmentový" přepínač: tlačítka v jedné liště
// nad zásobníkem stránek. Tlačítko pro pool (addToggle) má stejný vzhled jako
// záložky a stojí hned vlevo před první z nich — jen se nepřepíná mezi
// stránkami, ale zapíná a vypíná.
class SegmentedTabs : public QWidget {
public:
    explicit SegmentedTabs(QWidget *parent = nullptr) : QWidget(parent) {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        m_bar = new QFrame(this);
        m_bar->setObjectName("segBar");
        m_bar->setFixedHeight(28);
        m_bar->setStyleSheet("QFrame#segBar { background: #e3e5e8; border-radius: 7px; }");
        m_barLayout = new QHBoxLayout(m_bar);
        m_barLayout->setContentsMargins(2, 2, 2, 2);
        m_barLayout->setSpacing(2);
        // Horní řádek: vystředěná lišta záložek a vpravo na okraji tlačítko poolu.
        m_topRow = new QHBoxLayout();
        m_topRow->addStretch();
        m_topRow->addWidget(m_bar);
        m_topRow->addStretch();
        layout->addLayout(m_topRow);
        m_stack = new QStackedWidget(this);
        layout->addWidget(m_stack, 1);
    }

    // Tlačítko na pravém okraji horního řádku (na úrovni záložek); stejný vzhled jako záložky.
    void setTopRightButton(QPushButton *button) {
        styleButton(button);
        button->setCheckable(true);
        m_topRow->addWidget(button, 0, Qt::AlignVCenter);
    }

    std::function<void(int)> onCurrentChanged;

    int count() const { return m_stack->count(); }
    int currentIndex() const { return m_stack->currentIndex(); }
    QWidget *barWidget() const { return m_bar; }  // lišta záložek (cíl průvodce)

    // Zapínací tlačítko (stejný vzhled jako záložka), vždy první v liště.
    // Vytváří se přímo v liště, ne zvenku — jinak se svisle zarovná jinak než záložky.
    QPushButton *addToggle(const QString &title) {
        auto *button = new QPushButton(title, m_bar);
        styleButton(button);
        button->setCheckable(true);
        m_barLayout->insertWidget(0, button, 0, Qt::AlignVCenter);
        return button;
    }

    void addTab(QWidget *page, const QString &title) {
        auto *button = new QPushButton(title, m_bar);
        styleButton(button);
        button->setCheckable(true);
        const int index = m_stack->addWidget(page);
        m_group.addButton(button, index);
        m_barLayout->addWidget(button, 0, Qt::AlignVCenter);
        QObject::connect(button, &QPushButton::clicked, this, [this, index] { setCurrentIndex(index); });
        if (index == 0) button->setChecked(true);
    }

    void setCurrentIndex(int index) {
        if (index < 0 || index >= m_stack->count()) return;
        if (QAbstractButton *b = m_group.button(index)) b->setChecked(true);
        const bool changed = m_stack->currentIndex() != index;
        m_stack->setCurrentIndex(index);
        if (changed && onCurrentChanged) onCurrentChanged(index);
    }

private:
    static void styleButton(QPushButton *button) {
        // Stejná pevná výška všech tlačítek v liště, ať jsou přesně zarovnaná.
        button->setFixedHeight(24);
        button->setStyleSheet(
            "QPushButton { border: none; border-radius: 5px; padding: 3px 14px; "
            "background: transparent; color: #2b2f36; }"
            "QPushButton:hover:!checked { background: rgba(0, 0, 0, 0.06); }"
            "QPushButton:checked { background: #2f78d6; color: #ffffff; }");
    }

    QFrame *m_bar = nullptr;
    QHBoxLayout *m_barLayout = nullptr;
    QHBoxLayout *m_topRow = nullptr;
    QStackedWidget *m_stack = nullptr;
    QButtonGroup m_group;
};

LedShopfrontPage::LedShopfrontPage(QWidget *parent)
    : QWidget(parent)
{
    setAcceptDrops(true);
    createLayout();
    restoreSettings();
    setupConnections();
}

void LedShopfrontPage::createLayout() {
    auto mainLayout = new QVBoxLayout(this);

    // Ovládací tlačítka — stejný vizuální styl jako ostatní karty.
    auto controlsLayout = new QHBoxLayout();
    controlsLayout->setSpacing(6);  // užší mezery — jinak se toolbar nevejde do pevné šířky okna

    using namespace ToolbarStyle;

    m_backBtn = new QPushButton("← Zpět", this);
    m_backBtn->setStyleSheet(backBtnStyle);
    auto backGroup = makeIsland(this, backGroupFrameStyle);
    islandLayout(backGroup)->addWidget(m_backBtn);

    auto divider = new QFrame(this);
    divider->setFrameShape(QFrame::VLine);
    divider->setStyleSheet("color: #d7d9dd;");

    auto playbackGroup = makeIsland(this);
    auto playbackLayout = islandLayout(playbackGroup);
    m_playPauseBtn = new QPushButton("▶ Přehrát", this);
    m_stopBtn = new QPushButton("⏹ Zastavit", this);
    m_playPauseBtn->setStyleSheet(compactBtnStyle);
    m_stopBtn->setStyleSheet(compactStopBtnStyle);
    playbackLayout->addWidget(m_playPauseBtn);
    playbackLayout->addWidget(m_stopBtn);

    auto createGroup = makeIsland(this);
    m_createGroup = createGroup;
    m_createBtn = new QPushButton("🎬 Vytvořit vizualizaci", this);
    m_createBtn->setStyleSheet(groupBtnStyle);
    islandLayout(createGroup)->addWidget(m_createBtn);

    // Hlavní akce záložky Tvorba obsahu — viditelná jen tam.
    auto createContentGroup = makeIsland(this);
    m_createContentGroup = createContentGroup;
    m_createContentBtn = new QPushButton("🎞 Vytvořit video", this);
    m_createContentBtn->setStyleSheet(groupBtnStyle);
    islandLayout(createContentGroup)->addWidget(m_createContentBtn);

    // Uložení/načtení nastavení Tvorby obsahu do souboru — viditelné jen tam.
    auto fileGroup = makeIsland(this);
    m_fileGroup = fileGroup;
    m_saveBtn = new QPushButton("💾 Uložit", this);
    m_saveBtn->setStyleSheet(compactBtnStyle);
    m_saveBtn->setToolTip("Uložit scénáře, pool a nastavení kódování do souboru");
    m_loadBtn = new QPushButton("📂 Načíst", this);
    m_loadBtn->setStyleSheet(compactBtnStyle);
    m_loadBtn->setToolTip("Načíst dříve uložený soubor (nahradí aktuální scénáře, pool a nastavení kódování)");
    islandLayout(fileGroup)->addWidget(m_saveBtn);
    islandLayout(fileGroup)->addWidget(m_loadBtn);

    auto helpGroup = makeIsland(this);
    m_guideBtn = new QPushButton("🧭 Průvodce", this);
    m_guideBtn->setStyleSheet(compactBtnStyle);
    m_guideBtn->setToolTip("Interaktivní průvodce — krok za krokem ukáže, jak kartu použít");
    islandLayout(helpGroup)->addWidget(m_guideBtn);
    m_helpBtn = new QPushButton("❓ Nápověda", this);
    m_helpBtn->setStyleSheet(compactBtnStyle);
    islandLayout(helpGroup)->addWidget(m_helpBtn);

    controlsLayout->addWidget(backGroup);
    controlsLayout->addWidget(divider);
    controlsLayout->addWidget(playbackGroup);
    controlsLayout->addWidget(createGroup);
    controlsLayout->addWidget(createContentGroup);
    controlsLayout->addStretch();
    controlsLayout->addWidget(fileGroup);
    controlsLayout->addWidget(helpGroup);
    mainLayout->addLayout(controlsLayout);

    auto tabs = new QTabWidget(this);
    tabs->addTab(wrapInScrollArea(createVisualizationTab()), "Vizualizace");

    // Tvorba obsahu: podzáložky podle částí obrazovky a kontrola. Zatím jen
    // prázdné zástupné stránky, funkce se doplňují postupně.
    m_pool = new MediaPoolStore("ledShopfront/mediaPool", this);
    auto contentTabs = new SegmentedTabs;
    // Karty Levá, Pravá a Center: každá má vlastní scénář (playlist) Pozadí a Spotů.
    auto leftScenario = new ScenarioWidget("Scénář (Pozadí a Spoty)", m_pool, "ledShopfront/scenarioBlocks/Levá");
    auto rightScenario = new ScenarioWidget("Scénář (Pozadí a Spoty)", m_pool, "ledShopfront/scenarioBlocks/Pravá");
    auto centerScenario = new ScenarioWidget("Scénář (Pozadí a Spoty)", m_pool, "ledShopfront/scenarioBlocks/Center");
    centerScenario->setSpotsEnabled(false);  // do části Center se Spoty nikdy nevkládají
    m_scenarios[0] = leftScenario;
    m_scenarios[1] = rightScenario;
    m_scenarios[2] = centerScenario;
    contentTabs->addTab(leftScenario, "Levá");
    contentTabs->addTab(rightScenario, "Pravá");
    contentTabs->addTab(centerScenario, "Center");
    m_kontrola = new KontrolaWidget(leftScenario, rightScenario, centerScenario);
    m_kodovani = new KodovaniWidget;
    contentTabs->addTab(m_kontrola, "Kontrola");
    connect(m_kontrola, &KontrolaWidget::mediaPicked, this, [this](const QString &path) {
        m_poolBtn->setChecked(true);  // pool se případně otevře
        m_poolPanel->revealPath(path);
    });
    contentTabs->addTab(m_kodovani, "Kódování");
    m_contentTabs = contentTabs;

    // Pool médií je ukotvený panel vlevo (společný pro všechny karty). Jeho
    // zobrazení i změna šířky rozšiřují OKNO aplikace — hlavní část (scénář)
    // si šířku ponechává. Tlačítko před kartou Levá ho zobrazí/skryje.
    m_poolPanel = new MediaPoolWidget("Pool médií (zdrojové soubory pro scénář)", m_pool);
    m_poolWidth = std::clamp(QSettings().value(kSettingsPoolWidthKey, 260).toInt(), kMinPoolWidth, kMaxPoolWidth);
    m_poolPanel->setFixedWidth(m_poolWidth);

    auto handle = new PoolResizeHandle([this](int dx) {
        // Pool je vpravo — tažení lišty doleva ho rozšiřuje.
        const int newWidth = std::clamp(m_poolWidth - dx, kMinPoolWidth, maxPoolWidth());
        const int delta = newWidth - m_poolWidth;
        if (delta == 0) return;
        m_poolWidth = newWidth;
        m_poolPanel->setFixedWidth(newWidth);
        QSettings().setValue(kSettingsPoolWidthKey, newWidth);
        growWindowBy(delta);
    });

    // Pool bydlí v pravém dokovacím sloupci hlavního okna (od jeho horního okraje,
    // vedle stavového řádku i lišty tlačítek): [lišta | pool]. Levá část okna má
    // pevnou šířku, takže se při rozšíření okna nic v ní neposouvá.
    m_poolHost = new QWidget;
    auto hostLayout = new QHBoxLayout(m_poolHost);
    hostLayout->setContentsMargins(0, 0, 0, 0);
    hostLayout->setSpacing(0);
    hostLayout->addWidget(handle);
    hostLayout->addWidget(m_poolPanel);
    if (QWidget *dock = sideDock()) {
        dock->layout()->addWidget(m_poolHost);
    }
    m_poolHost->hide();

    // Tlačítko poolu je v řádku záložek Levá…Kódování na pravém okraji levé části.
    m_poolBtn = new QPushButton("Pool médií");
    contentTabs->setTopRightButton(m_poolBtn);
    m_poolBtn->setToolTip("Zobrazit nebo skrýt pool médií (okno se o pool rozšíří)");
    m_poolBtn->setChecked(QSettings().value(kSettingsPoolVisibleKey, true).toBool());
    connect(m_poolBtn, &QPushButton::toggled, this, &LedShopfrontPage::setPoolVisible);

    tabs->addTab(contentTabs, "Tvorba obsahu");

    m_mainTabs = tabs;
    mainLayout->addWidget(tabs, 1);

    // Karta se vždy otevře na Vizualizaci; podzáložka Tvorby obsahu se pamatuje.
    contentTabs->setCurrentIndex(std::clamp(
        QSettings().value(kSettingsContentTabKey, 0).toInt(), 0, contentTabs->count() - 1));
    contentTabs->onCurrentChanged = [](int index) { QSettings().setValue(kSettingsContentTabKey, index); };
    connect(tabs, &QTabWidget::currentChanged, this, [this](int index) {
        updateCreateButtons(index);
        updatePoolDock();  // pool je jen v Tvorbě obsahu
        // Kontrola souborů z poolu až při prvním zobrazení Tvorby obsahu —
        // otevření karty nečeká na disky ani na načítání náhledů.
        if (index == 1) {
            m_pool->startLoading();
        }
    });
    // Upozornění na nedostupné soubory, jakmile kontrola na pozadí doběhne.
    connect(m_pool, &MediaPoolStore::loadingFinished, this, &LedShopfrontPage::showMissingFilesDialog);
    updateCreateButtons(tabs->currentIndex());
    updatePlaybackControls();

}

QWidget *LedShopfrontPage::createVisualizationTab() {
    auto content = new QWidget;
    auto layout = new QVBoxLayout(content);

    const char *titles[kSourceCount] = {"Levá - HDMI1", "Pravá - HDMI2", "Center - HDMI3"};
    auto sourceRow = new QHBoxLayout();
    sourceRow->setSpacing(kPanelSpacing);
    for (int i = 0; i < kSourceCount; ++i) {
        m_panels[i] = new TotemSourcePanel(titles[i], kRequiredWidth, kRequiredHeight, content);
        sourceRow->addWidget(m_panels[i], 0, Qt::AlignTop);
    }
    sourceRow->addStretch(1);
    layout->addLayout(sourceRow);

    // Jediný společný posuvník pozice pro videa ze všech ploch.
    m_seekRow = new QWidget(content);
    auto seekLayout = new QHBoxLayout(m_seekRow);
    seekLayout->setContentsMargins(0, 0, 0, 0);
    m_seekSlider = new SimpleSlider(content);
    m_seekSlider->setRange(0, 0);
    m_seekSlider->setMinimumHeight(30);
    seekLayout->addWidget(new QLabel("Pozice:", content));
    seekLayout->addWidget(m_seekSlider, 1);
    layout->addWidget(m_seekRow);
    m_seekRow->setVisible(false);

    layout->addWidget(createSettingsPanel(content));
    layout->addStretch(1);
    return content;
}

QWidget *LedShopfrontPage::createSettingsPanel(QWidget *parent) {
    using namespace ToolbarStyle;
    constexpr int kComboMinWidth = 190;

    auto panel = new QWidget(parent);
    auto panelLayout = new QVBoxLayout(panel);
    panelLayout->setContentsMargins(0, 8, 0, 0);

    auto grid = new QGridLayout();
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);

    m_codecCombo = new QComboBox(panel);
    m_codecCombo->addItems({"H264", "H265"});
    applyComboDefaultHighlight(m_codecCombo, kDefaultCodecIndex);
    m_codecCombo->setMinimumWidth(kComboMinWidth);
    grid->addWidget(m_codecCombo, 0, 0);
    grid->addWidget(new QLabel("Kodek pro video", panel), 0, 1);

    m_resolutionCombo = new QComboBox(panel);
    m_resolutionCombo->addItems({"Full", "Scale to 1080px", "Obojí"});
    applyComboDefaultHighlight(m_resolutionCombo, kDefaultResolutionIndex);
    m_resolutionCombo->setMinimumWidth(kComboMinWidth);
    grid->addWidget(m_resolutionCombo, 1, 0);
    grid->addWidget(new QLabel("Rozlišení výstupu (Full = 6864×1872 px, Scale to 1080px = 1080×294 px)", panel), 1, 1);

    m_bitrateCombo = new QComboBox(panel);
    m_bitrateCombo->addItems({"6 Mbit/s", "10 Mbit/s", "15 Mbit/s", "20 Mbit/s", "25 Mbit/s"});
    applyComboDefaultHighlight(m_bitrateCombo, kDefaultBitrateIndex);
    m_bitrateCombo->setMinimumWidth(kComboMinWidth);
    grid->addWidget(m_bitrateCombo, 2, 0);
    grid->addWidget(new QLabel("Datový tok videa", panel), 2, 1);

    m_performanceCombo = new QComboBox(panel);
    m_performanceCombo->addItems({"Plný", "Šetrný", "Tichý"});
    applyComboDefaultHighlight(m_performanceCombo, kDefaultPerformanceIndex);
    m_performanceCombo->setMinimumWidth(kComboMinWidth);
    m_performanceCombo->setToolTip(
        "Plný — využije celý procesor, nejrychlejší.\n"
        "Šetrný — polovina jader a nižší priorita, menší zahřívání.\n"
        "Tichý — 2 vlákna, práce na úsporných jádrech na pozadí; nejpomalejší, ale procesor se skoro nezahřívá.");
    grid->addWidget(m_performanceCombo, 3, 0);
    grid->addWidget(new QLabel("Výkon (Šetrný a Tichý snižují zatížení procesoru a zahřívání, výpočet trvá déle)", panel), 3, 1);

    m_outputDirCombo = new QComboBox(panel);
    m_outputDirCombo->setMinimumWidth(kComboMinWidth);
    OutputLocations::installLocationComboHighlighting(m_outputDirCombo);
    grid->addWidget(m_outputDirCombo, 4, 0);
    grid->addWidget(new QLabel("Kam se uloží soubor s vizualizací", panel), 4, 1);
    m_manageLocationsBtn = new QPushButton("⚙ Spravovat umístění…", panel);
    m_manageLocationsBtn->setStyleSheet(compactBtnStyle);
    grid->addWidget(m_manageLocationsBtn, 4, 2);

    grid->setColumnStretch(1, 1);
    panelLayout->addLayout(grid);

    auto resetGroup = makeIsland(panel);
    m_resetSettingsBtn = new QPushButton("↺ Reset nastavení", panel);
    m_resetSettingsBtn->setStyleSheet(groupBtnStyle);
    islandLayout(resetGroup)->addWidget(m_resetSettingsBtn);

    m_outputFileNameEdit = new QLineEdit(panel);
    m_outputFileNameEdit->setMinimumWidth(220);
    m_outputFileNameEdit->setPlaceholderText(QString("(prázdné = %1)").arg(kDefaultOutputBaseName));

    auto nameRow = new QHBoxLayout();
    nameRow->addWidget(resetGroup);
    nameRow->addSpacing(12);
    nameRow->addWidget(new QLabel("Název souboru", panel));
    nameRow->addWidget(m_outputFileNameEdit);
    nameRow->addStretch();
    panelLayout->addSpacing(10);
    panelLayout->addLayout(nameRow);

    return panel;
}

void LedShopfrontPage::restoreSettings() {
    m_codecCombo->setCurrentIndex(clampedComboSetting(m_codecCombo, kSettingsCodecKey, kDefaultCodecIndex));
    m_resolutionCombo->setCurrentIndex(
        clampedComboSetting(m_resolutionCombo, kSettingsResolutionKey, kDefaultResolutionIndex));
    m_bitrateCombo->setCurrentIndex(
        clampedComboSetting(m_bitrateCombo, kSettingsBitrateKey, kDefaultBitrateIndex));
    m_performanceCombo->setCurrentIndex(
        clampedComboSetting(m_performanceCombo, kSettingsPerformanceKey, kDefaultPerformanceIndex));
    OutputLocations::populateOutputDirCombo(m_outputDirCombo,
        OutputLocations::readSelectedId(kSettingsOutputDirKey, OutputLocations::kDownloadsId));
}

void LedShopfrontPage::onManageOutputLocations() {
    const QString currentId = m_outputDirCombo->currentData().toString();
    OutputLocationsDialog dialog(this);
    dialog.exec();
    OutputLocations::populateOutputDirCombo(m_outputDirCombo, currentId);
}

void LedShopfrontPage::onResetSettings() {
    // Změna indexu rozeslaná signálem currentIndexChanged zapíše výchozí
    // hodnotu i do QSettings (viz setupConnections()).
    m_codecCombo->setCurrentIndex(kDefaultCodecIndex);
    m_resolutionCombo->setCurrentIndex(kDefaultResolutionIndex);
    m_bitrateCombo->setCurrentIndex(kDefaultBitrateIndex);
    m_performanceCombo->setCurrentIndex(kDefaultPerformanceIndex);
    m_outputDirCombo->setCurrentIndex(m_outputDirCombo->findData(QString(OutputLocations::kDownloadsId)));
    m_outputFileNameEdit->clear();
}

void LedShopfrontPage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, [this] {
        m_poolHost->hide();
        if (QWidget *dock = sideDock()) dock->hide();
        shrinkWindowForPool();  // okno se vrátí na původní šířku
        emit backRequested();
    });
    connect(m_playPauseBtn, &QPushButton::clicked, this, &LedShopfrontPage::onPlayPause);
    connect(m_stopBtn, &QPushButton::clicked, this, &LedShopfrontPage::onStop);
    connect(m_createBtn, &QPushButton::clicked, this, &LedShopfrontPage::onCreateVisualization);
    connect(m_createContentBtn, &QPushButton::clicked, this, &LedShopfrontPage::onCreateContentVideo);
    connect(m_saveBtn, &QPushButton::clicked, this, &LedShopfrontPage::onSaveContent);
    connect(m_loadBtn, &QPushButton::clicked, this, &LedShopfrontPage::onLoadContent);
    connect(m_codecCombo, &QComboBox::currentIndexChanged, this,
        [](int index) { QSettings().setValue(kSettingsCodecKey, index); });
    connect(m_resolutionCombo, &QComboBox::currentIndexChanged, this,
        [](int index) { QSettings().setValue(kSettingsResolutionKey, index); });
    connect(m_bitrateCombo, &QComboBox::currentIndexChanged, this,
        [](int index) { QSettings().setValue(kSettingsBitrateKey, index); });
    connect(m_performanceCombo, &QComboBox::currentIndexChanged, this,
        [](int index) { QSettings().setValue(kSettingsPerformanceKey, index); });
    connect(m_outputDirCombo, &QComboBox::currentIndexChanged, this,
        [this](int) { QSettings().setValue(kSettingsOutputDirKey, m_outputDirCombo->currentData().toString()); });
    connect(m_manageLocationsBtn, &QPushButton::clicked, this, &LedShopfrontPage::onManageOutputLocations);
    connect(m_resetSettingsBtn, &QPushButton::clicked, this, &LedShopfrontPage::onResetSettings);
    connect(m_guideBtn, &QPushButton::clicked, this, &LedShopfrontPage::startGuide);
    connect(m_helpBtn, &QPushButton::clicked, this, [this] {
        LedShopfrontHelpDialog dlg(this);
        dlg.exec();
    });
    connect(m_seekSlider, &SimpleSlider::sliderMoved, this, [this](int timeMs) {
        for (TotemSourcePanel *panel : m_panels) {
            panel->seekToMs(timeMs);
        }
    });

    for (TotemSourcePanel *panel : m_panels) {
        connect(panel, &TotemSourcePanel::openRequested, this, [this, panel] { openFileFor(panel); });
        connect(panel, &TotemSourcePanel::contentChanged, this, &LedShopfrontPage::updatePlaybackControls);
        connect(panel, &TotemSourcePanel::positionChanged, this, [this](int64_t pos, double fps) {
            m_seekSlider->blockSignals(true);
            m_seekSlider->setValue(static_cast<int>(pos));
            m_seekSlider->blockSignals(false);
            if (fps > 0) {
                const int frameNum = static_cast<int>(pos * fps / 1000.0 + 0.5) + 1;
                m_seekSlider->setInfoText(QString("Snímek: %1, Čas: %2 sekund")
                    .arg(frameNum).arg(pos / 1000.0, 0, 'f', 2));
            }
        });
        connect(panel, &TotemSourcePanel::playbackFinished, this, [this] {
            if (!anyPlaying()) {
                m_playPauseBtn->setText("▶ Přehrát");
            }
        });
    }
}

void LedShopfrontPage::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    updatePanelSizes();
}

void LedShopfrontPage::updatePanelSizes() {
    const int available = width() - kPageMargins - (kSourceCount - 1) * kPanelSpacing;
    const int panelWidth = std::clamp(available / kSourceCount, kMinPanelWidth, kMaxPanelWidth);
    for (TotemSourcePanel *panel : m_panels) {
        panel->setDisplayWidth(panelWidth);
    }
}

void LedShopfrontPage::dragEnterEvent(QDragEnterEvent *event) {
    // Plochy zdrojů jsou jen na záložce Vizualizace — na Tvorbě obsahu je pustí na
    // pool/scénář (ty si drop řeší samy), jinak by se soubor vložil do skryté plochy.
    if (m_mainTabs->currentIndex() != 0) {
        return;
    }
    if (!firstSupportedPath(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    }
}

void LedShopfrontPage::dropEvent(QDropEvent *event) {
    const QString path = firstSupportedPath(event->mimeData());
    if (path.isEmpty() || m_mainTabs->currentIndex() != 0) {
        return;
    }
    event->acceptProposedAction();

    TotemSourcePanel *target = nullptr;
    for (TotemSourcePanel *panel : m_panels) {
        if (panel->isVisible()
            && panel->rect().contains(panel->mapFrom(this, event->position().toPoint()))) {
            target = panel;
        }
    }
    if (!target) {
        for (TotemSourcePanel *panel : m_panels) {
            if (!panel->hasContent()) {
                target = panel;
                break;
            }
        }
    }
    (target ? target : m_panels[0])->openPath(path);
}

void LedShopfrontPage::openFileFor(TotemSourcePanel *target) {
    QStringList imageGlobs;
    for (const QByteArray &fmt : QImageReader::supportedImageFormats()) {
        imageGlobs << "*." + QString::fromLatin1(fmt);
    }
    const QString filter = QString("Obrázky a videa (%1 *.mp4 *.mkv *.avi *.webm *.mov *.m4v *.mpg *.mpeg *.wmv *.flv);;Všechny (*)")
        .arg(imageGlobs.join(' '));

    const QString startDir = QSettings().value(kSettingsLastDirectoryKey).toString();
    const QString path = QFileDialog::getOpenFileName(this, "Vybrat obrázek nebo video", startDir, filter);
    if (!path.isEmpty()) {
        target->openPath(path);
    }
}

bool LedShopfrontPage::anyPlaying() const {
    return std::any_of(std::begin(m_panels), std::end(m_panels),
                       [](const TotemSourcePanel *p) { return p->isPlaying(); });
}

void LedShopfrontPage::updatePlaybackControls() {
    const bool anyVideo = std::any_of(std::begin(m_panels), std::end(m_panels),
                                      [](const TotemSourcePanel *p) { return p->hasVideo(); });
    m_playPauseBtn->setEnabled(anyVideo);
    m_stopBtn->setEnabled(anyVideo);
    m_seekRow->setVisible(anyVideo);
    // Na Vizualizaci potřebuje aspoň jeden vložený zdroj; na Tvorbě obsahu
    // pracuje se scénářem, takže je vždy dostupné.
    m_createBtn->setEnabled(m_mainTab == 1 || std::any_of(std::begin(m_panels), std::end(m_panels),
                                        [](const TotemSourcePanel *p) { return p->hasContent(); }));

    int64_t longest = 0;
    for (const TotemSourcePanel *panel : m_panels) {
        longest = std::max(longest, panel->durationMs());
    }
    m_seekSlider->setRange(0, static_cast<int>(longest));
    m_seekSlider->setValue(0);
    if (!anyVideo) {
        m_playPauseBtn->setText("▶ Přehrát");
    }
}

void LedShopfrontPage::onPlayPause() {
    // Videa ze všech ploch se přehrávají společně.
    const bool play = !anyPlaying();
    for (TotemSourcePanel *panel : m_panels) {
        if (play) {
            panel->play();
        } else {
            panel->pause();
        }
    }
    m_playPauseBtn->setText(play ? "⏸ Pozastavit" : "▶ Přehrát");
}

void LedShopfrontPage::onStop() {
    for (TotemSourcePanel *panel : m_panels) {
        panel->stop();
    }
    m_playPauseBtn->setText("▶ Přehrát");
}

void LedShopfrontPage::onCreateVisualization() {
    LedShopfrontWorker::Job job;
    QStringList sourcePaths;
    const bool fromScenarios = m_mainTab == 1;
    if (fromScenarios) {
        // Stejná kontrola jako před vytvořením komplexního videa — s chybami ve
        // scénářích se vizualizace nevytvoří.
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const QStringList errors = m_kontrola->errorMessages();
        QApplication::restoreOverrideCursor();
        if (!errors.isEmpty()) {
            showErrorsDialog(errors);
            return;
        }
        // Rychlá kontrolní vizualizace přímo ze scénářů (bez mezivideí): každá
        // část se skládá za běhu a rovnou vstupuje do skládání celé obrazovky.
        bool any = false;
        for (int part = 0; part < 3; ++part) {
            std::vector<ComplexBlock> blocks = complexBlocksFrom(m_scenarios[part], sourcePaths);
            if (blocks.empty()) continue;
            any = true;
            ComplexSettings partSettings;
            partSettings.spotRect = spotRectFor(part);
            partSettings.loadStill = qtStillLoader();
            // Pořadí zdrojů vizualizace: Levá, Pravá, Center = část 0, 1, 2.
            job.sources[static_cast<size_t>(part)].provider =
                std::make_shared<ScenarioFrameProvider>(std::move(blocks), std::move(partSettings));
        }
        if (!any) {
            QMessageBox::information(this, "LED Shopfront 31051", "Scénáře jsou prázdné — není z čeho vizualizaci vytvořit.");
            return;
        }
    }
    for (int i = 0; !fromScenarios && i < kSourceCount; ++i) {
        const TotemSourcePanel *panel = m_panels[i];
        if (!panel->hasContent()) {
            continue;
        }
        const QString path = panel->filePath();
        sourcePaths << path;
        LedShopfrontSource &source = job.sources[static_cast<size_t>(i)];
        if (panel->hasVideo()) {
            source.videoPath = path.toStdString();
            continue;
        }
        const QImage rgba = panel->sourceImage().convertToFormat(QImage::Format_RGBA8888);
        source.image.width = rgba.width();
        source.image.height = rgba.height();
        source.image.pixels.resize(static_cast<size_t>(rgba.width()) * rgba.height() * 4);
        for (int y = 0; y < rgba.height(); ++y) {
            std::memcpy(source.image.pixels.data() + static_cast<size_t>(y) * rgba.width() * 4,
                        rgba.constScanLine(y), static_cast<size_t>(rgba.width()) * 4);
        }
    }

    LedShopfrontSettings &settings = job.settings;
    settings.useH265 = m_codecCombo->currentIndex() == 1;
    settings.bitrateBps = kBitrateMbitValues[m_bitrateCombo->currentIndex()] * 1'000'000;

    // Výkon: Plný = bez omezení; Šetrný = polovina jader a nižší priorita;
    // Tichý = 2 vlákna a nejnižší priorita (na macOS úsporná jádra).
    const int cores = std::max(2, QThread::idealThreadCount());
    switch (m_performanceCombo->currentIndex()) {
    case 1:
        settings.encoderThreads = std::max(2, cores / 2);
        job.priority = PlatformThreadGuard::Priority::Throttled;
        break;
    case 2:
        settings.encoderThreads = 2;
        job.priority = PlatformThreadGuard::Priority::Background;
        break;
    default:
        break;
    }

    // 0 = Full, 1 = Scale to 1080px, 2 = Obojí
    const int resolution = m_resolutionCombo->currentIndex();
    const bool wantFull = resolution != 1;
    const bool wantScaled = resolution != 0;
    QString baseName = m_outputFileNameEdit->text().trimmed().isEmpty()
        ? QString(kDefaultOutputBaseName)
        : QFileInfo(m_outputFileNameEdit->text().trimmed()).completeBaseName();
    // Náhled scénářů má pevný název: Shopfront_vizualizace_dnešní datum.
    if (fromScenarios) baseName = "Shopfront_vizualizace_" + QDate::currentDate().toString("yyyy-MM-dd");

    // Při obou výstupech najednou se názvy liší příponou rozlišení; jediný
    // výstup nese holý název.
    struct Wanted { bool scaled; QString suffix; };
    std::vector<Wanted> wanted;
    if (wantFull) wanted.push_back({false, wantScaled ? "_full" : ""});
    if (wantScaled) wanted.push_back({true, wantFull ? "_1080px" : ""});

    QStringList reservedOutputs;
    for (const Wanted &w : wanted) {
        OutputPathResolver::Request request;
        request.outputDir = OutputLocations::pathForId(m_outputDirCombo->currentData().toString());
        request.fileName = baseName + w.suffix + ".mp4";
        request.policy = OutputPathResolver::ExistingFilePolicy::Rename;
        request.protectedSources = sourcePaths;
        request.reservedOutputs = reservedOutputs;
        const auto resolved = OutputPathResolver::resolve(request);
        if (resolved.isBlocking()) {
            QMessageBox::warning(this, "LED Shopfront 31051", resolved.message);
            return;
        }
        reservedOutputs << resolved.path;
        job.outputs.push_back({resolved.path.toStdString(), w.scaled});
    }

    // Přehrávání se na dobu kódování zastaví — dekódování videí běží
    // souběžně a přehrávač by ho zbytečně zpomaloval.
    onStop();
    m_createBtn->setEnabled(false);

    EncodeSession::Labels labels;
    labels.progressAction = "Vytvářím vizualizaci LED Shopfront";
    labels.dialogTitle = "LED Shopfront 31051";
    labels.historyTool = "LED Shopfront 31051";
    labels.itemsGenitive = "vizualizací";
    labels.singleDone = "Vizualizace vytvořena: %1";

    std::vector<LedShopfrontWorker::Job> jobs;
    jobs.push_back(std::move(job));
    EncodeSession::run<LedShopfrontWorker>(this, std::move(jobs), labels);

    updatePlaybackControls();
}

void LedShopfrontPage::onSaveContent() {
    const QString defaultPath = QDir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation))
        .filePath("Shopfront_scenar_" + QDate::currentDate().toString("yyyy-MM-dd") + ".json");
    const QString path = QFileDialog::getSaveFileName(this, "Uložit nastavení Tvorby obsahu", defaultPath,
                                                      "Nastavení Tvorby obsahu (*.json)");
    if (path.isEmpty()) return;

    QJsonObject scenarios;
    for (int i = 0; i < 3; ++i) scenarios[kScenarioNames[i]] = m_scenarios[i]->toJson();
    const QJsonObject root{{"format", kSaveFormat}, {"version", 1}, {"pool", m_pool->toJson()},
                           {"scenarios", scenarios}, {"encoding", m_kodovani->toJson()}};

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(root).toJson()) < 0 || !file.commit()) {
        QMessageBox::warning(this, "Uložit", "Soubor se nepodařilo uložit:\n" + file.errorString());
    }
}

void LedShopfrontPage::onLoadContent() {
    const QString startDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const QString path = QFileDialog::getOpenFileName(this, "Načíst nastavení Tvorby obsahu", startDir,
                                                      "Nastavení Tvorby obsahu (*.json)");
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "Načíst", "Soubor se nepodařilo otevřít:\n" + file.errorString());
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    const QJsonObject root = doc.object();
    if (doc.isNull() || root["format"].toString() != kSaveFormat) {
        QMessageBox::warning(this, "Načíst", "Soubor není uložené nastavení Tvorby obsahu.");
        return;
    }
    if (root["version"].toInt() > 1) {
        QMessageBox::warning(this, "Načíst", "Soubor je z novější verze aplikace, načíst ho nelze.");
        return;
    }
    // Celý soubor se ověří dřív, než se cokoli změní — neúplný nebo poškozený soubor
    // nesmí tiše smazat aktuální práci.
    QString error;
    if (!root["pool"].isArray() || !root["scenarios"].isObject() || !root["encoding"].isObject()) {
        error = "chybí pool, scénáře nebo nastavení kódování";
    } else {
        error = MediaPoolStore::validateJson(root["pool"].toArray());
        for (int i = 0; i < 3 && error.isEmpty(); ++i) {
            const QJsonValue part = root["scenarios"].toObject()[kScenarioNames[i]];
            error = part.isArray() ? ScenarioWidget::validateJson(part.toArray())
                                   : QString("chybí scénář %1").arg(kScenarioNames[i]);
        }
    }
    if (!error.isEmpty()) {
        QMessageBox::warning(this, "Načíst", "Soubor je poškozený nebo neúplný (" + error + "). Nic se nezměnilo.");
        return;
    }
    if (QMessageBox::question(this, "Načíst",
            "Načtením se nahradí aktuální scénáře, pool médií i nastavení kódování. Pokračovat?")
        != QMessageBox::Yes) {
        return;
    }

    m_pool->replaceFromJson(root["pool"].toArray());
    const QJsonObject scenarios = root["scenarios"].toObject();
    for (int i = 0; i < 3; ++i) m_scenarios[i]->fromJson(scenarios[kScenarioNames[i]].toArray());
    m_kodovani->fromJson(root["encoding"].toObject());
}

void LedShopfrontPage::startGuide() {
    auto *contentTabs = static_cast<SegmentedTabs *>(m_contentTabs);
    // Průvodce přepíná záložky a pool — po skončení se vrátí původní stav.
    const int originalMain = m_mainTabs->currentIndex();
    const int originalContent = contentTabs->currentIndex();
    const bool originalPool = m_poolBtn->isChecked();

    auto showContent = [this, contentTabs](int subTab) {
        return [this, contentTabs, subTab] {
            m_mainTabs->setCurrentIndex(1);
            contentTabs->setCurrentIndex(subTab);
        };
    };

    std::vector<GuideStep> steps;
    steps.push_back({.title = "LED Shopfront 31051",
        .text = "Karta slouží ke dvěma věcem: <b>vizualizace</b> (náhled, jak bude obsah vypadat na LED obrazovce "
                "kolem vstupu do prodejny) a <b>tvorba obsahu</b> (skládání scénářů a vytvoření výsledných videí "
                "pro levou a pravou část). Průvodce můžete kdykoli ukončit tlačítkem <b>Zavřít</b> nebo klávesou Esc."});
    steps.push_back({.title = "Dvě záložky",
        .text = "<b>Vizualizace</b> složí z vložených souborů pohled na celou obrazovku. "
                "<b>Tvorba obsahu</b> skládá scénáře a vytváří výsledná videa.",
        .target = [this] { return static_cast<QWidget *>(m_mainTabs->tabBar()); },
        .onEnter = [this] { m_mainTabs->setCurrentIndex(0); }});
    steps.push_back({.title = "Zdroje vizualizace",
        .text = "Do tří ploch <b>Levá – HDMI1</b>, <b>Pravá – HDMI2</b> a <b>Center – HDMI3</b> vložíte obrázek nebo "
                "video 3840×2160 px (tlačítkem <b>Vložit soubor</b> nebo přetažením). Videa se přehrávají společně.",
        .target = [this] { return static_cast<QWidget *>(m_panels[0]); }});
    steps.push_back({.title = "Nastavení výstupu",
        .text = "Kodek, rozlišení, datový tok, výkon (Plný, Šetrný, Tichý) a složka, kam se vizualizace uloží.",
        .target = [this] { return m_codecCombo->parentWidget(); }});
    steps.push_back({.title = "Vytvořit vizualizaci",
        .text = "Složí vložené zdroje do jednoho videa celé LED obrazovky. Prázdné plochy zůstanou černé.",
        .target = [this] { return m_createBtn->parentWidget(); }});
    steps.push_back({.title = "Tvorba obsahu",
        .text = "Tady vznikají <b>scénáře</b> — playlisty Pozadí a Spotů pro každou část obrazovky.",
        .target = [this] { return static_cast<QWidget *>(m_mainTabs->tabBar()); },
        .onEnter = showContent(0)});
    steps.push_back({.title = "Podkarty",
        .text = "<b>Levá</b>, <b>Pravá</b> a <b>Center</b> mají každá svůj scénář (Center bez Spotů). "
                "<b>Kontrola</b> je shrne a ověří, <b>Kódování</b> nastavuje výstupní soubory.",
        .target = [contentTabs] { return contentTabs->barWidget(); }});
    steps.push_back({.title = "Pool médií — tlačítko",
        .text = "Tlačítko <b>Pool médií</b> zobrazí nebo skryje seznam zdrojových souborů vpravo. "
                "Okno se kvůli němu rozšíří a zbytek zůstane na místě.",
        .target = [this] { return static_cast<QWidget *>(m_poolBtn); },
        .onEnter = [this] { m_poolBtn->setChecked(true); }});
    steps.push_back({.title = "Pool médií",
        .text = "Společný seznam videí a obrázků pro všechny scénáře. Soubory přidáte tlačítkem <b>Přidat</b> "
                "nebo přetažením, hledáte v nich a řadíte je. Najetím na miniaturu se video přehraje a ze "
                "seznamu je pak přetahujete do scénáře.",
        .target = [this] { return static_cast<QWidget *>(m_poolPanel); }});
    steps.push_back({.title = "Scénář",
        .text = "Scénář se skládá z <b>bloků</b>. Každý blok má jedno <b>Pozadí</b> (3840×2160 px) a řadu "
                "<b>Spotů</b> (1920×1080 nebo 1080×1920 px), které se přehrávají postupně. Soubory přetáhněte "
                "z poolu; pořadí Spotů měníte tažením, bloky tlačítky <b>+</b> a kopírováním. Spoty nesmí být "
                "delší než Pozadí.",
        .target = [this] { return static_cast<QWidget *>(m_scenarios[0]); },
        .onEnter = showContent(0)});
    steps.push_back({.title = "Kontrola",
        .text = "Společná časová osa všech tří částí (s názvy, nebo s miniaturami). Kliknutím na soubor ho "
                "označíte v poolu. Pod osou jsou kontroly: shodné délky, přesah Spotů a nedostupné soubory.",
        .target = [this] { return static_cast<QWidget *>(m_kontrola); },
        .onEnter = showContent(3)});
    steps.push_back({.title = "Kódování",
        .text = "Názvy výstupních souborů, kodek (H.264/H.265), datový tok, zvuk, výkon, složka a postup, "
                "když soubor stejného jména už existuje.",
        .target = [this] { return static_cast<QWidget *>(m_kodovani); },
        .onEnter = showContent(4)});
    steps.push_back({.title = "Vytvořit video",
        .text = "Nejdřív zkontroluje scénáře — při chybě je vypíše a nic nekóduje. Jinak postupně vytvoří "
                "4K videa pro jednotlivé části podle scénářů.",
        .target = [this] { return m_createContentBtn->parentWidget(); }});
    steps.push_back({.title = "Uložit a Načíst",
        .text = "<b>Uložit</b> zapíše scénáře, pool a nastavení kódování do souboru; <b>Načíst</b> je z něj vrátí "
                "(po potvrzení nahradí aktuální stav).",
        .target = [this] { return static_cast<QWidget *>(m_fileGroup); }});
    steps.push_back({.title = "Náhled ze scénářů",
        .text = "Na záložce Tvorba obsahu vytvoří <b>Vytvořit vizualizaci</b> náhled přímo ze scénářů "
                "(se stejnou kontrolou), aby šlo před kódováním vidět výsledek.",
        .target = [this] { return m_createBtn->parentWidget(); }});
    steps.push_back({.title = "To je vše",
        .text = "Podrobnosti najdete v <b>Nápovědě</b>; průvodce si můžete kdykoli pustit znovu.",
        .target = [this] { return m_helpBtn->parentWidget(); }});

    auto restore = [this, contentTabs, originalMain, originalContent, originalPool] {
        contentTabs->setCurrentIndex(originalContent);
        m_mainTabs->setCurrentIndex(originalMain);
        m_poolBtn->setChecked(originalPool);
    };
    auto *guide = new GuideOverlay(this, std::move(steps), restore);
    guide->start();
}

void LedShopfrontPage::updateCreateButtons(int tabIndex) {
    m_mainTab = tabIndex;
    // "Vytvořit vizualizaci" je na obou záložkách na stejném místě; na
    // Tvorbě obsahu je vedle něj ještě "Vytvořit video".
    m_createGroup->setVisible(true);
    m_createContentGroup->setVisible(tabIndex == 1);
    m_fileGroup->setVisible(tabIndex == 1);
    updatePlaybackControls();
}

void LedShopfrontPage::showErrorsDialog(const QStringList &errors) {
    QDialog dialog(this);
    dialog.setWindowTitle("Komplexní video — nejdřív vyřešte chyby");
    dialog.resize(640, 360);
    auto layout = new QVBoxLayout(&dialog);
    auto intro = new QLabel(
        "Komplexní video nelze vytvořit, dokud ve scénářích zůstávají chyby. "
        "Opravte je (viz karta Kontrola) a vytvoření spusťte znovu:", &dialog);
    intro->setWordWrap(true);
    layout->addWidget(intro);
    // Jen pro čtení, ale s výběrem a kopírováním textu.
    auto text = new QPlainTextEdit(&dialog);
    text->setReadOnly(true);
    text->setPlainText(errors.join("\n\n"));
    layout->addWidget(text, 1);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    layout->addWidget(buttons);
    dialog.exec();
}

void LedShopfrontPage::onCreateContentVideo() {
    // Kódovat se smí jen bez chyb ve scénářích i mezi nimi.
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QStringList errors = m_kontrola->errorMessages();
    QApplication::restoreOverrideCursor();
    if (!errors.isEmpty()) {
        showErrorsDialog(errors);
        return;
    }

    ComplexSettings settings;
    settings.useH265 = m_kodovani->useH265();
    settings.bitrateBps = m_kodovani->bitrateBps();
    settings.audioMode = m_kodovani->audioMode();
    settings.loadStill = qtStillLoader();
    PlatformThreadGuard::Priority priority = PlatformThreadGuard::Priority::Normal;
    const int cores = std::max(2, QThread::idealThreadCount());
    switch (m_kodovani->performanceIndex()) {
    case 1:
        settings.encoderThreads = std::max(2, cores / 2);
        priority = PlatformThreadGuard::Priority::Throttled;
        break;
    case 2:
        settings.encoderThreads = 2;
        priority = PlatformThreadGuard::Priority::Background;
        break;
    default:
        break;
    }

    std::vector<ComplexVideoWorker::Job> jobs;
    QStringList sourcePaths;
    for (int part = 0; part < 3; ++part) {
        ComplexVideoWorker::Job job;
        job.blocks = complexBlocksFrom(m_scenarios[part], sourcePaths);
        if (job.blocks.empty()) continue;
        job.settings = settings;
        job.settings.spotRect = spotRectFor(part);
        job.priority = priority;
        // Číslo části; skutečnou cestu výstupu doplní další krok.
        job.outputPath = QString::number(part);
        jobs.push_back(std::move(job));
    }
    if (jobs.empty()) {
        QMessageBox::information(this, "LED Shopfront 31051", "Scénáře jsou prázdné — není z čeho video vytvořit.");
        return;
    }

    // Cesty výstupů podle názvů a nastavení na kartě Kódování.
    QStringList reservedOutputs;
    for (auto &job : jobs) {
        const int part = job.outputPath.toInt();
        OutputPathResolver::Request request;
        request.outputDir = m_kodovani->outputDirectory();
        request.fileName = m_kodovani->outputName(part) + ".mp4";
        request.policy = m_kodovani->overwriteExisting() ? OutputPathResolver::ExistingFilePolicy::Overwrite
                                                         : OutputPathResolver::ExistingFilePolicy::Rename;
        request.protectedSources = sourcePaths;
        request.reservedOutputs = reservedOutputs;
        const auto resolved = OutputPathResolver::resolve(request);
        if (resolved.isBlocking()) {
            QMessageBox::warning(this, "LED Shopfront 31051", resolved.message);
            return;
        }
        reservedOutputs << resolved.path;
        job.outputPath = resolved.path;
    }

    onStop();
    m_createContentBtn->setEnabled(false);

    EncodeSession::Labels labels;
    labels.progressAction = "Vytvářím komplexní video";
    labels.dialogTitle = "LED Shopfront 31051";
    labels.historyTool = "LED Shopfront 31051";
    labels.itemsGenitive = "videí";
    labels.singleDone = "Video vytvořeno: %1";
    EncodeSession::run<ComplexVideoWorker>(this, std::move(jobs), labels);

    m_createContentBtn->setEnabled(true);
}

void LedShopfrontPage::showMissingFilesDialog() {
    const QStringList missing = m_pool->missingDescriptions();
    if (missing.isEmpty()) {
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle("Pool médií — nedostupné soubory");
    dialog.resize(640, 360);
    auto layout = new QVBoxLayout(&dialog);

    QString hint;
    if (m_pool->hasPermissionDenied()) {
        hint = "<br><br><b>" + MediaPoolStore::permissionHint().toHtmlEscaped() + "</b>";
    }
    auto intro = new QLabel(
        QString("Tyto soubory z poolu médií (%1) teď nejsou dostupné — mohou ležet na sdíleném disku, "
                "ke kterému nejste připojeni. V poolu zůstávají označené výstražnou ikonou; "
                "můžete je tam ponechat, nebo ručně odebrat tlačítkem „Odebrat vybrané\". "
                "Soubory uložené jen na OneDrive se dají stáhnout tlačítkem „Zkontrolovat znovu\" v poolu.")
            .arg(missing.size()) + hint, &dialog);
    intro->setTextFormat(Qt::RichText);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    // Jen pro čtení, ale s výběrem a kopírováním textu.
    auto text = new QPlainTextEdit(&dialog);
    text->setReadOnly(true);
    text->setPlainText(missing.join("\n\n"));
    layout->addWidget(text, 1);

    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    layout->addWidget(buttons);

    dialog.exec();
}

void LedShopfrontPage::setPoolVisible(bool visible) {
    QSettings().setValue(kSettingsPoolVisibleKey, visible);
    updatePoolDock();
}

// Pool je vidět jen v Tvorbě obsahu a když je tlačítko zapnuté; okno se o něj
// rozšiřuje, jen když je vidět.
void LedShopfrontPage::updatePoolDock() {
    const bool show = m_poolBtn->isChecked() && m_mainTabs->currentIndex() == 1;
    m_poolHost->setVisible(show);
    if (QWidget *dock = sideDock()) dock->setVisible(show);
    if (show) {
        expandWindowForPool();
    } else {
        shrinkWindowForPool();
    }
}

QWidget *LedShopfrontPage::sideDock() const {
    return window()->findChild<QWidget *>("sideDock");
}

LedShopfrontPage::~LedShopfrontPage() {
    // Pool je dítětem dokovacího sloupce hlavního okna, ne stránky.
    delete m_poolHost.data();
}

// Největší šířka poolu, se kterou se okno (základní šířka + pool + lišta) ještě
// vejde na obrazovku — jinak by levá část okna vyjela mimo ni.
int LedShopfrontPage::maxPoolWidth() const {
    QWidget *win = window();
    if (!win || !win->screen()) return kMaxPoolWidth;
    const int baseWidth = win->width() - m_windowExpandedBy;
    const int room = win->screen()->availableGeometry().width() - baseWidth - kHandleWidth;
    return std::clamp(room, kMinPoolWidth, kMaxPoolWidth);
}

// Rozšíří/zúží okno o `delta` px (kladné = rozšíří). Hlavní okno má pevnou šířku,
// takže se mění vždy přes setFixedWidth — i u zazoomovaného okna (výška je
// jediný rozměr, který jde měnit). Okno se při nedostatku místa posune doleva.
void LedShopfrontPage::growWindowBy(int delta) {
    QWidget *win = window();
    if (!win || delta == 0 || win->isFullScreen()) return;
    const QRect available = win->screen()->availableGeometry();
    const int newWidth = std::min(win->width() + delta, available.width());
    const int applied = newWidth - win->width();
    int x = win->x();
    if (x + newWidth > available.right() + 1) x = available.right() + 1 - newWidth;
    x = std::max(x, available.left());
    win->setFixedWidth(newWidth);
    win->setGeometry(x, win->y(), newWidth, win->height());
    m_windowExpandedBy = std::max(0, m_windowExpandedBy + applied);
}

void LedShopfrontPage::expandWindowForPool() {
    if (m_windowExpandedBy > 0) return;  // už rozšířeno
    // Pool se případně zúží, aby se okno vešlo na obrazovku.
    m_poolWidth = std::min(m_poolWidth, maxPoolWidth());
    m_poolPanel->setFixedWidth(m_poolWidth);
    growWindowBy(m_poolWidth + kHandleWidth);
}

void LedShopfrontPage::shrinkWindowForPool() {
    if (m_windowExpandedBy <= 0) return;
    growWindowBy(-m_windowExpandedBy);
    m_windowExpandedBy = 0;
}
