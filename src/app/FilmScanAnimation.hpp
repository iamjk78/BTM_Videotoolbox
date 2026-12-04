#pragma once

#include "AnimatedTileIcon.hpp"

// Animace pro kartu "Prozkoumat video": filmový pás s perforací a
// políčky, po kterém putuje lupa a "zaostřuje" na různé jeho části.
// Plné/živé barvy — nástroj je dostupný.
class FilmScanAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit FilmScanAnimation(QWidget *parent = nullptr);
    ~FilmScanAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
