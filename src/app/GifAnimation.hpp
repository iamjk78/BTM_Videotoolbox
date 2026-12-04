#pragma once

#include "AnimatedTileIcon.hpp"

// Animace pro kartu "Video na GIF": tři snímky pod ikonou se postupně
// rozsvěcují zleva doprava (simulace cyklení snímků) + jemný symbol
// nekonečné smyčky. Tlumené barvy — nástroj zatím není dostupný.
class GifAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit GifAnimation(QWidget *parent = nullptr);
    ~GifAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
