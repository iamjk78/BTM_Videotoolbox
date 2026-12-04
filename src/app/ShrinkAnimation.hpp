#pragma once

#include "AnimatedTileIcon.hpp"

// Animace pro kartu "Zmenšení obrázků": obrázková ikona plynule mění
// velikost mezi velkým a malým rozměrem, ohraničení kolem ní se scvrkává
// spolu s ní. Tlumené barvy — nástroj zatím není dostupný.
class ShrinkAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit ShrinkAnimation(QWidget *parent = nullptr);
    ~ShrinkAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
