#pragma once

#include "VideowallWorker.hpp"
#include "QueuedWorkPage.hpp"
#include "OutputFolderPage.hpp"
#include "OutputPathResolver.hpp"
#include <QWidget>
#include <QImage>
#include <QString>
#include <array>
#include <vector>

class VideoPlayerWidget;
class QPushButton;
class QComboBox;
class QLineEdit;
class QLabel;
class QueueDialog;

// Stránka nástroje "Videowall 2×2" — složí 1 až 4 FullHD videa (v pevných
// pozicích 2×2 mřížky, prázdná pozice = černá) do jednoho 4K videa beze
// změny rozměru (4K = přesně 2×2×FullHD), viz core/VideowallEncoder.
// UI/UX vychází z VideoMergePage (fronta, progress/pauza/zrušení, ověření
// výstupu), ale se 4 nezávislými VideoPlayerWidget sloty místo jednoho
// postupně přidávaného seznamu — pozice se volí kliknutím/přetažením na
// konkrétní blok, ne pořadím přidání.
class VideowallPage : public QWidget, public QueuedWorkPage, public OutputFolderPage {
    Q_OBJECT

public:
    explicit VideowallPage(QWidget *parent = nullptr);

    bool hasUnfinishedQueue() const override { return !m_queue.empty(); }
    void clearQueue() override;
    void startGuide();
    QString currentOutputDir() const override { return resolveOutputDir(); }

signals:
    void backRequested();

private slots:
    void onShowHelp();
    void onResetSettings();
    void onManageOutputLocations();
    void onBuildVideowall();
    // Tlačítko primární akce — zpracuje frontu, pokud v ní něco je,
    // jinak spustí přímou akci (viz updatePrimaryButtonQueueState).
    void onPrimaryAction();
    void onAddToQueue();
    void onShowQueue();
    void onProcessQueue();
    void onPlayPauseAll();
    void onStopAll();

private:
    void createLayout();
    void setupConnections();
    void saveComboSetting(const QString &key, int index);
    void restoreComboSettings();

    QString resolveOutputDir() const;

    // Sestaví dotaz pro OutputPathResolver — sourcePath necháváme prázdné
    // (obsazených pozic může být víc), všechny jdou do protectedSources
    // spolu se zdroji/výstupy úkolů už čekajících ve frontě.
    OutputPathResolver::Request buildResolverRequest(const QString &fileName) const;

    void updateOutputConflictCheck();

    // Text a povolení tlačítka primární akce — "Zpracovat úkoly ve
    // frontě" a vždy povoleno, pokud fronta není prázdná (samostatné
    // tlačítko "Zpracovat" appka nemá, tohle ho nahrazuje), jinak
    // původní text a `readyWithoutQueue`.
    void updatePrimaryButtonQueueState(bool readyWithoutQueue);

    // Prvních 5 znaků ze jména KAŽDÉ obsazené pozice (v pořadí LH,PH,LD,PD),
    // spojeno bez oddělovače — stejná konvence jako "Spojování videí".
    void updateDefaultFileName();

    // Aktualizuje popisek + tlačítko Odebrat pro pozici `slot` podle
    // aktuálního stavu jejího přehrávače, a viditelnost sekce nastavení
    // podle toho, jestli je obsazená aspoň jedna pozice.
    void updateSlotState(int slot);

    void onSlotClicked(int slot);
    void onAddVideoToSlot(int slot);
    void onRemoveSlot(int slot);

    // Vrátí stránku do stavu bez videí — po úspěšném předání jobu (spuštění
    // i zařazení do fronty), stejný důvod jako u "Spojování videí": 1–4
    // zdroje tvoří jeden spotřebovaný úkol.
    void clearSlots();


    // Sestaví Job z aktuálně obsazených slotů. Při rozdílné délce
    // obsazených pozic (nad toleranci) se zeptá dialogem, jestli zkrátit
    // na nejkratší, nebo zrušit — vrací false při zrušení uživatelem i
    // při jakékoli jiné chybě (stejně jako VideoMergePage::buildJobFromSources).
    bool buildJobFromSlots(VideowallWorker::Job &outJob);

    // Preflight kontrola volné RAM před spuštěním enkódování — 4K skládání
    // má naměřenou špičku ~3,4 GB (viz core/SystemUsageMonitor), nezávisle
    // na délce/velikosti zdrojů. Pod prahem zobrazí dialog s možností
    // pokračovat i tak, nebo zrušit. Vrací true, pokud se má pokračovat.
    bool hasEnoughMemoryForEncode();

    void runEncodeSession(std::vector<VideowallWorker::Job> jobs);

    void refreshQueueDialog();

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_playPauseAllBtn = nullptr;
    QPushButton *m_stopAllBtn = nullptr;
    QPushButton *m_helpBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;
    bool m_isPlayingAll = false;

    // Pořadí: 0 = levá horní, 1 = pravá horní, 2 = levá dolní, 3 = pravá dolní.
    std::array<VideoPlayerWidget *, 4> m_players{};
    std::array<QLabel *, 4> m_slotInfoLabels{};
    std::array<QPushButton *, 4> m_slotAddBtns{};
    std::array<QPushButton *, 4> m_slotRemoveBtns{};

    QComboBox *m_codecCombo = nullptr;
    QComboBox *m_bitrateCombo = nullptr;
    QComboBox *m_outputDirCombo = nullptr;
    QComboBox *m_existingFileCombo = nullptr;
    QPushButton *m_manageLocationsBtn = nullptr;
    QPushButton *m_resetSettingsBtn = nullptr;
    QPushButton *m_buildBtn = nullptr;
    QPushButton *m_addToQueueBtn = nullptr;
    QPushButton *m_showQueueBtn = nullptr;
    QLineEdit *m_outputFileNameEdit = nullptr;
    QLabel *m_existingFileWarningLabel = nullptr;

    QWidget *m_settingsContainer = nullptr;

    // Ať live kontrola (updateOutputConflictCheck) ví, jestli má
    // Sestavit/Přidat do fronty zablokovat kvůli blokující kolizi cest.
    bool m_hasBlockingConflict = false;

    struct QueuedItem {
        VideowallWorker::Job job;
        QImage thumbnail;
        QString summary;
    };
    std::vector<QueuedItem> m_queue;
    QueueDialog *m_queueDialog = nullptr;
};
