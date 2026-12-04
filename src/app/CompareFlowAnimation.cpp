#include "CompareFlowAnimation.hpp"
#include <QPainter>
#include <array>
#include <cmath>
#include <algorithm>

namespace {
// Stejné emoji, jaké appka používá pro kartu "Překódování H.264" —
// vizuálně sjednocuje první kartu se zbytkem launcheru.
constexpr auto kVideoEmoji = "🎬";

struct QuestionSlot {
    qreal xFrac;       // pozice mezi ikonami (0..1)
    qreal yOffset;      // nad (záporné) / pod (kladné) tokem dat
    qreal phase;
    qreal speed;
    const char *color;
};

// Čtyři sloty s různou barvou, fází a rychlostí — otazníky se tak
// neobjevují synchronně, ale zdánlivě náhodně, nad i pod tokem.
constexpr std::array<QuestionSlot, 4> kQuestionSlots = {{
    {0.25, -27.0, 0.0, 1.6, "#4a90d9"},  // modrá, nad
    {0.75, -27.0, 1.6, 1.9, "#e2793d"},  // oranžová, nad
    {0.30,  27.0, 0.8, 1.4, "#2fa77a"},  // zelená, pod
    {0.70,  27.0, 2.4, 2.1, "#b25cc9"},  // fialová, pod
}};
}

CompareFlowAnimation::CompareFlowAnimation(QWidget *parent)
    : AnimatedTileIcon(parent)
{
}

QImage CompareFlowAnimation::renderFrame(qreal t, QSize size) const {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const qreal midY = size.height() / 2.0;
    const qreal leftCx = 27.0, rightCx = size.width() - 27.0;
    const QColor accent("#4a90d9");

    // Dvě stejné ikony videosouboru jako na kartě "Překódování H.264".
    QFont emojiFont = p.font();
    emojiFont.setPointSize(30);
    p.setFont(emojiFont);
    p.setPen(Qt::black);
    p.drawText(QRectF(leftCx - 24, midY - 24, 48, 48), Qt::AlignCenter, kVideoEmoji);
    p.drawText(QRectF(rightCx - 24, midY - 24, 48, 48), Qt::AlignCenter, kVideoEmoji);

    // Porovnávací tok dat — plynule tam a zpět mezi soubory (bez zastavení
    // na okrajích, sinusová křivka dává přirozené zpomalení/zrychlení).
    const qreal x0 = leftCx + 25.5;
    const qreal x1 = rightCx - 25.5;
    const qreal frac = 0.5 + 0.5 * std::sin(t * 2.4);
    const qreal flowX = x0 + (x1 - x0) * frac;

    QColor dashColor = accent;
    dashColor.setAlpha(90);
    p.setPen(QPen(dashColor, 2.25, Qt::DashLine));
    p.drawLine(QPointF(x0, midY), QPointF(x1, midY));

    p.setPen(Qt::NoPen);
    p.setBrush(accent);
    p.drawEllipse(QPointF(flowX, midY), 5.25, 5.25);

    // Malé barevné otazníky nad i pod tokem, plynule se objevující
    // a mizející — každý s jinou barvou, fází i rychlostí.
    QFont questionFont = p.font();
    questionFont.setBold(true);
    questionFont.setPointSize(14);
    p.setFont(questionFont);

    for (const auto &slot : kQuestionSlots) {
        const qreal alpha = std::max(0.0, std::sin(t * slot.speed + slot.phase));
        if (alpha < 0.05) {
            continue;
        }
        const qreal cx = x0 + (x1 - x0) * slot.xFrac;
        const qreal cy = midY + slot.yOffset;
        QColor c(slot.color);
        c.setAlphaF(alpha);
        p.setPen(c);
        p.drawText(QRectF(cx - 9, cy - 12, 18, 18), Qt::AlignCenter, "?");
    }

    return img;
}
