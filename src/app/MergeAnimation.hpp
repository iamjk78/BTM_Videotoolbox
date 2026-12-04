#pragma once

#include "AnimatedTileIcon.hpp"

// Animace pro kartu "Spojování videí": tři filmové klapky přiletí z
// různých stran doprostřed, tam se chvíli společně zatočí v kruhu a pak
// se promění v jednu velkou klapku (= výsledné spojené video) — na konci
// se velká klapka rozplyne a tři malé se objeví znovu na svých místech,
// cyklus se opakuje donekonečna. Plná (ne tlumená) barva — nástroj je
// dostupný.
class MergeAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit MergeAnimation(QWidget *parent = nullptr);
    ~MergeAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
