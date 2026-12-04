#pragma once

#include <QWidget>

class VideoPlayerWidget;
class MetadataPanel;
class ComparisonPanel;
class SimpleSlider;
class QPushButton;
class QLabel;
class QScrollArea;
struct VideoMetadata;

// Stránka nástroje "Porovnání videí" — přenesená funkce Video Comparatoru
// (core logika viz src/core/ComparisonEngine). Tlačítko "← Zpět" vrací na
// launcher.
class ComparisonPage : public QWidget {
    Q_OBJECT

public:
    explicit ComparisonPage(QWidget *parent = nullptr);

signals:
    void backRequested();

private slots:
    void onOpenLeftVideo();
    void onOpenRightVideo();
    void onPlayPause();
    void onStop();
    void onCompare();
    void onShowHelp();
    void startGuide();

private:
    void createLayout();
    void setupConnections();
    void updateMetadataMismatch();  // červené podbarvení odlišných hodnot

    // Zablokuje ovládací tlačítka po dobu porovnávání — zabraňuje opuštění
    // stránky (a tím jejímu zničení přes deleteLater) nebo spuštění dalšího
    // porovnání, dokud běží to předchozí (QApplication::processEvents()
    // v onCompare() by jinak takové kliky nechal projít).
    void setControlsEnabled(bool enabled);

    // Přehrávání má smysl až s načteným videem, porovnání až s oběma —
    // volá se po každé změně stavu přehrávačů (načtení/chyba) i po
    // dokončení porovnání, kdy se ovládání zase odemyká.
    void updatePlaybackControlsState();

    // Po načtení nového videa (kteréhokoli) vrátí posuvník na začátek a
    // přenastaví rozsah podle délky — jinak by zůstal na pozici z videa,
    // které už tam není.
    void resetSeekSlider();

    // Nativní dialog pro výběr souboru (NSOpenPanel) se na macOS nespolehlivě
    // neotevře, pokud právě běží načítání videa na pozadí (VideoOpenWorker) —
    // ať už ve stejném přehrávači, nebo v tom druhém. Řešení: dokud něco
    // běží, klik na "Otevřít video" jen zapamatuje, který přehrávač se má
    // příště otevřít (přepíše případný starší zapamatovaný klik, nehromadí
    // se), a spustí se to samo, jakmile doběhne poslední rozběhnuté
    // načítání (viz onAnyLoadFinished()).
    enum class PendingSlot { None, Left, Right };
    PendingSlot m_pendingOpenSlot = PendingSlot::None;
    int m_loadingCount = 0;
    void onAnyLoadStarted();
    void onAnyLoadFinished();

    VideoPlayerWidget *m_playerLeft = nullptr;
    VideoPlayerWidget *m_playerRight = nullptr;

    MetadataPanel *m_metadataLeft = nullptr;
    MetadataPanel *m_metadataRight = nullptr;

    ComparisonPanel *m_comparisonPanel = nullptr;

    QPushButton *m_backBtn = nullptr;
    QPushButton *m_openLeftBtn = nullptr;
    QPushButton *m_openRightBtn = nullptr;
    QPushButton *m_playPauseBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_compareBtn = nullptr;
    QPushButton *m_helpBtn = nullptr;
    QPushButton *m_guideBtn = nullptr;

    SimpleSlider *m_seekSlider = nullptr;
    QWidget *m_seekRow = nullptr;  // popisek + posuvník, skrytý dokud není video
    QScrollArea *m_scrollArea = nullptr;

    bool m_isPlaying = false;
};
