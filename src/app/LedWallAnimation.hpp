#pragma once

#include "AnimatedTileIcon.hpp"

// Animace pro kartu "LED Shopfront 31051": LED obrazovka kolem vstupu do
// prodejny (široká stěna s obloukovým otvorem uprostřed a dvěma obsahovými
// plochami po stranách). Celá stěna plynule přechází mezi dvěma kampaněmi
// (červená ↔ světle modrá), postranní plochy a nadpis nad vstupem se mění
// spolu s ní.
class LedWallAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit LedWallAnimation(QWidget *parent = nullptr);
    ~LedWallAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
