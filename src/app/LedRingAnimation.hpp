#pragma once

#include "AnimatedTileIcon.hpp"

// Animace pro kartu "LED prstenec": zploštělá elipsa (válec viděný z
// mírného nadhledu — fyzicky nízký, široký pás kolem dokola, ne vysoký
// cylindr, viz poměr stran segmentů 720×240) s barevným obsahem, který
// se kónickým gradientem nepřetržitě otáčí po obvodu — video plynoucí
// kolem dokola tak, jak to appka reálně skládá ze 4 segmentů (naznačeno
// tečkami na obvodu).
class LedRingAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit LedRingAnimation(QWidget *parent = nullptr);
    ~LedRingAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
