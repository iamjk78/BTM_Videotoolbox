#include "ComparisonPage.hpp"
#include "GuideOverlay.hpp"
#include "ToolbarStyle.hpp"
#include "VideoPlayerWidget.hpp"
#include "MetadataPanel.hpp"
#include "ComparisonPanel.hpp"
#include "SimpleSlider.hpp"
#include "HelpDialog.hpp"
#include "FrameZoomDialog.hpp"
#include "ScrollToTopButton.hpp"
#include "../core/ComparisonEngine.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QFileDialog>
#include <QProgressDialog>
#include <QApplication>
#include <QMessageBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QFileInfo>
#include <QTimer>
#include <new>

namespace {
constexpr const char *kSettingsLastDirectoryKey = "lastVideo/directory";
}

ComparisonPage::ComparisonPage(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
    setupConnections();
    updatePlaybackControlsState();  // bez videí: přehrávání i porovnání zakázané
}

void ComparisonPage::createLayout() {
    // Veškerý obsah je uvnitř QScrollArea → na menších obrazovkách se objeví
    // svislý scrollbar a dá se odscrollovat dolů (náhledy rozdílů).
    auto content = new QWidget;
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setWidget(content);

    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->addWidget(m_scrollArea);

    auto mainLayout = new QVBoxLayout(content);

    // Ovládací tlačítka — vizuální váha odpovídá důležitosti akce: "Porovnat"
    // je jediné plně barevné (primární) tlačítko, související akce jsou
    // seskupené do "pilulek" (otevírání videí / přehrávání), vedlejší
    // navigace (Zpět, Nápověda) je tichá. Všechna tlačítka mají stejnou
    // výšku/odsazení/styl textu — liší se jen barvou podle role, ne velikostí.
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

    auto openGroup = makeIsland(this);
    auto openGroupLayout = islandLayout(openGroup);

    m_openLeftBtn = new QPushButton("📁 Levé video", this);
    m_openRightBtn = new QPushButton("📁 Pravé video", this);
    m_openLeftBtn->setStyleSheet(groupBtnStyle);
    m_openRightBtn->setStyleSheet(groupBtnStyle);
    openGroupLayout->addWidget(m_openLeftBtn);
    openGroupLayout->addWidget(m_openRightBtn);

    auto playbackGroup = makeIsland(this);
    auto playbackGroupLayout = islandLayout(playbackGroup);

    m_playPauseBtn = new QPushButton("▶ Přehrát", this);
    m_stopBtn = new QPushButton("⏹ Zastavit", this);
    m_playPauseBtn->setStyleSheet(compactBtnStyle);
    m_stopBtn->setStyleSheet(compactStopBtnStyle);
    playbackGroupLayout->addWidget(m_playPauseBtn);
    playbackGroupLayout->addWidget(m_stopBtn);

    m_compareBtn = new QPushButton("🔍 Porovnat", this);
    m_compareBtn->setStyleSheet(primaryBtnStyle);

    auto primaryGroup = makeIsland(this, primaryGroupFrameStyle);
    auto primaryGroupLayout = islandLayout(primaryGroup);
    primaryGroupLayout->addWidget(m_compareBtn);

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
    controlsLayout->addWidget(primaryGroup);
    controlsLayout->addStretch();
    controlsLayout->addWidget(helpGroup);

    mainLayout->addLayout(controlsLayout);

    // Video přehrávače vedle sebe. Oba mají pevnou velikost (16:9, viz
    // VideoPlayerWidget), takže tenhle řádek už nemá dostávat podíl navíc
    // volného místa (stretch 0) — jinak by se pevně velké widgety uvnitř
    // vyšší buňky vycentrovaly jinak, než kde přesně začíná stejně pevný
    // náhled obrázku na kartě "Obrázek na video".
    auto playersLayout = new QHBoxLayout();

    m_playerLeft = new VideoPlayerWidget(this);
    m_playerRight = new VideoPlayerWidget(this);

    playersLayout->addWidget(m_playerLeft, 0, Qt::AlignTop);
    playersLayout->addWidget(m_playerRight, 0, Qt::AlignTop);
    playersLayout->addStretch();  // dvojice přehrávačů drží vlevo, nerozpíná se

    mainLayout->addLayout(playersLayout);
    // Doleva — stejná pozice náhledu jako na ostatních kartách; bez tohohle
    // by se pevně velké přehrávače v širším řádku vycentrovaly doprostřed.
    mainLayout->setAlignment(playersLayout, Qt::AlignLeft);

    // Metadata panely — každý se zobrazí až po načtení svého videa.
    // retainSizeWhenHidden: skrytý panel si drží místo, takže druhý
    // zůstane přesně pod svým přehrávačem a "nepřeskočí" doleva.
    auto metadataLayout = new QHBoxLayout();

    m_metadataLeft = new MetadataPanel(this);
    m_metadataRight = new MetadataPanel(this);
    for (MetadataPanel *panel : {m_metadataLeft, m_metadataRight}) {
        QSizePolicy sp = panel->sizePolicy();
        sp.setRetainSizeWhenHidden(true);
        panel->setSizePolicy(sp);
        panel->setVisible(false);
    }

    metadataLayout->addWidget(m_metadataLeft, 1);
    metadataLayout->addWidget(m_metadataRight, 1);

    mainLayout->addLayout(metadataLayout);

    // Seek slider — vlastní implementace bez Qt slider problémů. Celý řádek
    // (popisek i posuvník) je v kontejneru, aby se dal skrýt najednou;
    // bez načteného videa nemá smysl.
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

    m_comparisonPanel = new ComparisonPanel(this);
    mainLayout->addWidget(m_comparisonPanel, 1);
    m_comparisonPanel->setVisible(false);  // až po dokončeném porovnání

    // Dokud je panel výsledků skrytý, musí zbylé volné místo něco pohltit —
    // jinak by se řádky nad ním roztáhly po výšce okna.
    mainLayout->addStretch(1);

    // Plovoucí tlačítko "nahoru" — objeví se, jen když je stránka posunutá
    // dolů natolik, že horní lišta s tlačítky není celá vidět.
    new ScrollToTopButton(this, m_scrollArea);
}

