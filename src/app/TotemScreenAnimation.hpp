#pragma once

#include "AnimatedTileIcon.hpp"

// Animace pro kartu "Test spotu pro totem 31015": úzký vysoký LCD monitor
// (poměr stran obrazovky 4,5:16, jako u fyzických stretch monitorů na
// výšku, pro které se grafika kontroluje) — na jeho obrazovce plynule
// projíždějí shora dolů filmové klapky, jako by appka procházela
// jednotlivé snímky grafiky ke kontrole. Plné/živé barvy — nástroj je
// dostupný.
class TotemScreenAnimation : public AnimatedTileIcon {
    Q_OBJECT

public:
    explicit TotemScreenAnimation(QWidget *parent = nullptr);
    ~TotemScreenAnimation() override { stopRendering(); }  // úloha na worker vlákně volá virtuální renderFrame()

protected:
    QImage renderFrame(qreal t, QSize size) const override;
};
