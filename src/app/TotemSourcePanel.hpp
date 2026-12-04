#pragma once

#include <QImage>
#include <QString>
#include <QWidget>
#include <cstdint>

class VideoPlayerWidget;
class ImageDropWidget;
class QLabel;
class QStackedLayout;

// Jedna vstupní plocha stránky "Test spotu pro totem 31015": nadpis, plocha
// pro obrázek nebo video 1920×1080 px, informace o souboru a u videa
// posuvník pozice. Stránka drží dvě takové plochy (horní a spodní polovina
// totemu); každá posílá svůj aktuální snímek ven signálem frameChanged().
class TotemSourcePanel : public QWidget {
    Q_OBJECT

public:
    // Plocha přijme jen zdroj přesně requiredWidth × requiredHeight px.
    TotemSourcePanel(const QString &title, int requiredWidth, int requiredHeight,
                     QWidget *parent = nullptr);

    // Nový zdroj nahradí předchozí; nevyhovující rozlišení ukáže hlášku
    // a plochu nechá prázdnou.
    void openPath(const QString &path);

    // Šířka plochy náhledu v px (výška 16:9); výchozí 400.
    void setDisplayWidth(int width);

    bool hasContent() const { return m_hasContent; }
    bool hasVideo() const { return m_hasVideo; }
    bool isPlaying() const { return m_playing; }
    int64_t durationMs() const { return m_durationMs; }
    // Cesta ke vloženému souboru (prázdná, když je plocha prázdná) a u
    // obrázku jeho pixely (u videa a prázdné plochy je obrázek null).
    QString filePath() const;
    QImage sourceImage() const;
    // Posun videa na čas (oříznutý na jeho délku); u obrázku nic nedělá.
    void seekToMs(int64_t ms);

    void play();
    void pause();
    void stop();

signals:
    // Prázdný snímek = plocha je prázdná.
    void frameChanged(const QImage &frame);
    // Zdroj byl vložen nebo odstraněn (mění se dostupnost ovládání).
    void contentChanged();
    void playbackFinished();
    // Pozice přehrávaného videa v ms a jeho fps (pro popisek společného posuvníku).
    void positionChanged(int64_t posMs, double fps);
    // Klik na prázdnou plochu — stránka otevře dialog pro výběr souboru.
    void openRequested();

private:
    bool acceptResolution(int width, int height, const QString &fileName);
    void showSourceInfo(const QString &fileName, int width, int height, const QString &type);
    void clearSource();

    VideoPlayerWidget *m_player = nullptr;
    ImageDropWidget *m_imageDrop = nullptr;
    QStackedLayout *m_sourceStack = nullptr;
    QLabel *m_infoLabel = nullptr;

    int m_requiredWidth;
    int m_requiredHeight;
    bool m_hasContent = false;
    bool m_hasVideo = false;
    bool m_playing = false;
    int64_t m_durationMs = 0;
};
