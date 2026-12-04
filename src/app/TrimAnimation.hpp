#pragma once

#include "AnimatedTileIcon.hpp"

// Animace pro kartu "Zkrácení videa": časová osa s pevnou ponechanou
// částí (10 s) a přebytečnou částí za nůžkami, jejíž šířka plynule
// osciluje — znázorňuje opakované "odstřižení" konce videa. Tlumené
// barvy — nástroj zatím není dostupný.
class TrimAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit TrimAnimation(QWidget *parent = nullptr);
    ~TrimAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
