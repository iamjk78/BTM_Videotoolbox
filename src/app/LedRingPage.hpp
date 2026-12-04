#pragma once

#include "LedRingWorker.hpp"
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
class QCheckBox;
class QLineEdit;
class QLabel;
class QListWidget;
class QListWidgetItem;

// Stránka nástroje "LED prstenec" — z FullHD zdroje, kde je obsah
// rozvinutého pláště kruhové obrazovky uložený ve čtyřech segmentech
// 720×240, vyrobí finální video pro přehrávač a tři kontrolní náhledy
// (celý prstenec, spoj zblízka, spoj ve smyčce). Viz core/LedRingEncoder.
//
// Jeden vložený zdroj = ČTYŘI výstupní soubory, takže N zdrojů vyrobí
// 4N souborů v jednom běhu. Vlastní fronta úkolů (jako má Převod videa
// nebo Video na GIF) by tu nic nepřidala — dávka je už tvořená seznamem
// vložených videí, proto stránka není QueuedWorkPage (stejně jako
// Náhledy videa).
class LedRingPage : public QWidget, public OutputFolderPage {
    Q_OBJECT

public:
    explicit LedRingPage(QWidget *parent = nullptr);

    QString currentOutputDir() const override { return resolveOutputDir(); }
    void startGuide();

signals:
    void backRequested();

private slots:
    void onAddVideos();
    void onShowHelp();
    void onResetSettings();
    void onManageOutputLocations();
    void onBuildOutputs();
    void onPlayPause();
    void onStop();
    void onRemoveSelectedSource();
    void onSourceRowClicked(QListWidgetItem *item);
    // Zkontrolovat grafiku ⇄ Upravit grafiku — přepočítá dostupnost
    // checkboxu Finálního videa (viz komentář u m_outputFinalCheck) a
    // celý souhrn/kolize výstupů.
    void onModeChanged();

private:
    // Zdroj + jeho vlastní základ názvu výstupů — použije se, jen když je
    // sdílené pole m_outputFileNameEdit prázdné (viz resolveAllOutputs()).
    // Ostatní nastavení jsou sdílená roletkami/checkboxy — kodek, datový
    // tok a výběr výstupů se u dávky pro jednu obrazovku nemají důvod lišit
    // zdroj od zdroje.
    struct RingSource {
        QString path;
        VideoMetadata meta;
        QImage thumbnail;
        QString outputBaseName;  // bez přípony, bez rozlišovacího sufixu
    };

    void createLayout();
    void setupConnections();
    void saveComboSetting(const QString &key, int index);
    void restoreComboSettings();

    QString resolveOutputDir() const;

    void openNextPendingPath();

    // Jediný zdroj pravdy pro to, které ze čtyř výstupů se mají vyrobit —
    // podle zaškrtnutých checkboxů, ALE Finální video je vždy vyřazené,
    // pokud aktuální režim není "Upravit grafiku" (bez ohledu na stav
    // jeho checkboxu — ten se v režimu "Zkontrolovat grafiku" jen zašedí,
    // nepřepisuje se, viz onModeChanged()). Volá se z resolveAllOutputs()
    // i z buildJobsFromSources(), ať obě cesty vždy počítají se stejnou
    // množinou.
    std::vector<LedRingOutput> selectedOutputs() const;

    // Autoritativní rozhodnutí o výstupních cestách pro VŠECHNY zdroje ×
    // vybrané výstupy (selectedOutputs()) — volá se jak pro živou kontrolu
    // (updateOutputConflictCheck), tak při sestavení úkolů
    // (buildJobsFromSources), se stejnými vstupy (viz OutputPathResolver).
    // Pořadí odpovídá zdroj → výstup (selectedOutputs().size() položek na
    // zdroj — na rozdíl od dřívějška to už není konstantní 4).
    std::vector<OutputPathResolver::Result> resolveAllOutputs() const;

    void updateOutputConflictCheck();
    void updatePlaybackControlsState();

    bool buildJobsFromSources(std::vector<LedRingWorker::Job> &outJobs);
    void runEncodeSession(std::vector<LedRingWorker::Job> jobs);

    void refreshSourceList();
    void clearSources();

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_addVideosBtn = nullptr;
    QPushButton *m_playPauseBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_buildBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;
    QPushButton *m_helpBtn = nullptr;
    bool m_isPlaying = false;

    VideoPlayerWidget *m_player = nullptr;
    MetadataPanel *m_metadataPanel = nullptr;

    std::vector<RingSource> m_sources;
    QStringList m_pendingAddPaths;

    QWidget *m_sourceListContainer = nullptr;
    QListWidget *m_sourceList = nullptr;
    QPushButton *m_removeSourceBtn = nullptr;

    // Zkontrolovat grafiku (výchozí) / Upravit grafiku — viz
    // core/LedRingEncoder.hpp, LedRingSettings::naturalSegmentOrder.
    QComboBox *m_modeCombo = nullptr;

    // Výběr, které ze čtyř výstupů se mají vyrobit — viz selectedOutputs().
    // m_outputFinalCheck je dostupný (setEnabled) jen v režimu "Upravit
    // grafiku"; v "Zkontrolovat grafiku" je zašedlý a Finální video se
    // negeneruje bez ohledu na to, jestli zůstal zaškrtnutý.
    QCheckBox *m_outputFinalCheck = nullptr;
    QCheckBox *m_outputRingPreviewCheck = nullptr;
    QCheckBox *m_outputSeamDetailCheck = nullptr;
    QCheckBox *m_outputSeamLoopCheck = nullptr;

    // Sdílený základ názvu pro VŠECHNY vložené zdroje najednou — prázdné
    // pole = každý zdroj používá svůj vlastní název (RingSource::outputBaseName,
    // odvozený ze zdrojového souboru), vyplněné = stejný základ pro
    // všechny (kolize mezi zdroji řeší existující auto-rename politika).
    QLineEdit *m_outputFileNameEdit = nullptr;

    QComboBox *m_codecCombo = nullptr;
    QComboBox *m_bitrateCombo = nullptr;
    QComboBox *m_outputDirCombo = nullptr;
    QComboBox *m_existingFileCombo = nullptr;
    QPushButton *m_manageLocationsBtn = nullptr;
    QPushButton *m_resetSettingsBtn = nullptr;
    QLabel *m_existingFileWarningLabel = nullptr;
    QLabel *m_outputsHintLabel = nullptr;

    QWidget *m_settingsContainer = nullptr;

    bool m_hasBlockingConflict = false;
};
