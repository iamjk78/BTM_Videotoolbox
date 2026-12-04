#pragma once

#include "../core/FFmpegWrapper.hpp"
#include "../core/FrameDecoder.hpp"
#include "../core/FrameConverter.hpp"
#include "../core/VideoMetadata.hpp"
#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QOpenGLVertexArrayObject>
#include <QString>
#include <QStringList>
#include <atomic>
#include <memory>

class QTimer;
class QLabel;
class QImage;
class QThread;

class VideoPlayerWidget : public QOpenGLWidget, protected QOpenGLFunctions {
    Q_OBJECT

public:
    // Přípona videosouboru, kterou akceptujeme (drag&drop i dialog).
    static bool isVideoFile(const QString &path);

public:
    explicit VideoPlayerWidget(QWidget *parent = nullptr);
    ~VideoPlayerWidget();

    // Otevírání běží vždy asynchronně (na pozadí) — appka zůstává použitelná
    // i u velkých/síťových souborů a jde hned začít otevírat další video
    // (viz VideoOpenWorker). analyzeExtendedInfo = true navíc spočítá GOP/
    // CFR a další doplňkové informace (viz FFmpegWrapper::getMetadata) —
    // zapíná se přes setAnalyzeExtendedInfo(), potřebuje to jen karta
    // "Prozkoumat video", ne Porovnání videí.
    void openVideo(const std::string &filePath);
    void closeVideo();

    void setAnalyzeExtendedInfo(bool enabled) { m_analyzeExtendedInfo = enabled; }

    // Text nápovědy v prázdném stavu (bez videa, mimo aktivní drag&drop) —
    // výchozí zmiňuje "tlačítko nahoře", což neplatí všude (Videowall má
    // tlačítko pro vložení videa dole pod náhledem, ne v toolbaru nahoře).
    void setEmptyHintText(const QString &text) { m_emptyHintText = text; updateOverlay(); }

    // Otočí zobrazený náhled (0/90/-90/180°) — čistě vizuální, nemění
    // dekódovaná data ani metadata; slouží k tomu, aby uživatel viděl
    // (ve VideoToH26xPage), jak bude vypadat výsledek po otočení, ještě
    // před spuštěním kódování. currentFrameImage() vrací frame se stejným
    // otočením (zoom náhled tak zůstává konzistentní s tím, co je vidět
    // v přehrávači).
    void setPreviewRotationDegrees(int degrees);

    void play();
    void pause();
    bool isPlaying() const { return m_isPlaying; }
    bool hasVideo() const { return m_ffmpeg && m_ffmpeg->isFileOpen(); }

    VideoMetadata metadata() const { return m_metadata; }
    int64_t currentPositionMs() const { return m_currentPtsMs; }

    // Aktivní dekodér: "videotoolbox", "cuda", "software"… nebo "—".
    QString accelerationInfo() const;

    // Seek na pozici v ms (od začátku). Dekóduje nejbližší frame a zobrazí ho.
    void seekToMs(int64_t positionMs);

    // Aktuálně zobrazený frame jako QImage (kopie, nezávislá na dalším
    // dekódování). Null obraz, pokud není žádné video otevřené.
    QImage currentFrameImage() const;

signals:
    void videoOpening();  // Emituje se když se video začíná otevírat (před načtením)
    // Vlákno na pozadí (VideoOpenWorker) doopravdy skončilo — na rozdíl
    // od metadataLoaded()/videoOpened()/errorOccurred() (ty se emitují,
    // jakmile dorazí výsledek, ale samotné QThread ještě chvíli doběhává
    // po zavolání quit()) je tohle jediný spolehlivý okamžik, kdy už na
    // pozadí appky neběží žádné FFmpeg vlákno — teprve pak je bezpečné
    // zkusit zobrazit nativní dialog pro výběr souboru (viz ComparisonPage).
    void backgroundWorkFinished();
    // Kliknutí levým tlačítkem myši na plochu přehrávače — volající podle
    // hasVideo() rozhodne, jestli otevřít soubor, nebo zvětšit aktuální frame.
    void clicked();
    void metadataLoaded(const VideoMetadata &meta);
    void positionChanged(int64_t positionMs);
    void playbackFinished();
    void errorOccurred(const QString &message);
    // Video se v pořádku otevřelo, ale má neobvyklý kodek — nekritické
    // upozornění, appka video přesto přehraje (#25).
    void unusualCodecWarning(const QString &codecName);

signals:
    // Emitováno po úspěšném otevření videa (i drag&drop) — MainWindow může
    // reagovat (např. status bar).
    void videoOpened();

