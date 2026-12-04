#pragma once

#include "OutputPathResolver.hpp"
#include "OutputFolderPage.hpp"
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

// Stránka nástroje "Náhledy videa" — načte jedno nebo víc videí najednou,
// uživatel přehráním/pozastavením/sliderem vybere konkrétní snímek
// aktivního videa a uloží ho jako JPEG. Na rozdíl od dávkových nástrojů
// appky (Zmenšení obrázků, Video na GIF…) žádná fronta — uložení snímku je
// jednorázová přímá akce (jeden klik = jeden hotový soubor hned), appka
// proto nepotřebuje Worker/QThread/EncodeProgressDialog (zakódovat jeden
// už dekódovaný snímek do JPEG trvá řádově milisekundy).
class VideoThumbnailsPage : public QWidget, public OutputFolderPage {
    Q_OBJECT

public:
    explicit VideoThumbnailsPage(QWidget *parent = nullptr);

    QString currentOutputDir() const override { return resolveOutputDir(); }
    void startGuide();

signals:
    void backRequested();

private slots:
    void onAddVideos();
    void onShowHelp();
    void onResetSettings();
    void onManageOutputLocations();
    void onPlayPause();
    void onStop();
    void onSaveFrame();
    void onRemoveSelectedSource();
    void onSourceRowClicked(QListWidgetItem *item);

private:
    // Jen název souboru je per-zdroj (přirozeně patří ke konkrétnímu
    // videu) — velikost/kvalita/cílová složka/politika existujícího
    // souboru jsou sdílené roletky platné pro to, co appka zrovna ukládá,
    // ne vlastnost konkrétního videa (na rozdíl od VideoToH26xPage, kde
    // per-zdroj nastavení odpovídá N nezávislým úkolům ve frontě).
    struct ThumbnailSource {
        QString path;
        VideoMetadata meta;
        QImage thumbnail;
        QString outputFileName;
        int rotationIndex = 0;
    };

    void createLayout();
    void setupConnections();

    // Přepne, které video v m_sources se právě zobrazuje — přehrávač na
    // něj přepne (nové otevření), pole názvu a rotace se obalí
    // QSignalBlockerem a naplní z m_sources[newIndex].
    void switchActiveSource(int newIndex);

    // Přepočítá text položky "Originální" v roletce velikosti podle
    // rozměru PO zvoleném otočení (±90° prohodí W/H) aktivního zdroje.
    void applyRotationPreview();

    // Vypočítá cílový rozměr (fit-to-box podle zadané položky roletky
    // velikosti) ze zadaného zdrojového (již otočeného) rozměru — 0/0 =
    // beze změny (Originální). sizeIndex jako parametr (ne čtení aktuálního
    // m_sizeCombo->currentIndex() zevnitř) — updateResizeComboLabels()
    // potřebuje spočítat výsledek pro VŠECHNY položky, ne jen tu vybranou.
    void computeTargetSize(int sizeIndex, int sourceW, int sourceH,
                            int &targetW, int &targetH) const;

    // Přepíše text položek 0–2 v m_sizeCombo (351×200/527×300/702×400) na
    // skutečný výsledek computeTargetSize() pro zadané (otočené) rozměry
    // zdroje — box uvnitř computeTargetSize() se u zdroje na výšku
    // prohodí, takže natvrdo napsané číslo by pak neodpovídalo tomu, co
    // appka doopravdy vyrobí. Volá se ze stejných míst jako
    // applyRotationPreview().
    void updateSizeComboLabels(int sourceW, int sourceH);

    QString resolveOutputDir() const;

    // Autoritativní rozhodnutí o výstupní cestě pro aktivní zdroj — volá
    // se jak pro živou kontrolu (updateOutputConflictCheck), tak při
    // samotném uložení snímku (onSaveFrame), se stejnými vstupy.
    OutputPathResolver::Result resolveActiveOutput() const;

    void updateOutputConflictCheck();

    void refreshSourceList();
    void clearSources();
    void openNextPendingPath();

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_openVideoBtn = nullptr;
    QPushButton *m_playPauseBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_saveFrameBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;
    QPushButton *m_helpBtn = nullptr;
    bool m_isPlaying = false;

    VideoPlayerWidget *m_player = nullptr;
    MetadataPanel *m_metadataPanel = nullptr;

    SimpleSlider *m_seekSlider = nullptr;
    QWidget *m_seekRow = nullptr;

    std::vector<ThumbnailSource> m_sources;
    int m_activeIndex = -1;
    QStringList m_pendingAddPaths;

    QWidget *m_sourceListContainer = nullptr;
    QListWidget *m_sourceList = nullptr;
    QPushButton *m_removeSourceBtn = nullptr;
    QPushButton *m_manageLocationsBtn = nullptr;
    QPushButton *m_resetSettingsBtn = nullptr;

    QComboBox *m_rotationCombo = nullptr;
    QComboBox *m_sizeCombo = nullptr;
    QComboBox *m_qualityCombo = nullptr;
    QComboBox *m_outputDirCombo = nullptr;
    QComboBox *m_existingFileCombo = nullptr;
    QLineEdit *m_outputFileNameEdit = nullptr;
    QLabel *m_existingFileWarningLabel = nullptr;

    QWidget *m_settingsContainer = nullptr;

    bool m_hasBlockingConflict = false;
};
