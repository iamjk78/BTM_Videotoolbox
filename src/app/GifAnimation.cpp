#include "GifAnimation.hpp"
#include <QPainter>
#include <cmath>
#include <array>
#include <algorithm>

namespace {
constexpr auto kFilmEmoji = "🎞️";
constexpr auto kMuted = "#9a9a9a";
}

GifAnimation::GifAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage GifAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const qreal cx = size.width() / 2.0;
    const qreal cy = size.height() / 2.0 - 9;
    const QColor muted(kMuted);

    QFont emojiFont = p.font();
    emojiFont.setPointSize(30);
    p.setFont(emojiFont);
    p.setPen(Qt::black);
    p.drawText(QRectF(cx - 24, cy - 24, 48, 48), Qt::AlignCenter, kFilmEmoji);

    // Tři snímky pod ikonou se postupně rozsvěcují zleva doprava —
    // simuluje cyklení snímků nekonečné GIF smyčky.
    constexpr std::array<qreal, 3> kOffsets = {-21.0, 0.0, 21.0};
    for (size_t i = 0; i < kOffsets.size(); ++i) {
        const qreal alpha = std::max(0.0, std::sin(t * 3.0 - static_cast<qreal>(i) * 0.9));
        QColor c = muted;
        c.setAlphaF(0.25 + 0.75 * alpha);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(QRectF(cx + kOffsets[i] - 6, cy + 30, 12, 12), 3, 3);
    }

    return img;
}