void ComparisonPage::setupConnections() {
    connect(m_backBtn, &QPushButton::clicked, this, &ComparisonPage::backRequested);
    connect(m_openLeftBtn, &QPushButton::clicked, this, &ComparisonPage::onOpenLeftVideo);
    connect(m_openRightBtn, &QPushButton::clicked, this, &ComparisonPage::onOpenRightVideo);
    connect(m_playPauseBtn, &QPushButton::clicked, this, &ComparisonPage::onPlayPause);
    connect(m_stopBtn, &QPushButton::clicked, this, &ComparisonPage::onStop);
    connect(m_compareBtn, &QPushButton::clicked, this, &ComparisonPage::onCompare);
    connect(m_helpBtn, &QPushButton::clicked, this, &ComparisonPage::onShowHelp);
    connect(m_guideBtn, &QPushButton::clicked, this, &ComparisonPage::startGuide);

    // Klik na plochu přehrávače: bez videa → otevřít soubor (stejně jako
    // tlačítko), s videem → zvětšit aktuálně zobrazený frame.
    connect(m_playerLeft, &VideoPlayerWidget::clicked, this, [this] {
        if (!m_playerLeft->hasVideo()) {
            onOpenLeftVideo();
            return;
        }
        auto dlg = new FrameZoomDialog(m_playerLeft->currentFrameImage(),
                                       "Zoom — Levé video", this);
        dlg->exec();
        delete dlg;
    });
    connect(m_playerRight, &VideoPlayerWidget::clicked, this, [this] {
        if (!m_playerRight->hasVideo()) {
            onOpenRightVideo();
            return;
        }
        auto dlg = new FrameZoomDialog(m_playerRight->currentFrameImage(),
                                       "Zoom — Pravé video", this);
        dlg->exec();
        delete dlg;
    });

    // Metadata → panely (+ zvýraznění odlišných hodnot mezi videi)
    connect(m_playerLeft, &VideoPlayerWidget::metadataLoaded,
            this, [this](const VideoMetadata &m) {
                m_metadataLeft->setMetadata(m);
                m_metadataLeft->setVisible(true);
                updateMetadataMismatch();
            });
    connect(m_playerRight, &VideoPlayerWidget::metadataLoaded,
            this, [this](const VideoMetadata &m) {
                m_metadataRight->setMetadata(m);
                m_metadataRight->setVisible(true);
                updateMetadataMismatch();
            });

    // Chybové hlášky
    connect(m_playerLeft, &VideoPlayerWidget::errorOccurred,
            this, [this](const QString &e) {
                updatePlaybackControlsState();  // načtení selhalo — video není
                QMessageBox::warning(this, "Chyba — levé video", e);
            });
    connect(m_playerRight, &VideoPlayerWidget::errorOccurred,
            this, [this](const QString &e) {
                updatePlaybackControlsState();
                QMessageBox::warning(this, "Chyba — pravé video", e);
            });

    connect(m_playerLeft, &VideoPlayerWidget::unusualCodecWarning,
            this, [this](const QString &codec) {
                QMessageBox::information(this, "Neobvyklý kodek",
                    QString("Video používá neobvyklý kodek (%1) — může dělat "
                            "problémy v CMS/mediaplayerech.").arg(codec));
            });
    connect(m_playerRight, &VideoPlayerWidget::unusualCodecWarning,
            this, [this](const QString &codec) {
                QMessageBox::information(this, "Neobvyklý kodek",
                    QString("Video používá neobvyklý kodek (%1) — může dělat "
                            "problémy v CMS/mediaplayerech.").arg(codec));
            });

    // Synchronizace přehrávání — když se jedno video skončí, zastavíme i druhé
    connect(m_playerLeft, &VideoPlayerWidget::playbackFinished,
            this, [this] {
                m_playerRight->pause();
                m_playPauseBtn->setText("▶ Přehrát");
                m_isPlaying = false;
            });
    connect(m_playerRight, &VideoPlayerWidget::playbackFinished,
            this, [this] {
                m_playerLeft->pause();
                m_playPauseBtn->setText("▶ Přehrát");
                m_isPlaying = false;
            });

    // Když se video začíná otevírat (i drag&drop) → vyčisti staré výsledky
    connect(m_playerLeft, &VideoPlayerWidget::videoOpening,
            this, [this] { m_comparisonPanel->clear(); onAnyLoadStarted(); });
    connect(m_playerRight, &VideoPlayerWidget::videoOpening,
            this, [this] { m_comparisonPanel->clear(); onAnyLoadStarted(); });

    // Zapamatovat složku naposledy otevřeného videa (dialog i drag&drop —
    // obojí se sbíhá do VideoPlayerWidget::openVideo(), který emituje
    // videoOpened()) — příště se dialog "Otevřít video" otevře rovnou v ní.
    // Samotné soubory se NEpamatují, jen složka.
    connect(m_playerLeft, &VideoPlayerWidget::videoOpened, this, [this] {
        QSettings().setValue(kSettingsLastDirectoryKey,
            QFileInfo(QString::fromStdString(m_playerLeft->metadata().filePath)).absolutePath());
        updatePlaybackControlsState();
        resetSeekSlider();
    });
    connect(m_playerRight, &VideoPlayerWidget::videoOpened, this, [this] {
        QSettings().setValue(kSettingsLastDirectoryKey,
            QFileInfo(QString::fromStdString(m_playerRight->metadata().filePath)).absolutePath());
        updatePlaybackControlsState();
        resetSeekSlider();
    });

    // Teprve tohle je spolehlivý okamžik, kdy vlákno na pozadí doopravdy
    // skončilo (na rozdíl od videoOpened/errorOccurred výš, které přijdou
    // dřív) — až pak je bezpečné zkusit zobrazit nativní dialog pro výběr
    // souboru, viz onAnyLoadFinished()/onOpenLeftVideo()/onOpenRightVideo().
    connect(m_playerLeft, &VideoPlayerWidget::backgroundWorkFinished, this, &ComparisonPage::onAnyLoadFinished);
    connect(m_playerRight, &VideoPlayerWidget::backgroundWorkFinished, this, &ComparisonPage::onAnyLoadFinished);

    // Seek slider — pracuje s časem (ms), nikoli framy
    // Tím se vždy posunuje hladce po celé délce videa, bez ohledu na počet frameů
    connect(m_playerLeft, &VideoPlayerWidget::metadataLoaded,
            this, [this](const VideoMetadata &m) {
                if (m.durationMs > 0) {
                    m_seekSlider->setRange(0, static_cast<int>(m.durationMs));
                }
            });
    connect(m_playerLeft, &VideoPlayerWidget::positionChanged,
            this, [this](int64_t pos) {
                m_seekSlider->blockSignals(true);
                m_seekSlider->setValue(static_cast<int>(pos));
                m_seekSlider->blockSignals(false);

                // Aktualizuj text v slideru s aktuálním frame a časem
                const VideoMetadata m = m_playerLeft->metadata();
                if (m.fps > 0) {
                    int frameNum = static_cast<int>(pos * m.fps / 1000.0 + 0.5) + 1;  // +1 (počítání od 1)
                    double seconds = pos / 1000.0;
                    QString infoText = QString("Snímek: %1, Čas: %2 sekund")
                        .arg(frameNum)
                        .arg(seconds, 0, 'f', 2);  // 2 desetinná místa
                    m_seekSlider->setInfoText(infoText);
                }
            });
    // Slider — jakákoli změna hodnoty → seek (přímo ms)
    connect(m_seekSlider, &SimpleSlider::sliderMoved,
            this, [this](int timeMs) {
                m_playerLeft->seekToMs(static_cast<int64_t>(timeMs));
                m_playerRight->seekToMs(static_cast<int64_t>(timeMs));
            });
}

