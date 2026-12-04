#pragma once

#include "VideoToH26xWorker.hpp"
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
class QPushButton;
class QComboBox;
class QLineEdit;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QueueDialog;

// Stránka nástroje "Převod videa do H264/H265" — převede existující video
// na jiný kodek/rozlišení/fps/otočení (bez zvukové stopy, viz
// core/VideoToH26xEncoder). UI/UX 1:1 podle ImageToVideoPage (fronta,
// progress/pauza/zrušení, ověření výstupu) — jen zdrojem je video, ne
// statický obrázek, a navíc hlídá, že výstup nepřepíše zdrojový soubor.
class VideoToH26xPage : public QWidget, public QueuedWorkPage, public OutputFolderPage {
    Q_OBJECT

public:
    explicit VideoToH26xPage(QWidget *parent = nullptr);

    bool hasUnfinishedQueue() const override { return !m_queue.empty(); }
    void clearQueue() override;
    QString currentOutputDir() const override { return resolveOutputDir(); }

signals:
    void backRequested();

private slots:
    void onAddVideos();
    void onShowHelp();
    void startGuide();
    void onResetSettings();
    void onManageOutputLocations();
    void onConvertVideo();
    // Tlačítko primární akce — zpracuje frontu, pokud v ní něco je, jinak
    // převede aktuálně vložená videa přímo (viz updatePrimaryButtonQueueState).
    void onPrimaryAction();
    void onAddToQueue();
    void onShowQueue();
    void onProcessQueue();
    void onPlayPause();
    void onStop();
    void onRemoveSelectedSource();
    void onSourceRowClicked(QListWidgetItem *item);

private:
    struct H26xSource {
        QString path;
        VideoMetadata meta;
        QImage thumbnail;

        // Vlastní nastavení každého videa — index vybrané položky v dané
        // roletce (dekóduje se až v buildJobsFromSources).
        int rotationIndex = 0;
        int resizeIndex = 0;
        int lengthIndex = 0;
        int fpsIndex = 0;
        int bitrateIndex = 0;
        int audioIndex = 0;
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
    void applyDefaultsToSource(H26xSource &src);

    // Přepne, které video v m_sources se právě zobrazuje/edituje v
    // roletkách — každá roletka/pole se obalí QSignalBlockerem a naplní
    // z m_sources[newIndex], ať se tím znovu nepřepíšou (jiná, právě
    // opuštěná) data ve struktuře.
    void switchActiveSource(int newIndex);

    // Přepočítá text položky "Originální" v roletce rozlišení podle
    // rozměru PO zvoleném otočení (±90° prohodí W/H) aktivního zdroje —
    // samotný náhled videa se vizuálně neotáčí (VideoPlayerWidget rotaci
    // nepodporuje), jen text a skutečný výstup encoderu.
    void applyRotationPreview();

    // Vypočítá cílový rozměr videa (fit-to-box podle zadané roletky
    // rozlišení) ze zadaného zdrojového (již otočeného) rozměru — 0/0 =
    // beze změny.
    void computeTargetSize(int resizeIndex, int sourceW, int sourceH,
                            int &targetW, int &targetH) const;

    // Podle délky aktivního zdroje povolí/zakáže volby roletky "Změna délky"
    // (zkrátit jen u zdroje delšího než 10 s, prodloužit jen u kratšího),
    // přepíše text "Originální" na skutečnou délku a zakáže zvuk "Ponechat
    // originální", pokud se délka mění (zvuk by přesahoval obraz).
    void updateLengthCombo();

    // Přepíše text VŠECH položek m_resizeCombo (ne jen "Originální") na
    // skutečný výsledek computeTargetSize() pro zadané (otočené) rozměry
    // zdroje — box uvnitř computeTargetSize() se u zdroje na výšku
    // prohodí, takže natvrdo napsané "1920×1080" by pak neodpovídalo
    // tomu, co appka doopravdy vyrobí. Volá se ze stejných míst jako
    // applyRotationPreview().
    void updateResizeComboLabels(int sourceW, int sourceH);

