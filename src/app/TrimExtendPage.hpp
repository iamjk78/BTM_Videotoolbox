#pragma once

#include "TrimExtendWorker.hpp"
#include "QueuedWorkPage.hpp"
#include "OutputFolderPage.hpp"
#include "OutputPathResolver.hpp"
#include "../core/VideoMetadata.hpp"
#include <QWidget>
#include <QImage>
#include <QString>
#include <QStringList>
#include <vector>

class VideoPlayerWidget;
class MetadataPanel;
class SimpleSlider;
class QPushButton;
class QComboBox;
class QLineEdit;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QueueDialog;

// Stránka nástroje "Zkrácení a prodloužení videa" — video delší než
// zvolenou cílovou délku (roletka: 5/10/20/30 s, 1 min) se zkrátí (ořízne
// konec, nebo zrychlí — podle druhé roletky), kratší se prodlouží
// (rovnoměrně zpomalí) na přesně cílovou délku. UI/UX podle
// VideoToH26xPage (fronta, progress/pauza/zrušení, ověření výstupu,
// hromadné přidání s nastavením per-video), jen bez otočení/změny
// rozlišení/zvuku — viz core/TrimExtendEncoder.
class TrimExtendPage : public QWidget, public QueuedWorkPage, public OutputFolderPage {
    Q_OBJECT

public:
    explicit TrimExtendPage(QWidget *parent = nullptr);

    bool hasUnfinishedQueue() const override { return !m_queue.empty(); }
    void clearQueue() override;
    void startGuide();
    QString currentOutputDir() const override { return resolveOutputDir(); }

signals:
    void backRequested();

private slots:
    void onAddVideos();
    void onShowHelp();
    void onResetSettings();
    void onManageOutputLocations();
    void onProcessVideo();
    // Tlačítko primární akce — zpracuje frontu, pokud v ní něco je,
    // jinak spustí přímou akci (viz updatePrimaryButtonQueueState).
    void onPrimaryAction();
    void onAddToQueue();
    void onShowQueue();
    void onProcessQueue();
    void onPlayPause();
    void onStop();
    void onRemoveSelectedSource();
    void onSourceRowClicked(QListWidgetItem *item);

private:
    struct TrimSource {
        QString path;
        VideoMetadata meta;
        QImage thumbnail;

        // Vlastní nastavení každého videa — index vybrané položky v dané
        // roletce (dekóduje se až v buildJobsFromSources).
        int durationIndex = 0;
        int shortenModeIndex = 0;
        int fpsIndex = 0;
        int bitrateIndex = 0;
        int codecIndex = 0;
        QString outputDirId;
        int existingFileIndex = 0;
        QString outputFileName;
    };

    void createLayout();
    void setupConnections();
    void saveComboSetting(const QString &key, int index);

    // Nový zdroj dostane nastavení podle naposledy použitých hodnot
    // (QSettings) — stejné výchozí hodnoty, jaké dřív dostávala jediná
    // sada roletek při otevření videa.
    void applyDefaultsToSource(TrimSource &src);

    // Přepne, které video v m_sources se právě zobrazuje/edituje v
    // roletkách — každá roletka/pole se obalí QSignalBlockerem a naplní
    // z m_sources[newIndex].
    void switchActiveSource(int newIndex);

    // Aktualizuje informační řádek pod metadaty podle délky AKTIVNÍHO
    // zdroje — "bude zkráceno" / "bude prodlouženo (zpomalením)" — ať
    // uživatel hned vidí, co se s videem stane, ještě před spuštěním.
    void updateDurationHint(const VideoMetadata &meta);

    // OutputPathResolver pro všechny aktuálně vložené zdroje najednou —
    // každý se svým vlastním výstupním adresářem/politikou/názvem;
    // reservedOutputs/protectedSources se táhnou přes celou smyčku, ať
    // se zdroje v rámci jedné dávky navzájem nekolidují.
    std::vector<OutputPathResolver::Result> resolveAllOutputs() const;