void ComparisonPage::updateMetadataMismatch() {
    // Zvýrazňujeme jen když jsou načtena obě videa — jinak není co porovnávat.
    if (!m_playerLeft->hasVideo() || !m_playerRight->hasVideo()) {
        m_metadataLeft->setMismatch(false, false, false, false, false);
        m_metadataRight->setMismatch(false, false, false, false, false);
        return;
    }

    const VideoMetadata l = m_playerLeft->metadata();
    const VideoMetadata r = m_playerRight->metadata();

    // Porovnáváme zobrazené hodnoty, aby zvýraznění odpovídalo tomu, co uživatel v panelu vidí.
    bool resolutionDiff = l.resolutionString() != r.resolutionString();
    bool durationDiff = l.durationSecondsString() != r.durationSecondsString() ||
                        l.frameCount() != r.frameCount();
    bool fpsDiff = QString::number(l.fps, 'f', 2) != QString::number(r.fps, 'f', 2);
    bool codecDiff = l.videoCodec != r.videoCodec;
    bool audioDiff = l.hasAudio() != r.hasAudio();

    m_metadataLeft->setMismatch(resolutionDiff, durationDiff, fpsDiff, codecDiff, audioDiff);
    m_metadataRight->setMismatch(resolutionDiff, durationDiff, fpsDiff, codecDiff, audioDiff);
}

