#pragma once

#include <QWidget>
#include <QImage>
#include <QString>

// Zobrazí jen vodorovný pruh zdrojového obrazu (horní nebo dolní polovinu)
// otočený o 90° doleva (na výšku, tak jak je totem fyzicky postavený),
// zmenšený na výšku widgetu — čistě náhled, zdrojová data se nemění.
// Poměr stran widgetu drží podle vybraného pruhu (viz heightForWidth()).
class HalfCropView : public QWidget {
    Q_OBJECT

public:
    enum class Half { Top, Bottom };

    HalfCropView(Half half, const QString &emptyText, QWidget *parent = nullptr);

    // Prázdný obraz = zpět do prázdného stavu. QImage je implicitně
    // sdílený, takže předání stejného snímku oběma pohledům nekopíruje data.
    void setSourceImage(const QImage &image);

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Half m_half;
    QString m_emptyText;
    QImage m_image;
};
