#pragma once

#include "AnimatedTileIcon.hpp"

// Animace pro kartu "Videowall 2×2": velká "obrazovka" rozdělená na 4
// světle šedé čtvrtiny, do kterých z prostoru okolo obrazovky POSTUPNĚ
// najíždí malá filmová klapka (🎬) — nejdřív levá horní, usadí se a
// zůstane, pak pravá horní, levá dolní a pravá dolní. Po usazení všech
// čtyř se na 1 s podrží a pak se cyklus resetuje (klapky se společně
// zasunou ven) a najíždění začíná znovu od začátku — nekonečná smyčka,
// ne jednorázová animace. Tlumené barvy — nástroj zatím není dostupný.
class VideowallAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit VideowallAnimation(QWidget *parent = nullptr);
    ~VideowallAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