void ComparisonPage::onAnyLoadStarted() {
    ++m_loadingCount;
}

void ComparisonPage::onAnyLoadFinished() {
    if (m_loadingCount > 0) {
        --m_loadingCount;
    }
    if (m_loadingCount == 0 && m_pendingOpenSlot != PendingSlot::None) {
        const PendingSlot slot = m_pendingOpenSlot;
        m_pendingOpenSlot = PendingSlot::None;
        // Malé zpoždění — i po QThread::finished může chvíli trvat, než
        // se vlákno na úrovni OS doopravdy uvolní, a nativní dialog pro
        // výběr souboru se do té doby nemusí spolehlivě zobrazit.
        QTimer::singleShot(200, this, [this, slot]() {
            if (slot == PendingSlot::Left) {
                onOpenLeftVideo();
            } else {
                onOpenRightVideo();
            }
        });
    }
}

void ComparisonPage::onOpenLeftVideo() {
    // Nativní dialog pro výběr souboru se nespolehlivě neotevře, pokud
    // právě běží načítání videa na pozadí — klik si appka jen zapamatuje
    // a doopravdy spustí, jakmile doběhne (viz onAnyLoadFinished()).
    if (m_loadingCount > 0) {
        m_pendingOpenSlot = PendingSlot::Left;
        return;
    }

    const QString startDir = QSettings().value(kSettingsLastDirectoryKey).toString();
    // parent = nullptr — s rodičovským oknem Qt/Cocoa nativní panel
    // vysouvá jako "sheet" připojený k oknu appky; jeho zavírací animace
    // krátce po výběru souboru blokuje vstup do celého okna appky na
    // úrovni OS (dřív, než se k tomu Qt vůbec dostane) — samostatné okno
    // bez rodiče tenhle zámek obchází, pořád jde o nativní Finder.
    QString filePath = QFileDialog::getOpenFileName(nullptr,
        "Vybrat levé video", startDir,
        "Video (*.mp4 *.mkv *.avi *.webm *.mov);;Všechny (*)");

    if (!filePath.isEmpty()) {
        m_playerLeft->openVideo(filePath.toStdString());
        m_comparisonPanel->clear();
        m_comparisonPanel->setVisible(false);
    }
}

