#include "VideowallAnimation.hpp"
#include <QPainter>
#include <cmath>

namespace {
constexpr auto kClapperEmoji = "🎬";
constexpr auto kMuted = "#9a9a9a";
}

VideowallAnimation::VideowallAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage VideowallAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const qreal cellW = 34.0, cellH = 26.0, gap = 4.0;
    const qreal centerX = size.width() / 2.0;
    const qreal centerY = size.height() / 2.0 - 2.0;
    const qreal originX = centerX - cellW - gap / 2.0;
    const qreal originY = centerY - cellH - gap / 2.0;
    const QColor muted(kMuted);

    // "Obrazovka" — bezel okolo celé 2×2 mřížky, jen obrys.
    constexpr qreal kScreenMargin = 5.0;
    const QRectF screenRect(originX - kScreenMargin, originY - kScreenMargin,
                             2 * cellW + gap + 2 * kScreenMargin,
                             2 * cellH + gap + 2 * kScreenMargin);
    p.setPen(QPen(muted, 2.0));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(screenRect, 5, 5);

    // 4 světle šedé čtvrtiny obrazovky — klapky do nich najíždí zvenčí.
    struct Quadrant { qreal x, y; };
    const Quadrant quadrants[4] = {
        {originX, originY},                              // levá horní
        {originX + cellW + gap, originY},                 // pravá horní
        {originX, originY + cellH + gap},                 // levá dolní
        {originX + cellW + gap, originY + cellH + gap},    // pravá dolní
    };

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(214, 214, 214));
    for (const auto &q : quadrants) {
        p.drawRoundedRect(QRectF(q.x, q.y, cellW, cellH), 3, 3);
    }

    // Klapky startují v prostoru KOLEM obrazovky (na diagonále směrem ke
    // "svému" rohu) a najíždí POSTUPNĚ — nejdřív levá horní, usadí se a
    // zůstane, pak pravá horní, pak levá dolní, pak pravá dolní. Jakmile
    // jsou usazené všechny čtyři, na 1 s se podrží a pak se celý cyklus
    // resetuje (všechny se společně zasunou ven) a najíždění začíná znovu
    // od začátku — nekonečná smyčka, ne jednorázová animace.
    QFont clapperFont = p.font();
    clapperFont.setPointSize(15);
    p.setFont(clapperFont);

    constexpr qreal kOutsideOffset = 22.0;
    constexpr qreal kSlideDuration = 0.45;   // najetí jedné klapky dovnitř
    constexpr qreal kHoldDuration = 1.0;     // podržení všech čtyř uvnitř
    constexpr qreal kResetDuration = 0.35;   // společné zasunutí ven
    constexpr qreal kPeriod = 4 * kSlideDuration + kHoldDuration + kResetDuration;

    // Plynulé zrychlení/zpomalení (smoothstep) místo lineárního pohybu —
    // najetí i zasunutí tak vypadá přirozeněji.
    auto smoothstep = [](qreal x) { return x * x * (3.0 - 2.0 * x); };

    qreal cycle = std::fmod(t, kPeriod);
    if (cycle < 0.0) cycle += kPeriod;

    qreal progress[4] = {0.0, 0.0, 0.0, 0.0};
    if (cycle < 4 * kSlideDuration) {
        // Fáze postupného najíždění — právě jedna klapka je v pohybu,
        // předchozí už jsou usazené (progress 1), další ještě čekají venku.
        const int activeCorner = static_cast<int>(cycle / kSlideDuration);
        for (int i = 0; i < activeCorner; ++i) progress[i] = 1.0;
        const qreal localT = cycle - activeCorner * kSlideDuration;
        progress[activeCorner] = smoothstep(localT / kSlideDuration);
    } else if (cycle < 4 * kSlideDuration + kHoldDuration) {
        // Fáze podržení — všechny čtyři uvnitř.
        for (qreal &pr : progress) pr = 1.0;
    } else {
        // Fáze resetu — všechny čtyři se společně zasunou zpátky ven.
        const qreal localT = cycle - (4 * kSlideDuration + kHoldDuration);
        const qreal eased = smoothstep(1.0 - localT / kResetDuration);
        for (qreal &pr : progress) pr = eased;
    }

    struct Direction { qreal dx, dy; };
    const Direction outward[4] = {
        {-1, -1}, {1, -1}, {-1, 1}, {1, 1},
    };

    for (int i = 0; i < 4; ++i) {
        const qreal insideX = quadrants[i].x + cellW / 2.0;
        const qreal insideY = quadrants[i].y + cellH / 2.0;
        const qreal outsideX = insideX + outward[i].dx * kOutsideOffset;
        const qreal outsideY = insideY + outward[i].dy * kOutsideOffset;

        const qreal x = outsideX + (insideX - outsideX) * progress[i];
        const qreal y = outsideY + (insideY - outsideY) * progress[i];

        // setOpacity (ne jen alpha pera) — u barevných emoji glyfů
        // (Apple Color Emoji) pero samo o sobě průhlednost nezmění.
        p.setOpacity(0.35 + 0.65 * progress[i]);
        p.setPen(muted);
        p.drawText(QRectF(x - 12, y - 12, 24, 24), Qt::AlignCenter, kClapperEmoji);
    }
    p.setOpacity(1.0);

    return img;
}
