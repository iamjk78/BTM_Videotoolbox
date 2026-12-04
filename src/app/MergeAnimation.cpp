#include "MergeAnimation.hpp"
#include <QPainter>
#include <cmath>

namespace {
constexpr auto kClapperEmoji = "🎬";
}

MergeAnimation::MergeAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage MergeAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const qreal centerX = size.width() / 2.0;
    const qreal centerY = size.height() / 2.0;

    // Časování cyklu: 3 malé klapky přiletí z různých stran (fly-in),
    // chvíli se u sebe společně zatočí v kruhu (spin), pak se promění
    // v jednu velkou (transform), ta chvíli zůstane (hold) a nakonec se
    // rozplyne, zatímco se malé klapky znovu objeví na startovních
    // pozicích (reset) — odtud navazuje příští fly-in, nekonečná smyčka.
    constexpr qreal kFlyInDuration = 0.6;
    constexpr qreal kSpinDuration = 1.0;
    constexpr qreal kTransformDuration = 0.4;
    constexpr qreal kHoldDuration = 1.0;
    constexpr qreal kResetDuration = 0.4;
    constexpr qreal kPeriod = kFlyInDuration + kSpinDuration + kTransformDuration
                             + kHoldDuration + kResetDuration;

    constexpr qreal kOuterRadius = 26.0;
    constexpr qreal kOrbitRadius = 9.0;
    constexpr qreal kSpinRadiansPerSecond = 4.0 * M_PI / kSpinDuration;  // 2 otáčky za spin fázi

    // Tři klapky startují rovnoměrně rozestoupené (120° od sebe) — tenhle
    // rozestup si drží po celou fly-in i spin fázi, jen se spolu otáčí.
    constexpr qreal kStartAngles[3] = {
        -M_PI / 2.0,                     // shora
        -M_PI / 2.0 + 2.0 * M_PI / 3.0,   // vpravo dole
        -M_PI / 2.0 + 4.0 * M_PI / 3.0,   // vlevo dole
    };

    auto smoothstep = [](qreal x) { return x * x * (3.0 - 2.0 * x); };

    qreal cycle = std::fmod(t, kPeriod);
    if (cycle < 0.0) cycle += kPeriod;

    qreal smallRadius = kOuterRadius;
    qreal smallAngleOffset = 0.0;  // přídavná rotace navíc k kStartAngles[i]
    qreal smallOpacity = 1.0;
    qreal bigOpacity = 0.0;
    qreal bigScale = 0.3;

    if (cycle < kFlyInDuration) {
        // Fly-in: radius klesá z vnějšího na orbitní, úhel zůstává na startu.
        const qreal ease = smoothstep(cycle / kFlyInDuration);
        smallRadius = kOuterRadius + (kOrbitRadius - kOuterRadius) * ease;
    } else if (cycle < kFlyInDuration + kSpinDuration) {
        // Spin: radius pevný na orbitním, všechny tři se spolu otáčí.
        const qreal localT = cycle - kFlyInDuration;
        smallRadius = kOrbitRadius;
        smallAngleOffset = kSpinRadiansPerSecond * localT;
    } else if (cycle < kFlyInDuration + kSpinDuration + kTransformDuration) {
        // Transform: malé dál rotují a mizí, velká uprostřed roste a objevuje se.
        const qreal localT = cycle - kFlyInDuration - kSpinDuration;
        const qreal ease = smoothstep(localT / kTransformDuration);
        smallRadius = kOrbitRadius;
        smallAngleOffset = kSpinRadiansPerSecond * (kSpinDuration + localT);
        smallOpacity = 1.0 - ease;
        bigOpacity = ease;
        bigScale = 0.3 + 0.7 * ease;
    } else if (cycle < kFlyInDuration + kSpinDuration + kTransformDuration + kHoldDuration) {
        // Hold: jen velká výsledná klapka, plně viditelná.
        smallOpacity = 0.0;
        bigOpacity = 1.0;
        bigScale = 1.0;
    } else {
        // Reset: velká mizí, malé se znovu objevují na startovních pozicích
        // (venku, beze změny úhlu) — odtud plynule navazuje příští fly-in.
        const qreal localT = cycle - kFlyInDuration - kSpinDuration - kTransformDuration - kHoldDuration;
        const qreal ease = smoothstep(localT / kResetDuration);
        smallRadius = kOuterRadius;
        smallOpacity = ease;
        bigOpacity = 1.0 - ease;
        bigScale = 1.0 - 0.7 * ease;
    }

    // Tři malé klapky.
    if (smallOpacity > 0.01) {
        QFont smallFont = p.font();
        smallFont.setPointSize(14);
        p.setFont(smallFont);
        p.setPen(Qt::black);
        p.setOpacity(smallOpacity);
        for (qreal startAngle : kStartAngles) {
            const qreal angle = startAngle + smallAngleOffset;
            const qreal x = centerX + smallRadius * std::cos(angle);
            const qreal y = centerY + smallRadius * std::sin(angle);
            p.drawText(QRectF(x - 11, y - 11, 22, 22), Qt::AlignCenter, kClapperEmoji);
        }
    }

    // Jedna velká výsledná klapka uprostřed — spojený výstup.
    if (bigOpacity > 0.01) {
        QFont bigFont = p.font();
        bigFont.setPointSize(static_cast<int>(32 * bigScale));
        p.setFont(bigFont);
        p.setPen(Qt::black);
        p.setOpacity(bigOpacity);
        const qreal half = 24.0 * bigScale;
        p.drawText(QRectF(centerX - half, centerY - half, 2 * half, 2 * half),
                   Qt::AlignCenter, kClapperEmoji);
    }
    p.setOpacity(1.0);

    return img;
}
