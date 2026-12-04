#pragma once

#include "ImageToVideoWorker.hpp"
#include "QueuedWorkPage.hpp"
#include "OutputFolderPage.hpp"
#include "OutputPathResolver.hpp"
#include <QWidget>
#include <QImage>
#include <QString>
#include <QStringList>
#include <vector>

class ImageDropWidget;
class ImageMetadataPanel;
class QPushButton;
class QComboBox;
class QLineEdit;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QueueDialog;

// Stránka nástroje "Obrázek na video" — převede statický obrázek na MP4
// video zadané délky (H.264/H.265, viz core/ImageToVideoEncoder). Podporuje
// hromadné vložení víc obrázků najednou s NEZÁVISLÝM nastavením pro
// každý (stejný vzor jako VideoToH26xPage), dávkové zpracování fronty,
// průběh/pauzu/zrušení a ověření výstupu.
class ImageToVideoPage : public QWidget, public QueuedWorkPage, public OutputFolderPage {
    Q_OBJECT

public:
    explicit ImageToVideoPage(QWidget *parent = nullptr);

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
    void onCreateVideo();
    // Tlačítko primární akce — zpracuje frontu, pokud v ní něco je,
    // jinak spustí přímou akci (viz updatePrimaryButtonQueueState).
    void onPrimaryAction();
    void onAddToQueue();
    void onShowQueue();
    void onProcessQueue();
    void onRemoveSelectedSource();
    void onSourceRowClicked(QListWidgetItem *item);

private:
    struct ImageSource {
        QString path;
        int width = 0, height = 0;
        QImage thumbnail;

        // Vlastní nastavení každého obrázku — index vybrané položky v dané
        // roletce (dekóduje se až v buildJobsFromSources).
        int rotationIndex = 0;
        int resizeIndex = 0;
        int durationIndex = 0;
        int codecIndex = 0;
        QString outputDirId;
        int existingFileIndex = 0;
        QString outputFileName;
    };

    void createLayout();
    void setupConnections();
    void saveComboSetting(const QString &key, int index);

    // Nový zdroj dostane nastavení podle naposledy použitých hodnot
    // (QSettings).
    void applyDefaultsToSource(ImageSource &src);

    // Přepne, který obrázek v m_sources se právě zobrazuje/edituje —
    // načte ho do m_imageDrop (synchronní) a zavolá syncUiFromActiveSource().
    void switchActiveSource(int newIndex);

    // Naplní roletky/pole z m_sources[m_activeIndex] (QSignalBlocker),
    // znovu aplikuje otočení (openImage() ho resetuje na 0) a přepočítá
    // metadata panel + výstupní kolize. Nevolá openImage() — obrázek už
    // musí být v m_imageDrop načtený.
    void syncUiFromActiveSource();

    // Přidá cesty do m_sources (dedup, rozměry+náhled přes QImageReader
    // bez plného dekódování — stejný vzor jako ImageResizePage::addSourcePaths).
    void addSourcePaths(const QStringList &paths);

    // Přepočítá text položky "Originální" v roletce rozlišení a metadata
    // panel podle aktuálně načteného (otočeného) obrázku.
    void applyRotationPreview();

    // Vypočítá cílový rozměr videa (fit-to-box podle zadané roletky
    // rozlišení) pro zadaný zdrojový obrázek.
    // Bere jen rozměry, ne celý QImage — kontrola upscalu je počítá pro
    // každý vložený obrázek a dřív si kvůli tomu vyráběla prázdný QImage
    // ve zdrojovém rozlišení (u 24Mpx fotky ~96 MB alokovaných a hned
    // zahozených, u dávky násobek).
    void computeTargetSize(int resizeIndex, int sourceW, int sourceH,
                            int &targetW, int &targetH) const;

