#include "ScrollToTopButton.hpp"
#include <QScrollArea>
#include <QScrollBar>
#include <QEvent>

namespace {
constexpr int kMargin = 20;
}

ScrollToTopButton::ScrollToTopButton(QWidget *host, QScrollArea *scrollArea)
    : QPushButton("⬆️", host), m_host(host)
{
    setFixedSize(40, 40);
    setCursor(Qt::PointingHandCursor);
    setToolTip("Přejít nahoru");
    setStyleSheet(
        "QPushButton {"
        "  font-size: 16px; border-radius: 20px;"
        "  border: 1px solid #d7d9dd; background: #ffffff;"
        "}"
        "QPushButton:hover { background: #f6f7f9; border-color: #b9bcc2; }");
    setVisible(false);
    raise();

    // Repozice na resize hosta — tlačítko je jeho přímé dítě (ne obsahu
    // scroll area), takže zůstává na pevném místě bez ohledu na to, jak je
    // obsah odscrollovaný.
    host->installEventFilter(this);

    connect(this, &QPushButton::clicked, this, [scrollArea] {
        scrollArea->verticalScrollBar()->setValue(0);
    });
    connect(scrollArea->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) { setVisible(value > 0); });

    reposition();
}

bool ScrollToTopButton::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_host && event->type() == QEvent::Resize) {
        reposition();
    }
    return QPushButton::eventFilter(watched, event);
}

void ScrollToTopButton::reposition() {
    move(m_host->width() - width() - kMargin, m_host->height() - height() - kMargin);
}
