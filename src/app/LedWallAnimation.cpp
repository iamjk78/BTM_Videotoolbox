#include "LedWallAnimation.hpp"
#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace {
// Jedna "kampaň" stěny: barva pozadí, dvě postranní plochy a nadpis.
struct Campaign {
    QColor wall, left, right, headline;
};

const Campaign kRed{QColor("#d3263d"), QColor("#2f6fb3"), QColor("#f2d9a0"), QColor("#ffffff")};
const Campaign kBlue{QColor("#cdd7f3"), QColor("#5a86d6"), QColor("#8fb6ec"), QColor("#2d5fb8")};

QColor mix(const QColor &a, const QColor &b, qreal k) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * k,
                            a.greenF() + (b.greenF() - a.greenF()) * k,
                            a.blueF() + (b.blueF() - a.blueF()) * k);
}
}

LedWallAnimation::LedWallAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage LedWallAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);

    const qreal cx = size.width() / 2.0;

    // Plynulý přechod mezi kampaněmi: ~2 s držení každé, ~1,5 s přechod.
    const qreal wave = 0.5 + 0.5 * std::sin(t * 0.9);
    const qreal k = std::clamp((wave - 0.25) / 0.5, 0.0, 1.0);
    const qreal blend = k * k * (3 - 2 * k);

    const qreal wallW = 168, wallH = 62;
    const qreal wallX = cx - wallW / 2.0;
    const qreal wallY = (size.height() - wallH) / 2.0;
    const QRectF wallRect(wallX, wallY, wallW, wallH);

    // Černý rám stěny a LED plocha s obloukovým otvorem pro vstup.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#2b2f36"));
    p.drawRoundedRect(wallRect.adjusted(-2, -2, 2, 2), 3, 3);

    const qreal doorW = 74, doorH = wallH * 0.78;
    const QRectF doorRect(cx - doorW / 2.0, wallRect.bottom() - doorH, doorW, doorH + 4);
    QPainterPath door;
    door.addRoundedRect(doorRect, 8, 8);
    QPainterPath surface;
    surface.addRect(wallRect);
    surface = surface.subtracted(door);

    p.setBrush(mix(kRed.wall, kBlue.wall, blend));
    p.drawPath(surface);

    // Interiér prodejny v otvoru — světlá podlaha a dva regály.
    p.setClipRect(wallRect);
    p.setBrush(QColor("#ece6da"));
    p.drawPath(door);
    p.setClipPath(door);
    p.setBrush(QColor("#7d8591"));
    const qreal shelfY = wallRect.bottom() - 17;
    p.drawRoundedRect(QRectF(cx - 28, shelfY, 22, 17), 2, 2);
    p.drawRoundedRect(QRectF(cx + 6, shelfY, 22, 17), 2, 2);
    p.setBrush(QColor("#c9ccd2"));
    p.drawRect(QRectF(cx - 24, shelfY + 4, 14, 2));
    p.drawRect(QRectF(cx + 10, shelfY + 4, 14, 2));
    p.setClipping(false);

    // Dvě obsahové plochy po stranách (na fotce plakáty na výšku).
    const qreal panelW = 22, panelH = 36;
    const qreal panelY = wallRect.bottom() - panelH - 6;
    p.setBrush(mix(kRed.left, kBlue.left, blend));
    p.drawRoundedRect(QRectF(wallX + 12, panelY, panelW, panelH), 1.5, 1.5);
    p.setBrush(mix(kRed.right, kBlue.right, blend));
    p.drawRoundedRect(QRectF(wallRect.right() - 12 - panelW, panelY, panelW, panelH), 1.5, 1.5);

    // Nadpis nad vstupem — pulzuje o fázi posunuté vůči přechodu kampaní.
    QColor headline = mix(kRed.headline, kBlue.headline, blend);
    headline.setAlphaF(0.65 + 0.3 * std::sin(t * 2.2));
    p.setBrush(headline);
    p.drawRoundedRect(QRectF(cx - 17, wallY + 5, 34, 6), 2, 2);

    return img;
}
