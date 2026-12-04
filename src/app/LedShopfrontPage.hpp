#pragma once

#include <QPointer>
#include <QWidget>

class TotemSourcePanel;
class ScenarioWidget;
class KontrolaWidget;
class KodovaniWidget;
class MediaPoolStore;
class SimpleSlider;
class QPushButton;
class QTabWidget;
class QHBoxLayout;
class MediaPoolWidget;
class QComboBox;
class QLineEdit;

// Stránka nástroje "LED Shopfront 31051": dvě záložky — "Vizualizace" (tři
// plochy pro zdroj 3840×2160 px: Levá – HDMI1, Pravá – HDMI2, Center –
// HDMI3, se společným přehráváním) a zatím prázdná "Tvorba obsahu".
class LedShopfrontPage : public QWidget {
    Q_OBJECT

public:
    explicit LedShopfrontPage(QWidget *parent = nullptr);
    ~LedShopfrontPage() override;

signals:
    void backRequested();

protected:
    // Drop obrázku i videa řeší stránka sama (plochy mají vlastní příjem
    // vypnutý) — soubor jde do plochy pod kurzorem, jinak do první prázdné.
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    static constexpr int kSourceCount = 3;

    void createLayout();
    void updatePanelSizes();
    QWidget *createVisualizationTab();
    QWidget *createSettingsPanel(QWidget *parent);
    void restoreSettings();
    void setupConnections();
    void openFileFor(TotemSourcePanel *target);
    void updatePlaybackControls();
    bool anyPlaying() const;
    void onCreateVisualization();
    void onCreateContentVideo();
    void showErrorsDialog(const QStringList &errors);
    // Hlavní tlačítko v liště podle aktivní záložky (Vizualizace / Tvorba obsahu).
    void updateCreateButtons(int tabIndex);
    void showMissingFilesDialog();
    // Pool médií rozšiřuje okno aplikace (hlavní část se nezmenšuje):
    // zobrazení/skrytí a tažení za lištu mění šířku okna o stejnou hodnotu.
    void setPoolVisible(bool visible);
    void growWindowBy(int delta);
    void startGuide();
    void updatePoolDock();
    int maxPoolWidth() const;
    void onSaveContent();
    void onLoadContent();
    QWidget *sideDock() const;
    void expandWindowForPool();
    void shrinkWindowForPool();
    void onManageOutputLocations();
    void onResetSettings();
    void onPlayPause();
    void onStop();

    TotemSourcePanel *m_panels[kSourceCount] = {};
    // Společný pool médií pro karty Levá/Pravá/Center v Tvorbě obsahu.
    MediaPoolStore *m_pool = nullptr;
    ScenarioWidget *m_scenarios[3] = {};  // Levá, Pravá, Center
    KontrolaWidget *m_kontrola = nullptr;
    KodovaniWidget *m_kodovani = nullptr;
    MediaPoolWidget *m_poolPanel = nullptr;
    QPushButton *m_poolBtn = nullptr;
    QTabWidget *m_mainTabs = nullptr;
    QPointer<QWidget> m_poolHost;  // [lišta | pool] v dokovacím sloupci hlavního okna
    int m_poolWidth = 260;       // aktuální šířka panelu poolu
    int m_windowExpandedBy = 0;  // o kolik je okno kvůli poolu právě rozšířené
    SimpleSlider *m_seekSlider = nullptr;
    QWidget *m_seekRow = nullptr;

    QComboBox *m_codecCombo = nullptr;
    QComboBox *m_resolutionCombo = nullptr;
    QComboBox *m_bitrateCombo = nullptr;
    QComboBox *m_performanceCombo = nullptr;
    QComboBox *m_outputDirCombo = nullptr;
    QLineEdit *m_outputFileNameEdit = nullptr;
    QPushButton *m_manageLocationsBtn = nullptr;
    QPushButton *m_resetSettingsBtn = nullptr;

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_playPauseBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_createBtn = nullptr;
    QPushButton *m_createContentBtn = nullptr;
    QWidget *m_createGroup = nullptr;
    int m_mainTab = 0;  // aktivní hlavní záložka: 0 = Vizualizace, 1 = Tvorba obsahu
    QWidget *m_createContentGroup = nullptr;
    QWidget *m_fileGroup = nullptr;
    QPushButton *m_saveBtn = nullptr;
    QPushButton *m_loadBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;
    QPushButton *m_helpBtn = nullptr;
    QWidget *m_contentTabs = nullptr;  // SegmentedTabs podkaret Tvorby obsahu (typ je jen v .cpp)
};
