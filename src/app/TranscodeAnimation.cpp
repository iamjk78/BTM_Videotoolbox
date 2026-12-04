#include "TranscodeAnimation.hpp"
#include <QPainter>
#include <cmath>
#include <algorithm>

namespace {
constexpr auto kClapperEmoji = "🎬";
constexpr auto kMuted = "#9a9a9a";
constexpr auto kStripDark = "#2b2f36";   // stejná paleta jako FilmScanAnimation —
constexpr auto kStripBlue = "#4a90d9";   // jednotný vizuální jazyk pro "filmový pás"
                                          // napříč dlaždicemi (viz CLAUDE.md).
}

TranscodeAnimation::TranscodeAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage TranscodeAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const qreal cx = size.width() / 2.0;
    const qreal cy = size.height() / 2.0 - 9;
    const QColor muted(kMuted);

    // Klapka čeká vpravo (větší než dřív) — filmový pás se k ní po rovné
    // ose plazí zleva a mizí v ní. mouthX = kde pás mizí za klapkou.
    const QPointF clapCenter(size.width() - 34, cy);
    const qreal mouthX = clapCenter.x() - 20;
    const qreal stripLeft = 8;

    constexpr qreal kSegSpacing = 15.0;
    constexpr qreal kCycleSeconds = 2.6;  // jak dlouho trvá jednomu políčku doplazit se k puse
    const qreal totalSpan = mouthX - stripLeft;
    const qreal speed = totalSpan / kCycleSeconds;
    const qreal period = totalSpan + kSegSpacing;
    const int segCount = static_cast<int>(std::ceil(period / kSegSpacing)) + 1;

    constexpr qreal kFadeIn = 14.0;   // plynulý nástup na levém okraji
    constexpr qreal kFadeOut = 18.0;  // plynulé zmizení těsně před klapkou

    p.setPen(Qt::NoPen);
    for (int k = 0; k < segCount; ++k) {
        qreal xPos = std::fmod(k * kSegSpacing - t * speed, period);
        if (xPos < 0) xPos += period;
        xPos += stripLeft;
        if (xPos > mouthX) {
            continue;  // mimo viditelný úsek pásu (čeká na "kolotoči" mimo pohled)
        }

        const qreal fadeOutFrac = std::clamp((mouthX - xPos) / kFadeOut, 0.0, 1.0);
        const qreal fadeInFrac = std::clamp((xPos - stripLeft) / kFadeIn, 0.0, 1.0);
        const qreal alpha = std::min(fadeOutFrac, fadeInFrac);
        if (alpha < 0.03) {
            continue;
        }

        QColor dark(kStripDark);
        dark.setAlphaF(alpha);
        p.setBrush(dark);
        p.drawRoundedRect(QRectF(xPos - kSegSpacing / 2.0 + 1, cy - 8,
                                  kSegSpacing - 2, 16), 3, 3);

        QColor blue(kStripBlue);
        blue.setAlphaF(alpha);
        p.setBrush(blue);
        p.drawRoundedRect(QRectF(xPos - kSegSpacing / 2.0 + 3, cy - 5,
                                  kSegSpacing - 6, 10), 2, 2);

        QColor white(Qt::white);
        white.setAlphaF(alpha);
        p.setBrush(white);
        p.drawEllipse(QPointF(xPos, cy - 7.5), 1.6, 1.6);
        p.drawEllipse(QPointF(xPos, cy + 7.5), 1.6, 1.6);
    }

    // Klapka jemně "polkne" pokaždé, když k ní dorazí další políčko —
    // synchronizováno se stejnou periodou, v jaké políčka mizí v puse.
    const qreal bitePhase = std::fmod(t * speed / kSegSpacing, 1.0) * 2.0 * M_PI;
    const qreal biteScale = 1.0 + 0.07 * std::max(0.0, std::sin(bitePhase));

    p.save();
    p.translate(clapCenter);
    p.scale(biteScale, biteScale);
    QFont emojiFont = p.font();
    emojiFont.setPointSize(40);
    p.setFont(emojiFont);
    p.setPen(Qt::black);
    p.drawText(QRectF(-32, -32, 64, 64), Qt::AlignCenter, kClapperEmoji);
    p.restore();

    // Blikající štítek "H.264" pod scénou.
    const qreal labelAlpha = 0.4 + 0.6 * std::max(0.0, std::sin(t * 1.3));
    QColor labelColor = muted;
    labelColor.setAlphaF(labelAlpha);
    QFont labelFont = p.font();
    labelFont.setBold(true);
    labelFont.setPointSize(12);
    p.setFont(labelFont);
    p.setPen(labelColor);
    p.drawText(QRectF(cx - 36, cy + 30, 72, 21), Qt::AlignCenter, "H.264");

    return img;
}
