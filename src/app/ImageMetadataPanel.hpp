#pragma once

#include <QWidget>
#include <QImage>

class QLabel;

// Zobrazuje informace o načteném obrázku (název, rozlišení, formát,
// velikost) — obdoba MetadataPanel pro video. Kliknutím na název se
// obrázek ukáže ve Finderu/Průzkumníku, jako by ho tam uživatel sám
// vybral (aktivní/vybraný soubor).
class ImageMetadataPanel : public QWidget {
    Q_OBJECT

public:
    explicit ImageMetadataPanel(QWidget *parent = nullptr);

    void setImage(const QImage &image, const QString &filePath);
    void clear();

private slots:
    void onNameClicked();

private:
    void createLayout();

    QLabel *m_nameLabel = nullptr;
    QLabel *m_resolutionLabel = nullptr;
    QLabel *m_aspectRatioLabel = nullptr;
    QLabel *m_formatLabel = nullptr;
    QLabel *m_sizeLabel = nullptr;
    QLabel *m_qualityLabel = nullptr;

    QString m_filePath;
};
