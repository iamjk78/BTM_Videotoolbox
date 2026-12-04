#include "ImageToVideoAnimation.hpp"
#include <QPainter>
#include <cmath>

namespace {
constexpr auto kImageEmoji = "🖼️";
constexpr auto kVideoEmoji = "🎬";
// Živá barva (na rozdíl od šedé u "coming soon" karet) — nástroj je teď
// dostupný, stejně jako modrý akcent u "Porovnání videí".
constexpr auto kAccent = "#e2793d";
}

ImageToVideoAnimation::ImageToVideoAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage ImageToVideoAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const qreal midY = size.height() / 2.0;
    const qreal leftCx = 30.0, rightCx = size.width() - 30.0;
    const QColor accent(kAccent);

    QFont emojiFont = p.font();
    emojiFont.setPointSize(27);

    // Obrázek se pomalu pootáčí tam a zpět — odkaz na nastavitelné otočení.
    const qreal rotationDeg = 18.0 * std::sin(t * 1.2);
    p.save();
    p.translate(leftCx, midY);
    p.rotate(rotationDeg);
    p.setFont(emojiFont);
    p.setPen(Qt::black);
    p.drawText(QRectF(-24, -24, 48, 48), Qt::AlignCenter, kImageEmoji);
    p.restore();

    p.setFont(emojiFont);
    p.drawText(QRectF(rightCx - 24, midY - 24, 48, 48), Qt::AlignCenter, kVideoEmoji);

    // Jednosměrný tok obrázek → video (ne tam a zpět jako u porovnávání —
    // převod jde jen jedním směrem).
    const qreal x0 = leftCx + 25.5, x1 = rightCx - 25.5;
    const qreal frac = std::fmod(t * 0.45, 1.0);
    const qreal flowX = x0 + (x1 - x0) * frac;

    QColor dashColor = accent;
    dashColor.setAlpha(90);
    p.setPen(QPen(dashColor, 2.25, Qt::DashLine));
    p.drawLine(QPointF(x0, midY), QPointF(x1, midY));

    QColor dotColor = accent;
    dotColor.setAlphaF(0.5 + 0.5 * std::sin(t * 3.0));
    p.setPen(Qt::NoPen);
    p.setBrush(dotColor);
    p.drawEllipse(QPointF(flowX, midY), 5.25, 5.25);

    return img;
}
