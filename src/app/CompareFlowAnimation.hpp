#pragma once

#include "AnimatedTileIcon.hpp"

// Malá animace pro kartu "Porovnání videí": dva video soubory a mezi nimi
// tam a zpět plynoucí porovnávací tok dat, nad kterým se objevují otazníky.
class CompareFlowAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit CompareFlowAnimation(QWidget *parent = nullptr);
    ~CompareFlowAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
