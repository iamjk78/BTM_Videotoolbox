#pragma once

#include "GifWorker.hpp"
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
class QLabel;
class QListWidget;
class QListWidgetItem;
class QueueDialog;

// Stránka nástroje "Video na GIF" — na rozdíl od "Spojování videí" (N
// zdrojů → 1 výstup) tu každé načtené video vyprodukuje SVŮJ VLASTNÍ GIF
// (N zdrojů → N výstupů), viz core/GifEncoder. UI kombinuje dva vzory:
// - seznam zdrojů pod náhledem stejný jako VideoMergePage (multi-select
//   dialog i drag&drop víc souborů najednou, klik na položku přehraje
//   dané video v náhledu beze zdvojení v seznamu),
// - frontu nezávislých úkolů stejnou jako ImageToVideoPage (jeden Job na
//   zdroj, ne jeden Job na celou dávku).
class VideoToGifPage : public QWidget, public QueuedWorkPage, public OutputFolderPage {
    Q_OBJECT

public:
    explicit VideoToGifPage(QWidget *parent = nullptr);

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
    void onCreateGifs();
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
    void createLayout();
    void setupConnections();
    void saveComboSetting(const QString &key, int index);
    void restoreComboSettings();
    // Dialog s šířkou a výškou rámečku pro volbu "Vlastní zadání"; false = zrušeno.
    bool askCustomSize(int &width, int &height);

    QString resolveOutputDir() const;

    // Otevře další frontu čekajících cest (multi-select/drag&drop víc
    // souborů najednou) — volá se po každém videoOpened/errorOccurred,
    // dokud fronta není prázdná.
    void openNextPendingPath();

    // Aplikuje aktuálně zvolené otočení na živý náhled (VideoPlayerWidget)
    // — nezávislé na tom, jestli je video zrovna načtené, ať se nastaví
    // hned při příštím otevření (stejný vzor jako VideoToH26xPage).
    void applyRotationPreview();

    struct GifSource {
        QString path;
        VideoMetadata meta;
        QImage thumbnail;
    };
    std::vector<GifSource> m_sources;

    // Autoritativní rozhodnutí o výstupní cestě pro KAŽDÝ aktuální zdroj
    // (fileName = základ jména zdroje + ".gif") — volá se jak pro živou
    // kontrolu (updateOutputConflictCheck), tak pro sestavení úkolů
    // (buildJobsFromSources), se stejnými vstupy (viz OutputPathResolver
    // — obě cesty musí dát stejný výsledek). reservedOutputs uvnitř
    // zahrnuje i výsledky už vyřešené dřív ve STEJNÉM volání, aby dva
    // zdroje se stejným základem jména nekolidovaly mezi sebou.
    std::vector<OutputPathResolver::Result> resolveAllOutputs() const;

    void updateOutputConflictCheck();

    // Text a povolení tlačítka primární akce — "Zpracovat úkoly ve
    // frontě" a vždy povoleno, pokud fronta není prázdná (samostatné
    // tlačítko "Zpracovat" appka nemá, tohle ho nahrazuje), jinak
    // původní text a `readyWithoutQueue`.
    void updatePrimaryButtonQueueState(bool readyWithoutQueue);

    // Sestaví jeden GifWorker::Job na každý aktuální zdroj (prázdný vektor
    // = zdroje nejsou, nebo je kolize blokující — appka o tom uživatele
    // informuje).
    bool buildJobsFromSources(std::vector<GifWorker::Job> &outJobs, bool warnOnUpscale);

    void refreshSourceList();
    void clearSources();
    void updatePlaybackControlsState();
    void runEncodeSession(std::vector<GifWorker::Job> jobs);
    void refreshQueueDialog();

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_addVideosBtn = nullptr;
    QPushButton *m_playPauseBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;
    QPushButton *m_helpBtn = nullptr;
    bool m_isPlaying = false;

    VideoPlayerWidget *m_player = nullptr;
    MetadataPanel *m_metadataPanel = nullptr;

    QWidget *m_sourceListContainer = nullptr;
    QListWidget *m_sourceList = nullptr;
    QPushButton *m_removeSourceBtn = nullptr;

    // Cesty čekající na postupné otevření (multi-select dialog vrátí
    // víc souborů najednou, drag&drop taky) — VideoPlayerWidget umí
    // otevřít jen jedno video najednou (asynchronně), zbytek se otvírá
    // postupně po každém videoOpened/errorOccurred.
    QStringList m_pendingAddPaths;

    QComboBox *m_rotationCombo = nullptr;
    QComboBox *m_fpsCombo = nullptr;
    QComboBox *m_widthCombo = nullptr;
    int m_customWidth = 0;      // zadaná hodnota "Vlastní zadání" (0 = nezadáno)
    int m_customHeight = 0;
    int m_lastWidthIndex = 0;   // poslední potvrzená volba — návrat při zrušení dialogu
    QComboBox *m_outputDirCombo = nullptr;
    QComboBox *m_existingFileCombo = nullptr;
    QPushButton *m_manageLocationsBtn = nullptr;
    QPushButton *m_resetSettingsBtn = nullptr;
    QPushButton *m_createGifsBtn = nullptr;
    QPushButton *m_addToQueueBtn = nullptr;
    QPushButton *m_showQueueBtn = nullptr;
    QLabel *m_existingFileWarningLabel = nullptr;

    QWidget *m_settingsContainer = nullptr;

    struct QueuedItem {
        GifWorker::Job job;
        QImage thumbnail;
        QString summary;
    };
    std::vector<QueuedItem> m_queue;
    QueueDialog *m_queueDialog = nullptr;
};
