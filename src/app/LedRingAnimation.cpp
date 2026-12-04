#include "LedRingAnimation.hpp"
#include <QPainter>
#include <QPainterPath>
#include <QConicalGradient>
#include <cmath>

namespace {
constexpr auto kBlue = "#4a90d9";     // stejná paleta jako TranscodeAnimation/
constexpr auto kOrange = "#e2793d";   // FilmScanAnimation — jednotný "video" akcent napříč appkou.
}

LedRingAnimation::LedRingAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage LedRingAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);

    const qreal cx = size.width() / 2.0;
    const qreal cy = size.height() / 2.0 - 2.0;

    // Elipsa místo kruhu — LED prstenec je fyzicky nízký, široký pás
    // obtočený kolem válce (poměr segmentů 720×240 ≈ 3:1), takže z
    // pohledu diváka vypadá zploštěle, ne jako plný vysoký cylindr.
    constexpr qreal kRadiusX = 29.0;
    constexpr qreal kRadiusY = 13.0;
    constexpr qreal kPenWidth = 15.0;
    const QRectF ringRect(cx - kRadiusX, cy - kRadiusY, kRadiusX * 2, kRadiusY * 2);

    QPainterPath ringPath;
    ringPath.addEllipse(ringRect);

    // Barevný obsah nepřetržitě obíhá kolem prstence — kónický gradient
    // otáčený v čase znázorňuje video plynoucí po obvodu válce, přesně
    // tak, jak appka rozvinutý pás segmentů reálně obtáčí dokola.
    const qreal angleDeg = std::fmod(t * 90.0, 360.0);
    QConicalGradient gradient(ringRect.center(), angleDeg);
    gradient.setColorAt(0.0, QColor(kBlue));
    gradient.setColorAt(0.5, QColor(kOrange));
    gradient.setColorAt(1.0, QColor(kBlue));

    QPen contentPen(QBrush(gradient), kPenWidth);
    p.strokePath(ringPath, contentPen);

    // 4 tečky rovnoměrně po obvodu — narážka na reálnou konstrukci ze 4
    // segmentů 720×240, ze kterých appka obraz skládá (viz LedRingEncoder).
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 70));
    for (int i = 0; i < 4; ++i) {
        const qreal a = i * M_PI / 2.0;
        const QPointF pt(ringRect.center().x() + kRadiusX * std::cos(a),
                          ringRect.center().y() + kRadiusY * std::sin(a));
        p.drawEllipse(pt, 2.0, 2.0);
    }

    return img;
}