    // Živá kontrola výstupních cest všech vložených videí — souhrnné
    // varování/zablokování tlačítek + promítnutí automatického
    // přejmenování aktivního zdroje do pole i do struktury.
    void updateOutputConflictCheck();

    // Text a povolení tlačítka primární akce — "Zpracovat úkoly ve
    // frontě" a vždy povoleno, pokud fronta není prázdná (samostatné
    // tlačítko "Zpracovat" appka nemá, tohle ho nahrazuje), jinak
    // původní text a `readyWithoutQueue`.
    void updatePrimaryButtonQueueState(bool readyWithoutQueue);

    // Sestaví jeden Job pro KAŽDÝ vložený zdroj z jeho vlastního uloženého
    // nastavení (ne ze sdílených roletek).
    bool buildJobsFromSources(std::vector<TrimExtendWorker::Job> &outJobs);

    void runEncodeSession(std::vector<TrimExtendWorker::Job> jobs);

    // Cesta odpovídající aktuálně vybrané položce v m_outputDirCombo — viz
    // OutputFolderPage::currentOutputDir().
    QString resolveOutputDir() const;

    void refreshQueueDialog();

    // Znovu naplní m_sourceList z m_sources (thumbnail + shrnutí).
    void refreshSourceList();

    // Vrátí stránku do stavu bez zdrojů — po úspěšném zpracování/zařazení
    // do fronty i po odebrání posledního zdroje ze seznamu.
    void clearSources();

    // Otevře další cestu z m_pendingAddPaths (hromadné přidání víc
    // souborů najednou).
    void openNextPendingPath();

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_openVideoBtn = nullptr;
    QPushButton *m_playPauseBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_helpBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;
    bool m_isPlaying = false;

    VideoPlayerWidget *m_player = nullptr;
    MetadataPanel *m_metadataPanel = nullptr;
    QLabel *m_durationHintLabel = nullptr;

    SimpleSlider *m_seekSlider = nullptr;
    QWidget *m_seekRow = nullptr;  // popisek + posuvník, skrytý dokud není video

    std::vector<TrimSource> m_sources;
    // Který řádek m_sources se právě zobrazuje/edituje v roletkách; -1
    // když je m_sources prázdné.
    int m_activeIndex = -1;
    // Hromadné přidání (QFileDialog::getOpenFileNames) — první soubor se
    // otevře rovnou, zbytek čeká tady a otevírá se postupně.
    QStringList m_pendingAddPaths;

    QWidget *m_sourceListContainer = nullptr;
    QListWidget *m_sourceList = nullptr;
    QPushButton *m_removeSourceBtn = nullptr;

    QComboBox *m_durationCombo = nullptr;
    QComboBox *m_shortenModeCombo = nullptr;
    QComboBox *m_fpsCombo = nullptr;
    QComboBox *m_bitrateCombo = nullptr;
    QComboBox *m_outputDirCombo = nullptr;
    QComboBox *m_existingFileCombo = nullptr;
    QComboBox *m_codecCombo = nullptr;
    QPushButton *m_manageLocationsBtn = nullptr;
    QPushButton *m_resetSettingsBtn = nullptr;
    QPushButton *m_processBtn = nullptr;
    QPushButton *m_addToQueueBtn = nullptr;
    QPushButton *m_showQueueBtn = nullptr;
    QLineEdit *m_outputFileNameEdit = nullptr;
    QLabel *m_existingFileWarningLabel = nullptr;

    QWidget *m_settingsContainer = nullptr;

    // Ať live kontrola (updateOutputConflictCheck) ví, jestli má
    // Zkrátit/prodloužit / Přidat do fronty zablokovat kvůli blokující
    // kolizi cest.
    bool m_hasBlockingConflict = false;

    struct QueuedItem {
        TrimExtendWorker::Job job;
        QImage thumbnail;
        QString summary;
    };
    std::vector<QueuedItem> m_queue;
    QueueDialog *m_queueDialog = nullptr;
};