    // Bylo dropnuto víc platných video souborů najednou — první z nich se
    // otevře rovnou (přímo v openVideo(), beze změny stávajícího chování),
    // tenhle signál nese ZBYLÉ cesty. Nikdo ho neposlouchající stránka (dnes
    // všechny jednosouborové nástroje) se chová identicky jako dřív — zbytek
    // se tiše zahodí. Používá VideoToGifPage (víc zdrojů najednou).
    void multipleFilesDropped(const QStringList &remainingPaths);

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

    // Drag & drop videosouboru přímo do plochy přehrávače.
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private slots:
    void onPlaybackTick();

private:
    void loadNextFrame();                 // dekóduje + konvertuje další frame do m_currentFrame
    void uploadTextureIfNeeded();
    void setupShaders();
    void setupQuad();
    void updateOverlay();                 // prázdný stav / drag nápověda

    // shared_ptr, ne unique_ptr — vznikají na VideoOpenWorker vlákně na
    // pozadí a musí se pak "předat" zpátky na GUI vlákno signálem
    // (Qt queued spojení kopíruje argumenty, unique_ptr by nešel použít).
    std::shared_ptr<FFmpegWrapper> m_ffmpeg;
    std::shared_ptr<FrameDecoder> m_decoder;
    FrameConverter m_converter;
    VideoMetadata m_metadata;

    // Otevírání videa na pozadí (viz VideoOpenWorker) — m_openGeneration
    // se při každém openVideo() zvýší, ať appka pozná a zahodí výsledek
    // dřívějšího otevírání, pokud mezitím uživatel stihl kliknout na
    // otevření jiného videa ve stejném přehrávači.
    QThread *m_openThread = nullptr;
    int m_openGeneration = 0;
    // Příznak, kterým se dá dobíhající otevírání požádat o ukončení —
    // viz stopOpenThread(). Sdílený s workerem (ten může zaniknout dřív).
    std::shared_ptr<std::atomic<bool>> m_openAbort;

    // Ukončí případné otevírání na pozadí. Nejdřív ho požádá o přerušení
    // (interrupt callback ve FFmpegu + kontroly v analýze), teprve pak na
    // něj krátce počká — bez toho čekání trvalo tak dlouho, jak dlouho
    // trvalo otevření celého souboru, a GUI po tu dobu stálo.
    void stopOpenThread();
    bool m_analyzeExtendedInfo = false;

    QTimer *m_playbackTimer = nullptr;
    bool m_isPlaying = false;
    int64_t m_currentPtsMs = 0;
    // Nastaví se při KTERÉMKOLI zjištění konce (pts dosáhl durationMs,
    // nebo dekodér narazil na skutečné EOF dřív, než pts na durationMs
    // vůbec dorazil — u některých souborů se to liší o pár ms) — play()
    // podle něj pozná, že má před spuštěním přetočit na začátek, místo
    // spoléhání jen na porovnání pts/durationMs (viz play()).
    bool m_reachedEnd = false;
    int64_t m_lastSeekPositionMs = 0;  // Sledování direction (dopředu vs dozadu)

    // GL prostředky
    QOpenGLShaderProgram m_program;
    QOpenGLBuffer m_vbo{QOpenGLBuffer::VertexBuffer};
    QOpenGLVertexArrayObject m_vao;
    GLuint m_texture = 0;
    bool m_glInitialized = false;

    FrameConverter::RgbaImage m_currentFrame;
    bool m_frameDirty = false;

    // Rozměry naposledy nahrané textury — VŽDY neotočené (otočení dělá
    // shader, ne CPU, viz uploadTextureIfNeeded/paintGL). Pro aspect-ratio
    // výpočet v paintGL se u ±90° musí prohodit, protože textura sama
    // prohozená není.
    int m_previewRotationDegrees = 0;
    int m_displayWidth = 0;
    int m_displayHeight = 0;

    // Drag & drop
    QLabel *m_overlayLabel = nullptr;
    bool m_dragActive = false;
    QString m_emptyHintText = "Přetáhni sem video\nnebo použij tlačítko nahoře, nebo klikni sem";
};

// Hromadné vkládání víc videí najednou: openVideo() je asynchronní, takže
// se cesty otevírají po jedné — první rovnou, zbytek čeká ve frontě a
// posouvá se dál z handlerů videoOpened/errorOccurred (ať jeden vadný
// soubor v dávce nezastaví zbytek).
//
// Šest stránek (Převod videa, Zkrácení, Video na GIF, Náhledy videa,
// Prozkoumat video, Spojování) mělo tyhle čtyři řádky bajtově shodné,
// každá ve vlastní kopii.
inline void openNextPendingVideo(QStringList &pendingPaths, VideoPlayerWidget *player) {
    if (pendingPaths.isEmpty()) {
        return;
    }
    player->openVideo(pendingPaths.takeFirst().toStdString());
}
