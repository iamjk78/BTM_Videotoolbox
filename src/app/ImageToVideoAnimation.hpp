#pragma once

#include "AnimatedTileIcon.hpp"

// Animace pro kartu "Obrázek na video": obrázek se pomalu pootáčí
// (odkaz na volbu otočení) a jednosměrně "přetéká" do video ikony
// (na rozdíl od obousměrného toku u porovnávání). Tlumené barvy —
// nástroj zatím není dostupný.
class ImageToVideoAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit ImageToVideoAnimation(QWidget *parent = nullptr);
    ~ImageToVideoAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
