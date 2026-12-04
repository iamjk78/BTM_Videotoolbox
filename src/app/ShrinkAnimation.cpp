#include "ShrinkAnimation.hpp"
#include <QPainter>
#include <cmath>

namespace {
constexpr auto kImageEmoji = "🖼️";
constexpr auto kMuted = "#9a9a9a";
}

ShrinkAnimation::ShrinkAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage ShrinkAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const qreal cx = size.width() / 2.0;
    const qreal cy = size.height() / 2.0 - 3;
    const QColor muted(kMuted);

    // Rozměr plynule osciluje mezi velkým a malým — ohraničení i ikona
    // se zmenšují společně.
    const qreal scale = 0.6 + 0.4 * (0.5 + 0.5 * std::sin(t * 1.4));
    const qreal boxSize = 60.0 * scale;

    QColor boxColor = muted;
    boxColor.setAlpha(140);
    p.setPen(QPen(boxColor, 2.25, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(cx - boxSize / 2, cy - boxSize / 2, boxSize, boxSize), 6, 6);

    QFont emojiFont = p.font();
    emojiFont.setPointSize(static_cast<int>(27 * scale));
    p.setFont(emojiFont);
    p.setPen(Qt::black);
    p.drawText(QRectF(cx - boxSize / 2, cy - boxSize / 2, boxSize, boxSize),
               Qt::AlignCenter, kImageEmoji);

    return img;
}
