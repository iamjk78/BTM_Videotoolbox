#pragma once

#include <QWidget>
#include <QImage>
#include <QStringList>

class QLabel;

// Plocha pro přetažení/vložení jednoho statického obrázku — obdoba
// VideoPlayerWidget, ale bez OpenGL/FFmpeg (Qt umí obrázky načíst nativně).
class ImageDropWidget : public QWidget {
    Q_OBJECT

public:
    // Přípona obrázku, kterou akceptujeme (drag&drop i dialog).
    static bool isImageFile(const QString &path);

    explicit ImageDropWidget(QWidget *parent = nullptr);

    void openImage(const std::string &filePath);
    bool hasImage() const { return !m_image.isNull(); }
    QString currentFilePath() const { return m_filePath; }

    // Vrátí plochu do prázdného stavu (žádný obrázek zobrazený) — obdoba
    // VideoPlayerWidget::closeVideo(). Nutné volat po vyprázdnění fronty/
    // seznamu zdrojů, jinak by poslední zobrazený obrázek zůstal
    // vykreslený, i když už appka žádný zdroj nedrží.
    void clearImage();

    // Náhled otočení (0/90/-90/180°) — otáčí se jen zobrazený/vrácený
    // obraz, originální data zůstávají beze změny.
    void setRotationDegrees(int degrees);
    int rotationDegrees() const { return m_rotationDegrees; }

    // Aktuálně zobrazený obraz VČETNĚ náhledového otočení — to, co
    // uživatel vidí (a co se použije pro zoom/výpočet rozměrů po otočení).
    QImage currentImage() const;

signals:
    void imageOpening();  // Emituje se, když se obrázek začíná otevírat
    // Kliknutí levým tlačítkem myši na prázdnou plochu — volající podle
    // hasImage() rozhodne, jestli otevřít soubor.
    void clicked();
    void imageOpened();
    void errorOccurred(const QString &message);

    // Bylo dropnuto víc platných obrázků najednou — první se otevře rovnou
    // (přímo v openImage(), beze změny stávajícího chování), tenhle signál
    // nese ZBYLÉ cesty. Nikdo ho neposlouchající stránka (dnes "Obrázek na
    // video") se chová identicky jako dřív — zbytek se tiše zahodí.
    // Používá ImageResizePage (víc obrázků najednou).
    void multipleFilesDropped(const QStringList &remainingPaths);

protected:
    void paintEvent(QPaintEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    void updateOverlay();
    QImage displayImage() const;

    QImage m_image;
    QString m_filePath;
    int m_rotationDegrees = 0;
    QLabel *m_overlayLabel = nullptr;
    bool m_dragActive = false;
};