void ComparisonPage::onOpenRightVideo() {
    if (m_loadingCount > 0) {
        m_pendingOpenSlot = PendingSlot::Right;
        return;
    }

    const QString startDir = QSettings().value(kSettingsLastDirectoryKey).toString();
    QString filePath = QFileDialog::getOpenFileName(nullptr,
        "Vybrat pravé video", startDir,
        "Video (*.mp4 *.mkv *.avi *.webm *.mov);;Všechny (*)");

    if (!filePath.isEmpty()) {
        m_playerRight->openVideo(filePath.toStdString());
        m_comparisonPanel->clear();
        m_comparisonPanel->setVisible(false);
    }
}

void ComparisonPage::onPlayPause() {
    if (m_isPlaying) {
        m_playerLeft->pause();
        m_playerRight->pause();
        m_playPauseBtn->setText("▶ Přehrát");
        m_isPlaying = false;
    } else {
        m_playerLeft->play();
        m_playerRight->play();
        m_playPauseBtn->setText("⏸ Pozastavit");
        m_isPlaying = true;
    }
}

void ComparisonPage::onStop() {
    m_playerLeft->pause();
    m_playerRight->pause();
    m_playerLeft->seekToMs(0);
    m_playerRight->seekToMs(0);
    m_playPauseBtn->setText("▶ Přehrát");
    m_isPlaying = false;
}

void ComparisonPage::setControlsEnabled(bool enabled) {
    m_backBtn->setEnabled(enabled);
    m_openLeftBtn->setEnabled(enabled);
    m_openRightBtn->setEnabled(enabled);

    // Nestačí zamknout tlačítka: porovnávání pumpuje frontu událostí
    // (processEvents v progress callbacku), takže by během něj prošlo i
    // přetažení souboru na přehrávač — video by se vyměnilo pod rukama a
    // výsledek by se pak zobrazil k jinému souboru, než je vidět.
    m_playerLeft->setAcceptDrops(enabled);
    m_playerRight->setAcceptDrops(enabled);
    if (enabled) {
        // Odemykat zpátky jen to, co dává smysl podle načtených videí —
        // ne paušálně všechno.
        updatePlaybackControlsState();
    } else {
        m_playPauseBtn->setEnabled(false);
        m_stopBtn->setEnabled(false);
        m_compareBtn->setEnabled(false);
    }
}

void ComparisonPage::updatePlaybackControlsState() {
    const bool anyVideo = m_playerLeft->hasVideo() || m_playerRight->hasVideo();
    const bool bothVideos = m_playerLeft->hasVideo() && m_playerRight->hasVideo();
    m_playPauseBtn->setEnabled(anyVideo);
    m_stopBtn->setEnabled(anyVideo);
    m_compareBtn->setEnabled(bothVideos);
    m_seekRow->setVisible(anyVideo);  // posuvník bez videa nemá co posouvat
}

