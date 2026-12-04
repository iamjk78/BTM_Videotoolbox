#pragma once

#include "ImageResizeWorker.hpp"
#include "QueuedWorkPage.hpp"
#include "OutputFolderPage.hpp"
#include "OutputPathResolver.hpp"
#include <QWidget>
#include <QImage>
#include <QString>
#include <QStringList>
#include <optional>
#include <vector>

class ImageDropWidget;
class ImageMetadataPanel;
class QPushButton;
class QComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QueueDialog;

// Stránka nástroje "Zmenšení obrázků" — každé načtené vyprodukuje SVŮJ
// VLASTNÍ zmenšený JPEG (N zdrojů → N výstupů), viz core/ImageResizeEncoder.
// UI 1:1 podle VideoToGifPage (seznam zdrojů, multi-select/drag&drop víc
// souborů najednou, fronta nezávislých úkolů), jen s ImageDropWidget místo
// VideoPlayerWidget a bez ostrůvku přehrávání (statický obrázek). Na
// rozdíl od "Obrázek na video" je jen volba otočení o 90°/180° před zmenšením.
class ImageResizePage : public QWidget, public QueuedWorkPage, public OutputFolderPage {
    Q_OBJECT

public:
    explicit ImageResizePage(QWidget *parent = nullptr);

    bool hasUnfinishedQueue() const override { return !m_queue.empty(); }
    void clearQueue() override;
    QString currentOutputDir() const override { return resolveOutputDir(); }

signals:
    void backRequested();

private slots:
    void onAddImages();
    void onShowHelp();
    void startGuide();
    void onResetSettings();
    void onManageOutputLocations();
    void onResizeImages();
    // Tlačítko primární akce — zpracuje frontu, pokud v ní něco je,
    // jinak spustí přímou akci (viz updatePrimaryButtonQueueState).
    void onPrimaryAction();
    void onAddToQueue();
    void onShowQueue();
    void onProcessQueue();
    void onRemoveSelectedSource();
    void onSourceRowClicked(QListWidgetItem *item);

private:
    void createLayout();
    void setupConnections();
    void saveComboSetting(const QString &key, int index);
    void restoreComboSettings();

    QString resolveOutputDir() const;

    // Zdroj v seznamu drží jen cestu, rozměry a náhled — plný obrázek se
    // nikam neukládá (načte ho worker z disku až při zpracování a preview
    // widget vždy jen ten jeden zobrazovaný). Jinak by dávka velkých fotek
    // spolkla stovky MB až jednotky GB.
    // Vlastní nastavení zdroje (Platnost "pouze pro aktuální") — indexy roletek
    // velikosti a otočení; bez něj platí společné nastavení.
    struct OwnSettings {
        int sizeIndex = 0;
        int rotationIndex = 0;
        int customWidth = 0;   // hodnoty volby "Vlastní zadání" (0 = nezadáno)
        int customHeight = 0;
    };
    struct ImageSource {
        QString path;
        int width = 0;
        int height = 0;
        QImage thumbnail;
        std::optional<OwnSettings> own;
    };
    std::vector<ImageSource> m_sources;

    // Přidá do seznamu cesty, které v něm ještě nejsou — rozměry i náhled
    // přečte přes QImageReader bez plného dekódování. Nečitelné soubory
    // shrne do jednoho hlášení (ne modální okno na každý zvlášť).
    void addSourcePaths(const QStringList &paths);

    // Autoritativní rozhodnutí o výstupní cestě pro KAŽDÝ aktuální zdroj
    // (fileName = základ jména zdroje + ".jpg") — volá se jak pro živou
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

    // Sestaví jeden ImageResizeWorker::Job na každý aktuální zdroj
    // (prázdný vektor = zdroje nejsou, nebo je kolize blokující — appka
    // o tom uživatele informuje).
    bool buildJobsFromSources(std::vector<ImageResizeWorker::Job> &outJobs, bool warnOnUpscale);

    // Zdroj zobrazený v náhledu (-1 = žádný z nich) — "aktuální" u Platnosti.
    int currentSourceIndex() const;
    // Výsledné nastavení zdroje: vlastní, jinak společné.
    ImageResizeSettings settingsFor(const ImageSource &source) const;
    // Změna velikosti/otočení uživatelem — podle Platnosti buď společná (zruší
    // vlastní nastavení zdrojů), nebo jen vlastní nastavení aktuálního zdroje.
    void onSizeOrRotationChanged();
    // Roletky velikosti/otočení ukážou nastavení aktuálního zdroje (bez signálů).
    void syncSettingCombos();
    void setSettingCombos(int sizeIndex, int rotationIndex, int customWidth, int customHeight);
    // Dialog s šířkou a výškou pro volbu "Vlastní zadání"; false = uživatel dialog zrušil.
    bool askCustomSize(int &width, int &height);

    void refreshSourceList();
    void clearSources();
    void runEncodeSession(std::vector<ImageResizeWorker::Job> jobs);
    void refreshQueueDialog();

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_addImagesBtn = nullptr;
    QPushButton *m_helpBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;
    QString m_guideSamplePath;  // ukázkový obrázek z průvodce (odebere se po jeho skončení)

    ImageDropWidget *m_imageDrop = nullptr;
    ImageMetadataPanel *m_metadataPanel = nullptr;

    QWidget *m_sourceListContainer = nullptr;
    QListWidget *m_sourceList = nullptr;
    QPushButton *m_removeSourceBtn = nullptr;

    QComboBox *m_sizeCombo = nullptr;
    QComboBox *m_rotationCombo = nullptr;
    QComboBox *m_scopeCombo = nullptr;
    int m_globalSizeIndex = 0;      // společné nastavení (Platnost "pro všechny")
    int m_globalRotationIndex = 0;
    int m_globalCustomWidth = 0;    // společná hodnota "Vlastní zadání" (0 = nezadáno)
    int m_globalCustomHeight = 0;
    int m_displayCustomWidth = 0;   // hodnota právě zobrazená v textu volby "Vlastní zadání"
    int m_displayCustomHeight = 0;
    QComboBox *m_outputDirCombo = nullptr;
    QComboBox *m_existingFileCombo = nullptr;
    QPushButton *m_manageLocationsBtn = nullptr;
    QPushButton *m_resetSettingsBtn = nullptr;
    QPushButton *m_resizeImagesBtn = nullptr;
    QPushButton *m_addToQueueBtn = nullptr;
    QPushButton *m_showQueueBtn = nullptr;
    QLabel *m_existingFileWarningLabel = nullptr;

    QWidget *m_settingsContainer = nullptr;

    struct QueuedItem {
        ImageResizeWorker::Job job;
        QImage thumbnail;
        QString summary;
    };
    std::vector<QueuedItem> m_queue;
    QueueDialog *m_queueDialog = nullptr;
};