    // OutputPathResolver pro všechny aktuálně vložené zdroje najednou —
    // každý se svým vlastním výstupním adresářem/politikou/názvem;
    // reservedOutputs/protectedSources se táhnou přes celou smyčku, ať
    // se zdroje v rámci jedné dávky navzájem nekolidují (stejný vzor jako
    // VideoToGifPage::resolveAllOutputs).
    std::vector<OutputPathResolver::Result> resolveAllOutputs() const;

    // Živá kontrola výstupních cest všech vložených videí — souhrnné
    // varování/zablokování tlačítek + promítnutí automatického
    // přejmenování aktivního zdroje do pole i do struktury.
    void updateOutputConflictCheck();

    // Text a povolení tlačítka primární akce — "▶ Zpracovat úkoly ve
    // frontě" a vždy povoleno, pokud fronta neni prázdná (samostatné
    // tlačítko "Zpracovat" v ostrůvku fronty appka nemá, tohle ho
    // nahrazuje), jinak původní text a `readyWithoutQueue`.
    void updatePrimaryButtonQueueState(bool readyWithoutQueue);

    // Sestaví jeden Job pro KAŽDÝ vložený zdroj z jeho vlastního uloženého
    // nastavení (ne ze sdílených roletek) — nahrazuje dřívější
    // "jedno video, jeden Job".
    bool buildJobsFromSources(std::vector<VideoToH26xWorker::Job> &outJobs, bool warnOnUpscale);

    void runEncodeSession(std::vector<VideoToH26xWorker::Job> jobs);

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
    // souborů najednou) — volá se po úspěšném i neúspěšném otevření
    // aktuálního videa, ať jeden vadný soubor v dávce nezastaví zbytek.
    void openNextPendingPath();

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_openVideoBtn = nullptr;
    QPushButton *m_playPauseBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;
    QPushButton *m_helpBtn = nullptr;
    bool m_isPlaying = false;

    VideoPlayerWidget *m_player = nullptr;
    MetadataPanel *m_metadataPanel = nullptr;

    std::vector<H26xSource> m_sources;
    // Který řádek m_sources se právě zobrazuje/edituje v roletkách; -1
    // když je m_sources prázdné.
    int m_activeIndex = -1;
    // Hromadné přidání (QFileDialog::getOpenFileNames) — první soubor se
    // otevře rovnou, zbytek čeká tady a otevírá se postupně (viz
    // openNextPendingPath).
    QStringList m_pendingAddPaths;

    QWidget *m_sourceListContainer = nullptr;
    QListWidget *m_sourceList = nullptr;
    QPushButton *m_removeSourceBtn = nullptr;

    QComboBox *m_rotationCombo = nullptr;
    QComboBox *m_resizeCombo = nullptr;
    QComboBox *m_lengthCombo = nullptr;
    QComboBox *m_fpsCombo = nullptr;
    QComboBox *m_bitrateCombo = nullptr;
    QComboBox *m_audioCombo = nullptr;
    QComboBox *m_outputDirCombo = nullptr;
    QComboBox *m_existingFileCombo = nullptr;
    QComboBox *m_codecCombo = nullptr;
    QPushButton *m_manageLocationsBtn = nullptr;
    QPushButton *m_resetSettingsBtn = nullptr;
    QPushButton *m_convertBtn = nullptr;
    QPushButton *m_addToQueueBtn = nullptr;
    QPushButton *m_showQueueBtn = nullptr;
    QLineEdit *m_outputFileNameEdit = nullptr;
    QLabel *m_existingFileWarningLabel = nullptr;

    QWidget *m_settingsContainer = nullptr;

    // Ať live kontrola (updateOutputConflictCheck) ví, jestli má
    // Převést/Přidat do fronty zablokovat kvůli blokující kolizi cest.
    bool m_hasBlockingConflict = false;

    struct QueuedItem {
        VideoToH26xWorker::Job job;
        QImage thumbnail;
        QString summary;
    };
    std::vector<QueuedItem> m_queue;
    QueueDialog *m_queueDialog = nullptr;
};
