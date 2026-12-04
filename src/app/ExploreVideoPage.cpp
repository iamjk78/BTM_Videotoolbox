#include "ExploreVideoPage.hpp"
#include "GuideOverlay.hpp"
#include "ToolbarStyle.hpp"
#include "VideoPlayerWidget.hpp"
#include "VideoAnalysisPanel.hpp"
#include "VideoExtraInfoPanel.hpp"
#include "ExploreVideoHelpDialog.hpp"
#include "SimpleSlider.hpp"
#include "FrameZoomDialog.hpp"
#include "OutputPathResolver.hpp"
#include "ScrollToTopButton.hpp"
#include "../core/VideoMetadata.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QFileDialog>
#include <QMessageBox>
#include <QScrollArea>
#include <QSettings>
#include <QFileInfo>
#include <QListWidget>
#include <QIcon>
#include <QPixmap>
#include <algorithm>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastVideo/directory";
}

ExploreVideoPage::ExploreVideoPage(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
    setupConnections();
}

void ExploreVideoPage::createLayout() {
    // Stejný vzor jako ComparisonPage — obsah uvnitř QScrollArea.
    auto content = new QWidget;
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setWidget(content);

    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->addWidget(m_scrollArea);

    auto mainLayout = new QVBoxLayout(content);

    // Ovládací tlačítka — stejný vizuální styl jako ComparisonPage
    // (konzistence napříč appkou).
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

    // Stejný "ostrůvek" (bordovaná pilulka) jako u ostatních karet — i
    // když je tlačítko samo, vzhled musí sedět (viz VideoToH26xPage).
    auto openGroup = makeIsland(this);
    auto openGroupLayout = islandLayout(openGroup);

    m_openBtn = new QPushButton("📁 Otevřít videa", this);
    m_openBtn->setStyleSheet(groupBtnStyle);
    openGroupLayout->addWidget(m_openBtn);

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

    controlsLayout->addWidget(backGroup);
    controlsLayout->addWidget(divider);
    controlsLayout->addWidget(openGroup);
    controlsLayout->addWidget(playbackGroup);
    controlsLayout->addStretch();
    controlsLayout->addWidget(helpGroup);

    mainLayout->addLayout(controlsLayout);

    // Video a jeho metadata vedle sebe — stejný vzor jako u ostatních
    // karet (video/obrázek má pevnou velikost 16:9, řádek proto nemá
    // dostávat navíc stretch, viz VideoPlayerWidget/ImageDropWidget).
    auto contentLayout = new QHBoxLayout();

    m_player = new VideoPlayerWidget(this);
    // Jen tahle karta potřebuje doplňkové informace (GOP/CFR, profil/
    // level, barevný prostor…) — u ostatních nástrojů (Porovnání videí)
    // by appka zjišťovala něco navíc, co vůbec nezobrazují.
    m_player->setAnalyzeExtendedInfo(true);
    m_metadata = new VideoAnalysisPanel(this);

    contentLayout->addWidget(m_player, 0, Qt::AlignTop);
    contentLayout->addWidget(m_metadata, 1);

    mainLayout->addLayout(contentLayout);
    // Doleva — dokud je m_metadata skrytý (žádné video), QHBoxLayout by
    // jinak jediný viditelný prvek (přehrávač) vycentroval doprostřed
    // řádku místo aby zůstal na stejné pozici jako náhled obrázku/levé
    // video na ostatních kartách.
    mainLayout->setAlignment(contentLayout, Qt::AlignLeft);

    // Seek slider — hned pod náhledem (ne až pod seznamem vložených
    // videí), skrytý, dokud není video načtené (viz metadataLoaded
    // v setupConnections()), stejný vzor jako ComparisonPage.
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

    // Seznam přidaných videí — klik na položku ji zobrazí v náhledu a
    // přepočítá informace pro ten konkrétní soubor. Žádné nastavení ani
    // fronta (na rozdíl od dávkových nástrojů appky) — čistý prohlížeč.
    m_sourceListContainer = new QWidget(content);
    auto sourceListLayout = new QVBoxLayout(m_sourceListContainer);
    sourceListLayout->setContentsMargins(0, 0, 0, 0);
    sourceListLayout->addWidget(new QLabel(
        "Vložená videa (klik na položku zobrazí jeho informace)", this));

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

    // Doplňkové informace — pod sliderem, odděleně od základních polí
    // nad ním (viz VideoAnalysisPanel vs. VideoExtraInfoPanel).
    m_extraInfoHeading = new QLabel("Doplňkové informace", this);
    m_extraInfoHeading->setStyleSheet("font-size: 14px; font-weight: 700; margin-top: 12px;");
    mainLayout->addWidget(m_extraInfoHeading);

    m_extraInfo = new VideoExtraInfoPanel(this);
    mainLayout->addWidget(m_extraInfo);

    mainLayout->addStretch(1);

    // Dokud není video načtené, informace nemá smysl zobrazovat — objeví
    // se až po úspěšném načtení (viz metadataLoaded v setupConnections()).
    m_metadata->setVisible(false);
    m_extraInfoHeading->setVisible(false);
    m_extraInfo->setVisible(false);

    new ScrollToTopButton(this, m_scrollArea);
}

