#include "ThumbnailAnimation.hpp"
#include <QPainter>
#include <cmath>
#include <array>
#include <algorithm>

namespace {
constexpr auto kVideoEmoji = "🎬";
constexpr auto kMuted = "#9a9a9a";
}

ThumbnailAnimation::ThumbnailAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage ThumbnailAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const qreal cx = size.width() / 2.0;
    const qreal cy = size.height() / 2.0 - 12;
    const QColor muted(kMuted);

    QFont emojiFont = p.font();
    emojiFont.setPointSize(27);
    p.setFont(emojiFont);
    p.setPen(Qt::black);
    p.drawText(QRectF(cx - 24, cy - 24, 48, 48), Qt::AlignCenter, kVideoEmoji);

    // Časová osa se třemi značkami — u té "aktivní" bliká zachycený náhled.
    const qreal lineY = cy + 30;
    QColor lineColor = muted;
    lineColor.setAlpha(110);
    p.setPen(QPen(lineColor, 2.25));
    p.drawLine(QPointF(cx - 45, lineY), QPointF(cx + 45, lineY));

    constexpr std::array<qreal, 3> kFracs = {-45.0, 0.0, 45.0};
    for (size_t i = 0; i < kFracs.size(); ++i) {
        const qreal tickX = cx + kFracs[i];
        const qreal alpha = std::max(0.0, std::sin(t * 1.7 - static_cast<qreal>(i) * 2.0));

        p.setPen(QPen(muted, 2.25));
        p.drawLine(QPointF(tickX, lineY - 4.5), QPointF(tickX, lineY + 4.5));

        if (alpha > 0.1) {
            QColor thumbColor = muted;
            thumbColor.setAlphaF(alpha);
            p.setPen(Qt::NoPen);
            p.setBrush(thumbColor);
            p.drawRoundedRect(QRectF(tickX - 9, lineY - 24, 18, 14), 3, 3);
        }
    }

    return img;
}