    // Přepíše text VŠECH položek m_resizeCombo (ne jen "Originální") na
    // skutečný výsledek computeTargetSize() pro zadané (otočené) rozměry
    // zdroje — u zdroje na výšku box uvnitř computeTargetSize() prohodí
    // orientaci, takže natvrdo napsané "1920×1080" by pak neodpovídalo
    // tomu, co appka doopravdy vyrobí (viz konzultace s uživatelem).
    // Volá se ze stejných míst jako applyRotationPreview() — při změně
    // otočení i při přepnutí na jiný vložený zdroj.
    void updateResizeComboLabels(int sourceW, int sourceH);

    // OutputPathResolver pro všechny aktuálně vložené zdroje najednou —
    // každý se svým vlastním výstupním adresářem/politikou/názvem.
    std::vector<OutputPathResolver::Result> resolveAllOutputs() const;

    void updateOutputConflictCheck();

    // Text a povolení tlačítka primární akce — "Zpracovat úkoly ve
    // frontě" a vždy povoleno, pokud fronta není prázdná (samostatné
    // tlačítko "Zpracovat" appka nemá, tohle ho nahrazuje), jinak
    // původní text a `readyWithoutQueue`.
    void updatePrimaryButtonQueueState(bool readyWithoutQueue);

    // Sestaví jeden Job pro KAŽDÝ vložený zdroj z jeho vlastního uloženého
    // nastavení — nahrazuje dřívější "jeden obrázek, jeden Job".
    bool buildJobsFromSources(std::vector<ImageToVideoWorker::Job> &outJobs, bool warnOnUpscale);

    void runEncodeSession(std::vector<ImageToVideoWorker::Job> jobs);

    // Cesta odpovídající aktuálně vybrané položce v m_outputDirCombo — viz
    // OutputFolderPage::currentOutputDir().
    QString resolveOutputDir() const;

    void refreshQueueDialog();

    // Znovu naplní m_sourceList z m_sources (thumbnail + shrnutí).
    void refreshSourceList();

    // Vrátí stránku do stavu bez zdrojů — po úspěšném zpracování/zařazení
    // do fronty i po odebrání posledního zdroje ze seznamu.
    void clearSources();

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_openImageBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;
    QString m_guideSamplePath;  // ukázkový obrázek z průvodce (odebere se po jeho skončení)
    QPushButton *m_helpBtn = nullptr;

    ImageDropWidget *m_imageDrop = nullptr;
    ImageMetadataPanel *m_imageMetadata = nullptr;

    std::vector<ImageSource> m_sources;
    // Který zdroj m_sources se právě zobrazuje/edituje; -1 když je
    // m_sources prázdné.
    int m_activeIndex = -1;

    QWidget *m_sourceListContainer = nullptr;
    QListWidget *m_sourceList = nullptr;
    QPushButton *m_removeSourceBtn = nullptr;

    QComboBox *m_rotationCombo = nullptr;
    QComboBox *m_resizeCombo = nullptr;
    QComboBox *m_durationCombo = nullptr;
    QComboBox *m_outputDirCombo = nullptr;
    QComboBox *m_existingFileCombo = nullptr;
    QComboBox *m_codecCombo = nullptr;
    QPushButton *m_manageLocationsBtn = nullptr;
    QPushButton *m_resetSettingsBtn = nullptr;
    QPushButton *m_createVideoBtn = nullptr;
    QPushButton *m_addToQueueBtn = nullptr;
    QPushButton *m_showQueueBtn = nullptr;
    QLineEdit *m_outputFileNameEdit = nullptr;
    QLabel *m_existingFileWarningLabel = nullptr;

    // Skrývá celou sekci nastavení (roletky + reset), dokud není vložený
    // aspoň jeden obrázek.
    QWidget *m_settingsContainer = nullptr;

    bool m_hasBlockingConflict = false;

    struct QueuedItem {
        ImageToVideoWorker::Job job;
        QImage thumbnail;
        QString summary;
    };
    std::vector<QueuedItem> m_queue;
    QueueDialog *m_queueDialog = nullptr;
};
