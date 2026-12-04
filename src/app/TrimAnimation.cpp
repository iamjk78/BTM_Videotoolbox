#include "TrimAnimation.hpp"
#include <QPainter>
#include <cmath>

namespace {
constexpr auto kVideoEmoji = "🎬";
constexpr auto kMuted = "#9a9a9a";
}

TrimAnimation::TrimAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage TrimAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const qreal cx = size.width() / 2.0;
    const qreal cy = size.height() / 2.0 - 15;
    const QColor muted(kMuted);

    QFont emojiFont = p.font();
    emojiFont.setPointSize(27);
    p.setFont(emojiFont);
    p.setPen(Qt::black);
    p.drawText(QRectF(cx - 24, cy - 24, 48, 48), Qt::AlignCenter, kVideoEmoji);

    // Časová osa: ponechaná část (10 s) je pevná a plná, přebytečná část
    // za nůžkami plynule osciluje šířkou — opakované "odstřižení" konce.
    const qreal lineY = cy + 33;
    const qreal x0 = cx - 48;
    const qreal keptW = 36.0;
    const qreal maxExcessW = 36.0;
    const qreal excessW = maxExcessW * (0.5 + 0.5 * std::sin(t * 1.2));

    QColor keptColor = muted;
    keptColor.setAlpha(210);
    p.setPen(Qt::NoPen);
    p.setBrush(keptColor);
    p.drawRoundedRect(QRectF(x0, lineY - 4.5, keptW, 9), 3, 3);

    QColor excessColor = muted;
    excessColor.setAlpha(90);
    p.setBrush(excessColor);
    p.drawRoundedRect(QRectF(x0 + keptW + 3, lineY - 4.5, excessW, 9), 3, 3);

    QFont scissorsFont = p.font();
    scissorsFont.setPointSize(17);
    p.setFont(scissorsFont);
    p.setPen(muted);
    p.drawText(QRectF(x0 + keptW - 9, lineY - 15, 24, 24), Qt::AlignCenter, "✂️");

    QFont labelFont = p.font();
    labelFont.setPointSize(12);
    labelFont.setBold(true);
    p.setFont(labelFont);
    p.setPen(muted);
    p.drawText(QRectF(x0 - 6, lineY + 9, keptW + 12, 18), Qt::AlignCenter, "10 s");

    return img;
}
