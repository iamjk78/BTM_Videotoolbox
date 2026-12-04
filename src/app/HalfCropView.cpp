#include "HalfCropView.hpp"
#include <QPainter>

namespace {
// Pruh je vždy poloviční výšky zdroje 1920×1080, tedy 1920×540 (32:9);
// po otočení o 90° je widget 540×1920 (9:32).
constexpr int kStripWidth = 1920;
constexpr int kStripHeight = 540;
constexpr int kMaxDisplayWidth = 245;
}

HalfCropView::HalfCropView(Half half, const QString &emptyText, QWidget *parent)
    : QWidget(parent), m_half(half), m_emptyText(emptyText)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setMinimumWidth(120);
    // Strop šířky (tedy i výšky, ta je 3,6× větší): náhledy dvou zdrojů pod
    // sebou se stejně posouvají; zdrojových 1920 px by se zmenšovalo.
    setMaximumWidth(kMaxDisplayWidth);
}

void HalfCropView::setSourceImage(const QImage &image) {
    m_image = image;
    update();
}

int HalfCropView::heightForWidth(int width) const {
    return width * kStripWidth / kStripHeight;
}

QSize HalfCropView::sizeHint() const {
    return QSize(kMaxDisplayWidth, heightForWidth(kMaxDisplayWidth));
}

void HalfCropView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), QColor("#1a1a1a"));

    if (m_image.isNull()) {
        p.setPen(QColor("#9a9da3"));
        p.drawText(rect(), Qt::AlignCenter, m_emptyText);
        return;
    }

    const int halfHeight = m_image.height() / 2;
    const QRect source(0, m_half == Half::Top ? 0 : m_image.height() - halfHeight,
                       m_image.width(), halfHeight);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    // Otočení o 90° doleva: levý okraj pruhu skončí dole.
    p.translate(0, height());
    p.rotate(-90);
    p.drawImage(QRect(0, 0, height(), width()), m_image, source);
}
