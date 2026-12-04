#include "FilmScanAnimation.hpp"
#include <QPainter>
#include <cmath>

namespace {
constexpr int kFrameCount = 5;
}

FilmScanAnimation::FilmScanAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage FilmScanAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);

    const qreal stripY = size.height() / 2.0 - 10;
    const qreal stripH = 34;
    const qreal stripLeft = 16;
    const qreal stripRight = size.width() - 16;
    const qreal frameW = (stripRight - stripLeft) / kFrameCount;

    // Filmový pás — tmavý pruh s políčky a perforací po stranách.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#2b2f36"));
    p.drawRoundedRect(QRectF(stripLeft, stripY, stripRight - stripLeft, stripH), 4, 4);

    p.setBrush(QColor("#4a90d9"));
    for (int i = 0; i < kFrameCount; ++i) {
        const qreal x = stripLeft + i * frameW + 4;
        p.drawRoundedRect(QRectF(x, stripY + 6, frameW - 8, stripH - 12), 2, 2);
    }

    p.setBrush(Qt::white);
    for (qreal x = stripLeft + 6; x < stripRight; x += 12) {
        p.drawEllipse(QPointF(x, stripY + 3), 2, 2);
        p.drawEllipse(QPointF(x, stripY + stripH - 3), 2, 2);
    }

    // Lupa putující tam a zpět podél pásu.
    const qreal cycle = std::fmod(t * 0.6, 2.0);
    const qreal frac = cycle < 1.0 ? cycle : 2.0 - cycle;  // 0..1..0 (tam a zpět)
    const qreal magnifierX = stripLeft + frac * (stripRight - stripLeft);
    const qreal magnifierY = stripY + stripH / 2.0;

    QPen lensPen(QColor("#e2793d"), 3);
    p.setPen(lensPen);
    p.setBrush(QColor(226, 121, 61, 60));
    p.drawEllipse(QPointF(magnifierX, magnifierY), 15, 15);
    p.drawLine(QPointF(magnifierX + 10.5, magnifierY + 10.5),
               QPointF(magnifierX + 20, magnifierY + 20));

    return img;
}
