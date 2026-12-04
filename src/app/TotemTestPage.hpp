#pragma once

#include <QWidget>
#include <QString>

class TotemSourcePanel;
class HalfCropView;
class QPushButton;
class QGridLayout;
class SimpleSlider;

// Stránka nástroje "Test spotu pro totem 31015" — dvě plochy pro obrázek
// nebo video 1920×1080 (horní a spodní polovina totemu, každá může být
// prázdná). Pod nimi jsou u každého zdroje dva náhledy otočené o 90° doleva,
// vedle sebe: co z něj bude na totemu vidět (horní polovina zdroje) a co ne
// (dolní polovina). Náhledy druhého zdroje navazují bez mezery pod náhledy
// prvního. Čistý prohlížeč — žádné nastavení, výstupní soubory ani fronta.
class TotemTestPage : public QWidget {
    Q_OBJECT

public:
    explicit TotemTestPage(QWidget *parent = nullptr);

signals:
    void backRequested();

protected:
    // Drop obrázku i videa řeší stránka sama (plochy mají vlastní příjem
    // vypnutý) — soubor jde do plochy pod kurzorem, jinak do první prázdné.
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void onOpenFile(TotemSourcePanel *target);
    void onPlayPause();
    void onStop();
    void onShowHelp();
    void startGuide();

private:
    static constexpr int kSourceCount = 2;

    void createLayout();
    void setupConnections();
    void updatePlaybackControls();
    void updateViewsVisibility();
    bool anyPlaying() const;

    TotemSourcePanel *m_panels[kSourceCount] = {};
    // [zdroj][0 = viditelná horní polovina, 1 = skrytá dolní polovina]
    HalfCropView *m_views[kSourceCount][2] = {};
    QWidget *m_viewsContainer = nullptr;
    // Jediný společný posuvník pozice pro videa z obou ploch.
    SimpleSlider *m_seekSlider = nullptr;
    QWidget *m_seekRow = nullptr;

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_playPauseBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_helpBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;
};
