#include "TotemTestPage.hpp"
#include "GuideOverlay.hpp"
#include "HalfCropView.hpp"
#include "ImageDropWidget.hpp"
#include "ScrollToTopButton.hpp"
#include "SimpleSlider.hpp"
#include "ToolbarStyle.hpp"
#include "TotemSourcePanel.hpp"
#include "TotemTestHelpDialog.hpp"
#include "VideoPlayerWidget.hpp"
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QMimeData>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastTotemTest/directory";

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
}

TotemTestPage::TotemTestPage(QWidget *parent)
    : QWidget(parent)
{
    setAcceptDrops(true);
    createLayout();
    setupConnections();
}

void TotemTestPage::createLayout() {
    // Obsah uvnitř QScrollArea (stejný vzor jako Prozkoumat video) — náhledy
    // otočené na výšku se na nižší okno nevejdou.
    auto content = new QWidget;
    auto scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidget(content);

    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->addWidget(scrollArea);

    auto mainLayout = new QVBoxLayout(content);

    // Ovládací tlačítka — stejný vizuální styl jako ostatní karty.
    auto controlsLayout = new QHBoxLayout();
    controlsLayout->setSpacing(10);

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

    auto helpGroup = makeIsland(this);
    m_guideBtn = new QPushButton("🧭 Průvodce", this);
    m_guideBtn->setStyleSheet(groupBtnStyle);
    m_guideBtn->setToolTip("Interaktivní průvodce — krok za krokem ukáže, jak nástroj použít");
    islandLayout(helpGroup)->addWidget(m_guideBtn);
    m_helpBtn = new QPushButton("❓ Nápověda", this);
    m_helpBtn->setStyleSheet(groupBtnStyle);
    islandLayout(helpGroup)->addWidget(m_helpBtn);

    controlsLayout->addWidget(backGroup);
    controlsLayout->addWidget(divider);
    controlsLayout->addWidget(playbackGroup);
    controlsLayout->addStretch();
    controlsLayout->addWidget(helpGroup);
    mainLayout->addLayout(controlsLayout);

    // Dvě vstupní plochy vedle sebe.
    auto sourceRow = new QHBoxLayout();
    m_panels[0] = new TotemSourcePanel("Horní polovina", 1920, 1080, this);
    m_panels[1] = new TotemSourcePanel("Spodní polovina", 1920, 1080, this);
    sourceRow->addWidget(m_panels[0], 0, Qt::AlignTop);
    sourceRow->addSpacing(16);
    sourceRow->addWidget(m_panels[1], 0, Qt::AlignTop);
    sourceRow->addStretch(1);
    mainLayout->addLayout(sourceRow);

    // Společný posuvník pozice — řídí obě videa najednou.
    m_seekRow = new QWidget(this);
    auto seekLayout = new QHBoxLayout(m_seekRow);
    seekLayout->setContentsMargins(0, 0, 0, 0);
    m_seekSlider = new SimpleSlider(this);
    m_seekSlider->setRange(0, 0);
    m_seekSlider->setMinimumHeight(30);
    seekLayout->addWidget(new QLabel("Pozice:", this));
    seekLayout->addWidget(m_seekSlider, 1);
    mainLayout->addWidget(m_seekRow);
    m_seekRow->setVisible(false);

    // Náhledy — objeví se až po vložení prvního zdroje. Svisle bez mezery,
    // aby druhý zdroj plynule navazoval na první.
    m_viewsContainer = new QWidget(this);
    auto viewsLayout = new QGridLayout(m_viewsContainer);
    viewsLayout->setContentsMargins(0, 8, 0, 0);
    viewsLayout->setHorizontalSpacing(12);
    viewsLayout->setVerticalSpacing(0);

    const QString headingStyle = "font-size: 14px; font-weight: 700; margin-bottom: 4px;";
    auto visibleHeading = new QLabel("Viditelná část", this);
    visibleHeading->setStyleSheet(headingStyle);
    auto hiddenHeading = new QLabel("Neviditelná část", this);
    hiddenHeading->setStyleSheet(headingStyle);
    viewsLayout->addWidget(visibleHeading, 0, 0);
    viewsLayout->addWidget(hiddenHeading, 0, 1);

    for (int source = 0; source < kSourceCount; ++source) {
        m_views[source][0] = new HalfCropView(HalfCropView::Half::Top, "", this);
        m_views[source][1] = new HalfCropView(HalfCropView::Half::Bottom, "", this);
        viewsLayout->addWidget(m_views[source][0], source + 1, 0, Qt::AlignLeft);
        viewsLayout->addWidget(m_views[source][1], source + 1, 1, Qt::AlignLeft);
    }
    viewsLayout->setColumnStretch(2, 1);
    mainLayout->addWidget(m_viewsContainer);
    m_viewsContainer->setVisible(false);

    mainLayout->addStretch(1);
    updatePlaybackControls();

    new ScrollToTopButton(this, scrollArea);
}