void ComparisonPage::resetSeekSlider() {
    // Rozsah podle levého videa (to řídí i pozici přehrávání), a pokud
    // levé není načtené, aspoň podle pravého — ať posuvník odpovídá tomu,
    // co je vidět.
    int64_t durationMs = 0;
    if (m_playerLeft->hasVideo()) {
        durationMs = m_playerLeft->metadata().durationMs;
    } else if (m_playerRight->hasVideo()) {
        durationMs = m_playerRight->metadata().durationMs;
    }

    m_seekSlider->blockSignals(true);
    m_seekSlider->setRange(0, durationMs > 0 ? static_cast<int>(durationMs) : 0);
    m_seekSlider->setValue(0);
    m_seekSlider->blockSignals(false);
    m_seekSlider->setInfoText(QString());
}

void ComparisonPage::onCompare() {
    if (!m_playerLeft->hasVideo() || !m_playerRight->hasVideo()) {
        QMessageBox::warning(this, "Porovnání",
            "Nejprve načtěte obě videa (levé i pravé).");
        return;
    }

    // Zastavíme přehrávání kvůli exkluzivnímu přístupu k dekodéru.
    onStop();

    // Po dobu porovnávání zablokujeme ovládání — engine.compare() níže pumpuje
    // událostní frontu (QApplication::processEvents() v progress callbacku),
    // takže by jinak prošel i klik na "Zpět" (zničil by tuhle stránku přes
    // deleteLater, zatímco její metoda ještě běží) nebo druhý souběžný "Porovnat".
    setControlsEnabled(false);

    std::string leftPath = m_playerLeft->metadata().filePath;
    std::string rightPath = m_playerRight->metadata().filePath;

    QProgressDialog progressDlg("Porovnávám videa…", "Zrušit", 0, 100, this);
    progressDlg.setWindowModality(Qt::WindowModal);
    progressDlg.setMinimumDuration(0);
    progressDlg.setValue(0);

    ComparisonEngine engine(50);  // vzorkování každých 50 ms (0,05 s)
    ComparisonReport report;
    try {
        report = engine.compare(leftPath, rightPath,
            [&progressDlg](int percent, const std::string &status) -> bool {
                progressDlg.setValue(percent);
                progressDlg.setLabelText(QString::fromStdString(status));
                QApplication::processEvents();
                return !progressDlg.wasCanceled();
            });
    } catch (const std::bad_alloc &) {
        // Bez tohohle by nezachycená výjimka propadla přes Qt event loop
        // a spadla by celá appka místo jen tohohle porovnání.
        setControlsEnabled(true);
        QMessageBox::warning(this, "Nedostatek paměti",
            "Porovnání selhalo — počítači došla volná paměť. Zkuste zavřít "
            "jiné aplikace nebo porovnat kratší/menší video.");
        return;
    }

    progressDlg.setValue(100);
    setControlsEnabled(true);

    if (report.cancelled) {
        m_comparisonPanel->clear();
        m_comparisonPanel->setVisible(false);
        return;
    }

    if (report.frameComparisons.empty()) {
        QMessageBox::warning(this, "Porovnání selhalo",
            "Nepodařilo se dekódovat framy.");
        return;
    }

    m_comparisonPanel->setReport(report);
    m_comparisonPanel->setVisible(true);

    // U nerozdílných videí přesuneme časovou osu obou přehrávačů přesně na
    // nejrozdílnější místo — uživatel si rozdíl rovnou prohlédne i v nich.
    // Slider se aktualizuje sám (seekToMs → positionChanged, viz setupConnections()).
    if (!report.areIdentical() && report.mostDifferentFrameMs >= 0) {
        m_playerLeft->seekToMs(report.mostDifferentFrameMs);
        m_playerRight->seekToMs(report.mostDifferentFrameMs);
    }

    // Při menší výšce okna nemusí být výsledek ve viditelné části stránky —
    // posuneme scroll tak, aby ho uživatel po dokončení rovnou viděl.
    // Cíleně na náhled rozdílů (ne na celý, často vysoký panel), jinak by
    // ensureWidgetVisible mohl zastavit hned na horním okraji panelu a
    // samotný náhled o kus níž by pořád zůstal mimo viditelnou oblast.
    // Odloženo na příští běh event loopu — layout po setReport() (nové
    // viditelné widgety) se přepočítá až tam, ne hned synchronně.
    QTimer::singleShot(0, this, [this] {
        m_scrollArea->ensureWidgetVisible(m_comparisonPanel->mostRelevantWidget());
    });
}