void ExploreVideoPage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, &ExploreVideoPage::backRequested);
    connect(m_openBtn, &QPushButton::clicked, this, &ExploreVideoPage::onAddVideos);
    connect(m_playPauseBtn, &QPushButton::clicked, this, &ExploreVideoPage::onPlayPause);
    connect(m_stopBtn, &QPushButton::clicked, this, &ExploreVideoPage::onStop);
    connect(m_helpBtn, &QPushButton::clicked, this, &ExploreVideoPage::onShowHelp);
    connect(m_guideBtn, &QPushButton::clicked, this, &ExploreVideoPage::startGuide);
    connect(m_removeSourceBtn, &QPushButton::clicked, this, &ExploreVideoPage::onRemoveSelectedSource);
    connect(m_sourceList, &QListWidget::itemClicked, this, &ExploreVideoPage::onSourceRowClicked);

    // Klik na plochu přehrávače: bez videa → otevřít soubor, s videem →
    // zvětšit aktuálně zobrazený frame (stejný vzor jako ComparisonPage).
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

    connect(m_player, &VideoPlayerWidget::metadataLoaded,
            this, [this](const VideoMetadata &m) {
                m_metadata->setMetadata(m);
                m_extraInfo->setMetadata(m);
                m_metadata->setVisible(true);
                m_extraInfoHeading->setVisible(true);
                m_extraInfo->setVisible(true);
                m_seekRow->setVisible(true);
                if (m.durationMs > 0) {
                    m_seekSlider->setRange(0, static_cast<int>(m.durationMs));
                }
            });

    connect(m_player, &VideoPlayerWidget::errorOccurred,
            this, [this](const QString &e) {
                QMessageBox::warning(this, "Chyba — video", e);
                openNextPendingPath();
            });

    connect(m_player, &VideoPlayerWidget::unusualCodecWarning,
            this, [this](const QString &codec) {
                QMessageBox::information(this, "Neobvyklý kodek",
                    QString("Video používá neobvyklý kodek (%1) — může dělat "
                            "problémy v CMS/mediaplayerech.").arg(codec));
            });

    connect(m_player, &VideoPlayerWidget::playbackFinished,
            this, [this] {
                m_playPauseBtn->setText("▶ Přehrát");
                m_isPlaying = false;
            });

    connect(m_player, &VideoPlayerWidget::videoOpened, this, [this] {
        const VideoMetadata meta = m_player->metadata();
        const QString path = QString::fromStdString(meta.filePath);

        // Klik na už přidanou položku v seznamu znovu otevře stejnou cestu
        // do náhledu (jen přehrání), nesmí se ale přidat podruhé.
        const bool alreadyPresent = std::any_of(m_sources.begin(), m_sources.end(),
            [&](const ExploreSource &s) { return OutputPathResolver::samePath(s.path, path); });

        if (!alreadyPresent) {
            ExploreSource src;
            src.path = path;
            src.meta = meta;
            src.thumbnail = m_player->currentFrameImage().scaled(
                64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            m_sources.push_back(std::move(src));
            refreshSourceList();
            m_sourceListContainer->setVisible(true);
            QSettings().setValue(kSettingsLastDirectoryKey, QFileInfo(path).absolutePath());
        }

        m_playPauseBtn->setEnabled(true);
        m_stopBtn->setEnabled(true);
        openNextPendingPath();
    });

    // Seek slider — pracuje s časem (ms), stejně jako v ComparisonPage.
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
}

