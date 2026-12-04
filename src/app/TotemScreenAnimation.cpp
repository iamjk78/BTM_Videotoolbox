#include "TotemScreenAnimation.hpp"
#include <QPainter>
#include <cmath>
#include <array>

namespace {
// Poměr stran obrazovky fyzického stretch monitoru, pro který appka
// grafiku kontroluje — 4,5:16 (úzký, na výšku).
constexpr qreal kScreenAspect = 4.5 / 16.0;
constexpr int kClapperCount = 2;
}

TotemScreenAnimation::TotemScreenAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage TotemScreenAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);

    const qreal cx = size.width() / 2.0;

    // Jen samotný monitor (žádný stojan) — obrazovka v poměru 4,5:16 s
    // černým obvodovým rámečkem, jak visí na stěně/totemu.
    const qreal screenH = 74;
    const qreal screenW = screenH * kScreenAspect;
    const qreal bezelPad = 5;
    const qreal bezelW = screenW + 2 * bezelPad;
    const qreal bezelH = screenH + 2 * bezelPad;

    const qreal bezelX = cx - bezelW / 2.0;
    const qreal bezelY = (size.height() - bezelH) / 2.0;
    const qreal screenX = bezelX + bezelPad;
    const qreal screenY = bezelY + bezelPad;

    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#2b2f36"));
    p.drawRoundedRect(QRectF(bezelX, bezelY, bezelW, bezelH), 4, 4);

    const QRectF screenRect(screenX, screenY, screenW, screenH);
    p.setBrush(QColor("#2f6fb3"));
    p.drawRect(screenRect);

    // Filmové klapky plynule projíždějí obrazovkou shora dolů (appka
    // "prochází" jednotlivé snímky grafiky ke kontrole) a nad/pod okrajem
    // obrazovky se oříznou — clip na screenRect místo ruční viditelnosti.
    p.setClipRect(screenRect);

    const qreal clapperW = screenW - 4;
    const qreal clapperTopH = 4;
    const qreal clapperBodyH = 9;
    const qreal clapperH = clapperTopH + clapperBodyH;
    const qreal cycleLen = screenH + clapperH;
    const qreal speed = 24.0;  // px/s — jeden průjezd obrazovkou ~3,6 s

    constexpr std::array<qreal, kClapperCount> kPhaseOffsets = {0.0, 0.5};
    for (int i = 0; i < kClapperCount; ++i) {
        const qreal phase = kPhaseOffsets[static_cast<size_t>(i)] * cycleLen;
        const qreal y = std::fmod(t * speed + phase, cycleLen) - clapperH;
        const qreal x = screenX + (screenW - clapperW) / 2.0;

        p.setBrush(QColor("#2b2f36"));
        p.drawRoundedRect(QRectF(x, y + clapperTopH, clapperW, clapperBodyH), 1.5, 1.5);

        p.setBrush(Qt::white);
        p.drawRect(QRectF(x, y, clapperW, clapperTopH));
        p.setBrush(QColor("#2b2f36"));
        const qreal stripeW = clapperW / 4.0;
        p.drawRect(QRectF(x + stripeW, y, stripeW, clapperTopH));
        p.drawRect(QRectF(x + 3 * stripeW, y, stripeW, clapperTopH));
    }

    p.setClipping(false);
    return img;
}