void ComparisonPage::startGuide() {
    std::vector<GuideStep> steps;
    steps.push_back({.title = "Porovnání videí",
        .text = "Nástroj porovná <b>dvě videa</b> a zjistí, jestli jsou <b>obsahově shodná</b> — i když se liší "
                "kodekem, snímkovou frekvencí nebo mírou komprese. Průvodce vás provede celým postupem — "
                "kdykoli ho můžete ukončit tlačítkem <b>Zavřít</b> nebo klávesou Esc."});
    steps.push_back({.title = "Otevření videí",
        .text = "Tlačítkem <b>Levé video</b> načtete první video, tlačítkem <b>Pravé video</b> druhé. "
                "Videa jde také přetáhnout myší přímo do příslušného přehrávače.",
        .target = [this] { return m_openLeftBtn->parentWidget(); }});
    steps.push_back({.title = "Vložte levé video",
        .text = "Vložte do levého přehrávače video — kliknutím do plochy, nebo přetažením souboru. "
                "Pokud video zrovna po ruce nemáte, můžete průvodce ukončit tlačítkem <b>Zavřít</b>.",
        .target = [this] { return static_cast<QWidget *>(m_playerLeft); },
        .ready = [this] { return m_playerLeft->hasVideo(); },
        .waitHint = "Průvodce pokračuje sám, jakmile je levé video načtené.",
        .autoAdvance = true,
        .allowInteraction = true});
    steps.push_back({.title = "Vložte pravé video",
        .text = "Teď stejným způsobem vložte video do pravého přehrávače — porovnat jde jen dvojice videí.",
        .target = [this] { return static_cast<QWidget *>(m_playerRight); },
        .ready = [this] { return m_playerRight->hasVideo(); },
        .waitHint = "Průvodce pokračuje sám, jakmile je pravé video načtené.",
        .autoAdvance = true,
        .allowInteraction = true});
    steps.push_back({.title = "Údaje o videích",
        .text = "Pod každým videem jsou jeho parametry: <b>rozlišení</b>, <b>délka</b>, <b>FPS</b>, "
                "<b>kodek</b>, <b>bitrate</b> a <b>zvuk</b>. Hodnoty, které se mezi videi liší, "
                "se podbarví červeně.",
        .target = [this] { return static_cast<QWidget *>(m_metadataLeft); }});
    steps.push_back({.title = "Posuvník pozice",
        .text = "Posuvníkem <b>Pozice</b> přeskakujete po snímcích obou videí najednou. Zobrazuje se u něj "
                "aktuální číslo snímku a čas.",
        .target = [this] { return static_cast<QWidget *>(m_seekRow); }});
    steps.push_back({.title = "Přehrávání",
        .text = "Tlačítkem <b>Přehrát</b> spustíte obě videa synchronně (stejným tlačítkem je pozastavíte), "
                "<b>Zastavit</b> je zastaví a vrátí na začátek. Kliknutím do plochy přehrávače s načteným "
                "videem se aktuální snímek zobrazí zvětšený.",
        .target = [this] { return m_playPauseBtn->parentWidget(); }});
    steps.push_back({.title = "Porovnat",
        .text = "Tlačítko <b>Porovnat</b> je dostupné, jakmile jsou načtená obě videa. Projde je po "
                "0,05 sekundy a vyhodnotí, jestli mají shodný <b>obsah</b> — hledá jiný text, grafiku "
                "nebo objekty, ne rozdíly v kvalitě komprese. Výsledek se zobrazí pod videi.",
        .target = [this] { return m_compareBtn->parentWidget(); }});
    steps.push_back({.title = "To je vše",
        .text = "Podrobný popis vyhodnocení najdete v <b>Nápovědě</b>, a průvodce si můžete kdykoli pustit znovu "
                "tlačítkem <b>Průvodce</b>.",
        .target = [this] { return m_helpBtn->parentWidget(); }});

    auto *guide = new GuideOverlay(this, std::move(steps));
    guide->start();
}

void ComparisonPage::onShowHelp() {
    HelpDialog dlg(this);
    dlg.exec();
}