void ExploreVideoPage::onAddVideos() {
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

void ExploreVideoPage::openNextPendingPath() {
    openNextPendingVideo(m_pendingAddPaths, m_player);
}

void ExploreVideoPage::refreshSourceList() {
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

void ExploreVideoPage::onSourceRowClicked(QListWidgetItem *item) {
    const int row = m_sourceList->row(item);
    if (row < 0 || static_cast<size_t>(row) >= m_sources.size()) {
        return;
    }
    m_player->openVideo(m_sources[static_cast<size_t>(row)].path.toStdString());
}

void ExploreVideoPage::onRemoveSelectedSource() {
    const int row = m_sourceList->currentRow();
    if (row < 0 || static_cast<size_t>(row) >= m_sources.size()) {
        return;
    }
    m_sources.erase(m_sources.begin() + row);

    if (m_sources.empty()) {
        m_sourceListContainer->setVisible(false);
        return;
    }
    refreshSourceList();
}

void ExploreVideoPage::onPlayPause() {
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

void ExploreVideoPage::onStop() {
    m_player->pause();
    m_player->seekToMs(0);
    m_playPauseBtn->setText("▶ Přehrát");
    m_isPlaying = false;
}

void ExploreVideoPage::startGuide() {
    std::vector<GuideStep> steps;
    steps.push_back({.title = "Prozkoumat video",
        .text = "Nástroj <b>načte video, přehraje ho a ukáže jeho technické informace</b> — "
                "rozlišení, kodek, bitrate, snímkování a další. Hodí se k rychlému ověření, jestli je soubor "
                "vhodný pro CMS a mediaplayery. Nic se nemění ani neukládá, jde jen o prohlížení. "
                "Průvodce vás provede celým postupem — kdykoli ho můžete ukončit tlačítkem "
                "<b>Zavřít</b> nebo klávesou Esc."});
    steps.push_back({.title = "Otevření videí",
        .text = "Videa přidáte tlačítkem <b>Otevřít videa</b> (jde vybrat víc souborů najednou) "
                "nebo je přetáhnete myší do plochy náhledu.",
        .target = [this] { return static_cast<QWidget *>(m_openBtn); }});
    steps.push_back({.title = "Vložte video",
        .text = "Vložte do plochy náhledu aspoň jedno video — kliknutím do plochy, nebo přetažením souboru. "
                "Pokud video zrovna po ruce nemáte, můžete průvodce ukončit tlačítkem <b>Zavřít</b>.",
        .target = [this] { return static_cast<QWidget *>(m_player); },
        .ready = [this] { return m_player->hasVideo(); },
        .waitHint = "Průvodce pokračuje sám, jakmile je video načtené.",
        .autoAdvance = true,
        .allowInteraction = true});
    steps.push_back({.title = "Základní informace",
        .text = "Vedle náhledu jsou základní údaje o videu: <b>rozlišení</b>, <b>poměr stran</b>, "
                "<b>délka</b>, <b>FPS</b>, <b>kodek</b>, <b>bitrate</b> a přítomnost <b>zvuku</b>. "
                "Nápověda u každého uvádí doporučenou hodnotu pro CMS.",
        .target = [this] { return static_cast<QWidget *>(m_metadata); }});
    steps.push_back({.title = "Seznam vložených videí",
        .text = "Tady jsou všechna vložená videa. <b>Kliknutím na položku</b> se video zobrazí v náhledu "
                "a přepočítají se informace pro ten konkrétní soubor. Tlačítkem <b>Odebrat vybrané</b> "
                "nepotřebné video ze seznamu vyřadíte.",
        .target = [this] { return static_cast<QWidget *>(m_sourceListContainer); }});
    steps.push_back({.title = "Posuvník pozice",
        .text = "Posuvníkem <b>Pozice</b> přeskočíte na libovolné místo videa. Zobrazuje se u něj "
                "aktuální číslo snímku a čas.",
        .target = [this] { return static_cast<QWidget *>(m_seekRow); }});
    steps.push_back({.title = "Přehrávání",
        .text = "Tlačítkem <b>Přehrát</b> video spustíte (stejným tlačítkem ho pozastavíte), "
                "<b>Zastavit</b> ho zastaví a vrátí na začátek.",
        .target = [this] { return m_playPauseBtn->parentWidget(); }});
    steps.push_back({.title = "Zvětšení snímku",
        .text = "Kliknutím do plochy náhledu s načteným videem se aktuální snímek zobrazí zvětšený.",
        .target = [this] { return static_cast<QWidget *>(m_player); }});
    steps.push_back({.title = "Doplňkové informace",
        .text = "Pod posuvníkem jsou podrobnější údaje: <b>CFR/VFR</b>, <b>GOP</b>, <b>profil a level</b>, "
                "<b>B-snímky</b>, <b>pixel formát</b>, <b>barevný prostor</b>, <b>rotace</b>, <b>faststart</b> "
                "a další. U volných metadat (autor, program) platí, že se zobrazí jen ta, která soubor obsahuje.",
        .target = [this] { return static_cast<QWidget *>(m_extraInfo); }});
    steps.push_back({.title = "To je vše",
        .text = "Podrobný slovníček všech údajů s doporučenými hodnotami najdete v <b>Nápovědě</b>, "
                "a průvodce si můžete kdykoli pustit znovu tlačítkem <b>Průvodce</b>.",
        .target = [this] { return m_helpBtn->parentWidget(); }});

    auto *guide = new GuideOverlay(this, std::move(steps));
    guide->start();
}

void ExploreVideoPage::onShowHelp() {
    ExploreVideoHelpDialog dlg(this);
    dlg.exec();
}