void TotemTestPage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, &TotemTestPage::backRequested);
    connect(m_playPauseBtn, &QPushButton::clicked, this, &TotemTestPage::onPlayPause);
    connect(m_stopBtn, &QPushButton::clicked, this, &TotemTestPage::onStop);
    connect(m_helpBtn, &QPushButton::clicked, this, &TotemTestPage::onShowHelp);
    connect(m_guideBtn, &QPushButton::clicked, this, &TotemTestPage::startGuide);
    connect(m_seekSlider, &SimpleSlider::sliderMoved, this, [this](int timeMs) {
        for (TotemSourcePanel *panel : m_panels) {
            panel->seekToMs(timeMs);
        }
    });

    for (int source = 0; source < kSourceCount; ++source) {
        TotemSourcePanel *panel = m_panels[source];
        connect(panel, &TotemSourcePanel::openRequested, this, [this, panel] { onOpenFile(panel); });
        connect(panel, &TotemSourcePanel::frameChanged, this, [this, source](const QImage &frame) {
            m_views[source][0]->setSourceImage(frame);
            m_views[source][1]->setSourceImage(frame);
        });
        connect(panel, &TotemSourcePanel::contentChanged, this, [this] {
            updatePlaybackControls();
            updateViewsVisibility();
        });
        connect(panel, &TotemSourcePanel::positionChanged, this, [this](int64_t pos, double fps) {
            // Obě videa běží synchronně; popisek stačí podle toho, které se ozvalo.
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

void TotemTestPage::dragEnterEvent(QDragEnterEvent *event) {
    if (!firstSupportedPath(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    }
}

void TotemTestPage::dropEvent(QDropEvent *event) {
    const QString path = firstSupportedPath(event->mimeData());
    if (path.isEmpty()) {
        return;
    }
    event->acceptProposedAction();

    TotemSourcePanel *target = nullptr;
    for (TotemSourcePanel *panel : m_panels) {
        if (panel->rect().contains(panel->mapFrom(this, event->position().toPoint()))) {
            target = panel;
        }
    }
    if (!target) {
        target = m_panels[0]->hasContent() && !m_panels[1]->hasContent() ? m_panels[1] : m_panels[0];
    }
    target->openPath(path);
}

void TotemTestPage::onOpenFile(TotemSourcePanel *target) {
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

bool TotemTestPage::anyPlaying() const {
    for (const TotemSourcePanel *panel : m_panels) {
        if (panel->isPlaying()) {
            return true;
        }
    }
    return false;
}

void TotemTestPage::updatePlaybackControls() {
    const bool anyVideo = m_panels[0]->hasVideo() || m_panels[1]->hasVideo();
    m_playPauseBtn->setEnabled(anyVideo);
    m_stopBtn->setEnabled(anyVideo);
    m_seekRow->setVisible(anyVideo);
    m_seekSlider->setRange(0, static_cast<int>(std::max(m_panels[0]->durationMs(), m_panels[1]->durationMs())));
    m_seekSlider->setValue(0);
    if (!anyVideo) {
        m_playPauseBtn->setText("▶ Přehrát");
    }
}

void TotemTestPage::updateViewsVisibility() {
    // Řádek náhledů se ukáže jen u vloženého zdroje; druhý zdroj, když je
    // vložený, navazuje bez mezery.
    for (int source = 0; source < kSourceCount; ++source) {
        const bool has = m_panels[source]->hasContent();
        m_views[source][0]->setVisible(has);
        m_views[source][1]->setVisible(has);
    }
    m_viewsContainer->setVisible(m_panels[0]->hasContent() || m_panels[1]->hasContent());
}

void TotemTestPage::onPlayPause() {
    // Videa z obou ploch se přehrávají společně.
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

void TotemTestPage::onStop() {
    for (TotemSourcePanel *panel : m_panels) {
        panel->stop();
    }
    m_playPauseBtn->setText("▶ Přehrát");
}

void TotemTestPage::startGuide() {
    std::vector<GuideStep> steps;
    steps.push_back({.title = "Test spotu pro totem 31015",
        .text = "Nástroj ukáže, <b>co se z grafiky nebo videa zobrazí na totemu</b>. Zdroj o rozlišení "
                "1920×1080 px se rozdělí na <b>viditelnou</b> (horní) a <b>neviditelnou</b> (dolní) polovinu. "
                "Nic se neukládá ani nekóduje. Průvodce vás provede celým postupem — kdykoli ho můžete ukončit "
                "tlačítkem <b>Zavřít</b> nebo klávesou Esc."});
    steps.push_back({.title = "Vložte zdroj",
        .text = "Vložte <b>obrázek nebo video</b> o rozlišení přesně <b>1920×1080 px</b> do plochy "
                "<b>Horní polovina</b> — tlačítkem <b>Vložit soubor</b>, kliknutím do prázdné plochy, nebo "
                "přetažením souboru. Jiné rozlišení nástroj odmítne a napíše, jaké soubor skutečně má. "
                "Pokud vhodný soubor zrovna po ruce nemáte, můžete průvodce ukončit tlačítkem <b>Zavřít</b>.",
        .target = [this] { return static_cast<QWidget *>(m_panels[0]); },
        .ready = [this] { return m_panels[0]->hasContent() || m_panels[1]->hasContent(); },
        .waitHint = "Průvodce pokračuje sám, jakmile je vložený aspoň jeden zdroj.",
        .autoAdvance = true,
        .allowInteraction = true});
    steps.push_back({.title = "Druhá plocha",
        .text = "Do plochy <b>Spodní polovina</b> můžete vložit druhý zdroj, třeba spodní polovinu totemu. "
                "Stačí ale vložit jen jednu z ploch — druhá může zůstat prázdná.",
        .target = [this] { return static_cast<QWidget *>(m_panels[1]); },
        .allowInteraction = true});
    steps.push_back({.title = "Viditelná a neviditelná část",
        .text = "Pod plochami se zobrazí náhledy otočené o 90° doleva. Vlevo je <b>viditelná část</b> "
                "(horní polovina zdroje, 1920×540 px), vpravo <b>neviditelná část</b> (dolní polovina). "
                "Tak zkontrolujete, jestli se důležitý obsah neřeže na hranici mezi polovinami. "
                "Náhledy druhého zdroje navazují bez mezery pod náhledy prvního.",
        .target = [this] { return static_cast<QWidget *>(m_viewsContainer); }});
    steps.push_back({.title = "Posuvník pozice",
        .text = "U videa se zobrazí společný posuvník <b>Pozice</b>, který posouvá videa z obou ploch "
                "naráz na stejný snímek.",
        .target = [this] { return static_cast<QWidget *>(m_seekRow); }});
    steps.push_back({.title = "Přehrávání",
        .text = "Tlačítkem <b>Přehrát</b> se videa z obou ploch spustí společně (stejným tlačítkem je "
                "pozastavíte), <b>Zastavit</b> je zastaví a vrátí na začátek. U obrázků jsou tlačítka nedostupná.",
        .target = [this] { return m_playPauseBtn->parentWidget(); }});
    steps.push_back({.title = "To je vše",
        .text = "Podrobnosti najdete v <b>Nápovědě</b>, a průvodce si můžete kdykoli pustit znovu "
                "tlačítkem <b>Průvodce</b>.",
        .target = [this] { return m_helpBtn->parentWidget(); }});

    auto *guide = new GuideOverlay(this, std::move(steps));
    guide->start();
}

void TotemTestPage::onShowHelp() {
    TotemTestHelpDialog dlg(this);
    dlg.exec();
}
