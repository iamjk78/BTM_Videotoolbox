#include "HoverInfoLabel.hpp"
#include <QCursor>
#include <QEnterEvent>

namespace {
constexpr int kPopupWidth = 420;
}

HoverInfoLabel::HoverInfoLabel(const QString &text, QWidget *parent)
    : QLabel(text, parent)
{
}

void HoverInfoLabel::setHoverInfo(const QString &text) {
    m_hoverInfo = text;
}

void HoverInfoLabel::enterEvent(QEnterEvent *event) {
    QLabel::enterEvent(event);
    if (m_hoverInfo.isEmpty()) {
        return;
    }
    if (!m_popup) {
        // Qt::ToolTip okno — bez rámečku/titulku, nezasahuje do fokusu.
        m_popup = new QLabel(nullptr, Qt::ToolTip | Qt::FramelessWindowHint);
        m_popup->setStyleSheet(
            "QLabel { background: #2b2f36; color: white; border-radius: 6px; padding: 8px 10px; "
            "font-size: 12px; }");
        m_popup->setWordWrap(true);
        m_popup->setFixedWidth(kPopupWidth);
    }
    m_popup->setText(m_hoverInfo);
    m_popup->adjustSize();
    m_popup->move(QCursor::pos() + QPoint(12, 18));
    m_popup->show();
    m_popup->raise();
}

void HoverInfoLabel::leaveEvent(QEvent *event) {
    QLabel::leaveEvent(event);
    if (m_popup) {
        m_popup->hide();
    }
}
