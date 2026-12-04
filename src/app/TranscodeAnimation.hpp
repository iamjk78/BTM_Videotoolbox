#pragma once

#include "AnimatedTileIcon.hpp"

// Animace pro kartu "Překódování H.264": rotující indikátor zpracování
// kolem video ikony, blikající štítek H.264 a přeškrtnutý zvuk (odstranění
// zvukové stopy). Tlumené barvy — nástroj zatím není dostupný.
class TranscodeAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit TranscodeAnimation(QWidget *parent = nullptr);
    ~TranscodeAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
