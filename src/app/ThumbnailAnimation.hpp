#pragma once

#include "AnimatedTileIcon.hpp"

// Animace pro kartu "Náhledy videa": video ikona s časovou osou pod ní,
// na které se cyklicky "zachytává" náhled (blikne značka + miniatura).
// Tlumené barvy — nástroj zatím není dostupný.
class ThumbnailAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit ThumbnailAnimation(QWidget *parent = nullptr);
    ~ThumbnailAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
