#pragma once

#include "VideoMergeWorker.hpp"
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
class QueueDialog;

// Stránka nástroje "Spojování videí" — spojí 2 a víc videí (v pořadí, ve
// kterém byla přidána) do jednoho výstupu, viz core/VideoMergeEncoder.
// UI/UX 1:1 podle VideoToH26xPage (toolbar, roletky, fronta,
// progress/pauza/zrušení, ověření výstupu), navíc:
// - více zdrojů místo jednoho — vkládají se opakovaným "Přidat video",
//   pořadí je pevně dané pořadím přidání (bez přeuspořádání v UI),
// - všechny zdroje musí mít shodné rozlišení (appka to nesjednocuje) —
//   živě kontrolováno při každém přidání, neshoda video odmítne,
// - po úspěšném předání jobu (spuštění i zařazení do fronty) se seznam
//   zdrojů vyprázdní — narozdíl od jednozdrojových nástrojů tu N zdrojů
//   tvoří jeden spotřebovaný úkol, nechat je načtené nemá smysl.
class VideoMergePage : public QWidget, public QueuedWorkPage, public OutputFolderPage {
    Q_OBJECT

public:
    explicit VideoMergePage(QWidget *parent = nullptr);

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
    void onMergeVideos();
    // Tlačítko primární akce — zpracuje frontu, pokud v ní něco je,
    // jinak spustí přímou akci (viz updatePrimaryButtonQueueState).
    void onPrimaryAction();
    void onAddToQueue();
    void onShowQueue();
    void onProcessQueue();
    void onPlayPause();
    void onStop();
    void onRemoveSelectedSource();

private:
    void createLayout();
    void setupConnections();
    void saveComboSetting(const QString &key, int index);
    void restoreComboSettings();

    // Přepočítá text položky "Originální" v roletkách rozlišení/fps podle
    // REFERENČNÍHO (prvního přidaného) videa — ne podle naposledy
    // přidaného, protože fps se mezi zdroji lišit smí (na rozdíl od
    // rozlišení, to je validované jako shodné).
    void applyRotationPreview();

    // Vypočítá cílový rozměr videa (fit-to-box podle zadané položky
    // roletky rozlišení) ze zadaného zdrojového (již otočeného) rozměru —
    // 0/0 = beze změny. resizeIndex jako parametr (ne čtení aktuálního
    // m_resizeCombo->currentIndex() zevnitř) — updateResizeComboLabels()
    // potřebuje spočítat výsledek pro VŠECHNY položky, ne jen tu vybranou.
    void computeTargetSize(int resizeIndex, int sourceW, int sourceH,
                            int &targetW, int &targetH) const;

    // Přepíše text VŠECH položek m_resizeCombo (ne jen "Originální") na
    // skutečný výsledek computeTargetSize() pro zadané (otočené) rozměry
    // referenčního zdroje — box uvnitř computeTargetSize() se u zdroje na
    // výšku prohodí, takže natvrdo napsané "1920×1080" by pak neodpovídalo
    // tomu, co appka doopravdy vyrobí. Volá se ze stejných míst jako
    // applyRotationPreview().
    void updateResizeComboLabels(int sourceW, int sourceH);

    QString resolveOutputDir() const;

    // Sestaví dotaz pro OutputPathResolver — sourcePath necháváme prázdné
    // (zdrojů je víc), všechny jdou do protectedSources spolu se zdroji
    // úkolů už čekajících ve frontě.
    OutputPathResolver::Request buildResolverRequest(const QString &fileName) const;

    void updateOutputConflictCheck();

    // Text a povolení tlačítka primární akce — "Zpracovat úkoly ve
    // frontě" a vždy povoleno, pokud fronta není prázdná (samostatné
    // tlačítko "Zpracovat" appka nemá, tohle ho nahrazuje), jinak
    // původní text a `readyWithoutQueue`.
    void updatePrimaryButtonQueueState(bool readyWithoutQueue);

    // Prvních 5 znaků ze jména KAŽDÉHO zdroje (bez přípony), spojeno bez
    // oddělovače — viz konzultace. Zapíše do m_outputFileNameEdit, jen
    // když m_sources není prázdné.
    void updateDefaultFileName();

    // Znovu naplní m_sourceList z m_sources (thumbnail + shrnutí).
    void refreshSourceList();

    // Vrátí stránku do stavu bez zdrojů — po úspěšném předání jobu i po
    // odebrání posledního zdroje ze seznamu.
    void clearSources();

    // Otevře další cestu z m_pendingAddPaths (hromadné přidání víc souborů
    // najednou) — volá se po úspěšném i neúspěšném otevření aktuálního
    // videa, ať jeden vadný soubor v dávce nezastaví zbytek.
    void openNextPendingPath();

    // Přehrát/Zastavit smí být aktivní jen s načteným náhledovým videem
    // (m_player->hasVideo()) — stejný vzor jako ComparisonPage.
    void updatePlaybackControlsState();


    bool buildJobFromSources(VideoMergeWorker::Job &outJob, bool warnOnUpscale);

    void runEncodeSession(std::vector<VideoMergeWorker::Job> jobs);

    void refreshQueueDialog();

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_addVideoBtn = nullptr;
    QPushButton *m_playPauseBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_helpBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;
    bool m_isPlaying = false;

    VideoPlayerWidget *m_player = nullptr;
    MetadataPanel *m_metadataPanel = nullptr;

    struct MergeSource {
        QString path;
        VideoMetadata meta;
        QImage thumbnail;
    };
    std::vector<MergeSource> m_sources;

    // Hromadné přidání víc souborů najednou (QFileDialog::getOpenFileNames)
    // — první se otevře rovnou, zbytek čeká tady a otevírá se postupně po
    // dokončení předchozího (viz openNextPendingPath).
    QStringList m_pendingAddPaths;

    QWidget *m_sourceListContainer = nullptr;
    QListWidget *m_sourceList = nullptr;
    QPushButton *m_removeSourceBtn = nullptr;

    QComboBox *m_rotationCombo = nullptr;
    QComboBox *m_resizeCombo = nullptr;
    QComboBox *m_fpsCombo = nullptr;
    QComboBox *m_bitrateCombo = nullptr;
    QComboBox *m_audioCombo = nullptr;
    QComboBox *m_outputDirCombo = nullptr;
    QComboBox *m_existingFileCombo = nullptr;
    QComboBox *m_codecCombo = nullptr;
    QPushButton *m_manageLocationsBtn = nullptr;
    QPushButton *m_resetSettingsBtn = nullptr;
    QPushButton *m_mergeBtn = nullptr;
    QPushButton *m_addToQueueBtn = nullptr;
    QPushButton *m_showQueueBtn = nullptr;
    QLineEdit *m_outputFileNameEdit = nullptr;
    QLabel *m_existingFileWarningLabel = nullptr;

    QWidget *m_settingsContainer = nullptr;

    // Ať live kontrola (updateOutputConflictCheck) ví, jestli má
    // Spojit/Přidat do fronty zablokovat kvůli blokující kolizi cest.
    bool m_hasBlockingConflict = false;

    struct QueuedItem {
        VideoMergeWorker::Job job;
        QImage thumbnail;
        QString summary;
    };
    std::vector<QueuedItem> m_queue;
    QueueDialog *m_queueDialog = nullptr;
};
