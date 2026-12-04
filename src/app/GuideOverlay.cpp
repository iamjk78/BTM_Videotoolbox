#include "GuideOverlay.hpp"

#include <QEvent>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegion>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace {
constexpr int kHolePadding = 6;
constexpr int kBubbleWidth = 360;
constexpr int kBubbleGap = 14;
constexpr int kWindowMargin = 12;
const char *kBlue = "#2f78d6";
}

GuideOverlay::GuideOverlay(QWidget *page, std::vector<GuideStep> steps, std::function<void()> onFinished)
    : QWidget(page->window()), m_page(page), m_steps(std::move(steps)), m_onFinished(std::move(onFinished))
{
    setFocusPolicy(Qt::StrongFocus);
    hide();

    window()->installEventFilter(this);
    // Zánik stránky (např. "Zpět") ukončí i průvodce.
    connect(page, &QObject::destroyed, this, &QObject::deleteLater);

    m_bubble = new QFrame(this);
    m_bubble->setObjectName("guideBubble");
    m_bubble->setFixedWidth(kBubbleWidth);
    m_bubble->setStyleSheet(
        "QFrame#guideBubble { background: #ffffff; border: 1px solid #d7d9dd; border-radius: 10px; }"
        "QFrame#guideBubble QLabel { background: transparent; border: none; color: #1f2937; }");
    auto *shadow = new QGraphicsDropShadowEffect(m_bubble);
    shadow->setBlurRadius(24);
    shadow->setOffset(0, 4);
    shadow->setColor(QColor(0, 0, 0, 80));
    m_bubble->setGraphicsEffect(shadow);

    auto *layout = new QVBoxLayout(m_bubble);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);

    m_counter = new QLabel(m_bubble);
    m_counter->setStyleSheet("color: #8a8f98; font-size: 11px; font-weight: 600;");
    layout->addWidget(m_counter);

    m_title = new QLabel(m_bubble);
    m_title->setWordWrap(true);
    m_title->setStyleSheet("font-size: 15px; font-weight: 700;");
    layout->addWidget(m_title);

    m_text = new QLabel(m_bubble);
    m_text->setWordWrap(true);
    m_text->setTextFormat(Qt::RichText);
    m_text->setStyleSheet("font-size: 13px;");
    layout->addWidget(m_text);

    m_hint = new QLabel(m_bubble);
    m_hint->setWordWrap(true);
    m_hint->setStyleSheet("font-size: 12px; font-weight: 600; color: #b45309;");
    layout->addWidget(m_hint);

    m_action = new QPushButton(m_bubble);
    m_action->setStyleSheet(
        "QPushButton { padding: 5px 10px; border: 1px solid #2f78d6; border-radius: 6px; color: #2f78d6;"
        " background: #eef4fc; font-weight: 600; }"
        "QPushButton:hover { background: #dce9fa; }");
    layout->addWidget(m_action, 0, Qt::AlignLeft);

    auto *buttons = new QHBoxLayout();
    m_closeBtn = new QPushButton("Zavřít", m_bubble);
    m_closeBtn->setFlat(true);
    m_closeBtn->setStyleSheet("QPushButton { color: #6b7280; padding: 5px 4px; } QPushButton:hover { color: #1f2937; }");
    m_backBtn = new QPushButton("← Zpět", m_bubble);
    m_nextBtn = new QPushButton("Další →", m_bubble);
    const QString secondary =
        "QPushButton { padding: 5px 12px; border: 1px solid #d7d9dd; border-radius: 6px; background: #f6f7f9; }"
        "QPushButton:hover { background: #eceef2; } QPushButton:disabled { color: #b0b4bb; }";
    m_backBtn->setStyleSheet(secondary);
    m_nextBtn->setStyleSheet(QString(
        "QPushButton { padding: 5px 14px; border: 1px solid %1; border-radius: 6px; background: %1; color: white;"
        " font-weight: 600; }"
        "QPushButton:hover { background: #2567b8; } QPushButton:disabled { background: #b8cdea; border-color: #b8cdea; }")
        .arg(kBlue));
    buttons->addWidget(m_closeBtn);
    buttons->addStretch();
    buttons->addWidget(m_backBtn);
    buttons->addWidget(m_nextBtn);
    layout->addLayout(buttons);

    connect(m_closeBtn, &QPushButton::clicked, this, &GuideOverlay::finish);
    connect(m_backBtn, &QPushButton::clicked, this, &GuideOverlay::back);
    connect(m_nextBtn, &QPushButton::clicked, this, &GuideOverlay::next);
    connect(m_action, &QPushButton::clicked, this, [this] {
        if (m_index >= 0 && m_steps[static_cast<size_t>(m_index)].action) {
            m_steps[static_cast<size_t>(m_index)].action();
        }
    });

    // Sleduje změny stránky (zobrazení prvků, posun, změna velikosti okna) — levné,
    // ale nezávislé na tom, jak stránka svůj stav mění.
    m_tick = new QTimer(this);
    m_tick->setInterval(120);
    connect(m_tick, &QTimer::timeout, this, &GuideOverlay::relayout);
}

void GuideOverlay::start() {
    if (m_steps.empty()) {
        deleteLater();
        return;
    }
    setGeometry(window()->rect());
    raise();
    show();
    setFocus();
    m_tick->start();
    showStep(0);
}

QWidget *GuideOverlay::resolveTarget() const {
    if (m_index < 0) return nullptr;
    const GuideStep &step = m_steps[static_cast<size_t>(m_index)];
    QWidget *target = step.target ? step.target() : nullptr;
    if (!target || !target->isVisible()) return nullptr;
    return target;
}

bool GuideOverlay::stepReady() const {
    const GuideStep &step = m_steps[static_cast<size_t>(m_index)];
    return !step.ready || step.ready();
}

void GuideOverlay::showStep(int index) {
    m_index = index;
    m_advanced = false;
    const GuideStep &step = m_steps[static_cast<size_t>(index)];
    if (step.onEnter) step.onEnter();

    m_counter->setText(QString("Krok %1 z %2").arg(index + 1).arg(m_steps.size()));
    m_title->setText(step.title);
    m_text->setText(step.text);
    m_action->setVisible(!step.actionLabel.isEmpty());
    m_action->setText(step.actionLabel);
    m_backBtn->setEnabled(index > 0);
    m_nextBtn->setText(index + 1 == static_cast<int>(m_steps.size()) ? "Hotovo" : "Další →");
    m_closeBtn->setText(index + 1 == static_cast<int>(m_steps.size()) ? "" : "Zavřít");
    m_closeBtn->setVisible(index + 1 != static_cast<int>(m_steps.size()));

    // Posun až po proběhnutí rozložení (onEnter mohlo změnit stránku).
    m_needsScroll = true;
    QTimer::singleShot(0, this, &GuideOverlay::relayout);
}

void GuideOverlay::relayout() {
    if (m_index < 0) return;
    if (geometry() != window()->rect()) setGeometry(window()->rect());

    const GuideStep &step = m_steps[static_cast<size_t>(m_index)];
    QWidget *target = resolveTarget();

    if (target && m_needsScroll) {
        // Prvek ve scroll area (dlouhá stránka) se musí nejdřív dostat do výřezu.
        for (QWidget *w = target->parentWidget(); w; w = w->parentWidget()) {
            if (auto *area = qobject_cast<QScrollArea *>(w)) {
                area->ensureWidgetVisible(target, 20, 20);
                break;
            }
        }
        m_needsScroll = false;
    }

    QRect hole;
    if (target) {
        hole = QRect(target->mapTo(window(), QPoint(0, 0)), target->size())
                   .adjusted(-kHolePadding, -kHolePadding, kHolePadding, kHolePadding)
                   .intersected(rect());
    }

    const bool ready = stepReady();
    m_nextBtn->setEnabled(ready);
    m_hint->setText(ready ? QString() : step.waitHint);
    m_hint->setVisible(!ready && !step.waitHint.isEmpty());
    m_bubble->adjustSize();

    // Bublina: pod zvýrazněným prvkem, jinak nad ním, jinak vedle; bez prvku uprostřed.
    const QSize size = m_bubble->sizeHint().expandedTo(QSize(kBubbleWidth, 0));
    QPoint pos((width() - size.width()) / 2, (height() - size.height()) / 2);
    if (!hole.isEmpty()) {
        const int roomBelow = height() - hole.bottom() - kWindowMargin;
        const int roomAbove = hole.top() - kWindowMargin;
        const int x = std::clamp(hole.center().x() - size.width() / 2, kWindowMargin,
                                 std::max(kWindowMargin, width() - size.width() - kWindowMargin));
        if (roomBelow >= size.height() + kBubbleGap) {
            pos = QPoint(x, hole.bottom() + kBubbleGap);
        } else if (roomAbove >= size.height() + kBubbleGap) {
            pos = QPoint(x, hole.top() - kBubbleGap - size.height());
        } else if (hole.left() - kWindowMargin >= size.width() + kBubbleGap) {
            pos = QPoint(hole.left() - kBubbleGap - size.width(), kWindowMargin);
        } else {
            pos = QPoint(std::min(hole.right() + kBubbleGap, width() - size.width() - kWindowMargin), kWindowMargin);
        }
    }
    m_bubble->setGeometry(QRect(pos, size));

    if (hole != m_hole) {
        m_hole = hole;
        // Interaktivní krok: zvýrazněná oblast propouští kliky k prvkům pod překrytím.
        if (step.allowInteraction && !m_hole.isEmpty()) {
            setMask(QRegion(rect()).subtracted(QRegion(m_hole)));
        } else {
            clearMask();
        }
        update();
    }

    if (ready && step.autoAdvance && !m_advanced && step.ready) {
        m_advanced = true;
        if (m_index + 1 < static_cast<int>(m_steps.size())) {
            showStep(m_index + 1);
        }
    }
}

void GuideOverlay::next() {
    if (m_index + 1 >= static_cast<int>(m_steps.size())) {
        finish();
        return;
    }
    showStep(m_index + 1);
}

void GuideOverlay::back() {
    if (m_index > 0) showStep(m_index - 1);
}

void GuideOverlay::finish() {
    m_tick->stop();
    window()->removeEventFilter(this);
    hide();
    if (m_onFinished) m_onFinished();
    emit finished();
    deleteLater();
}

void GuideOverlay::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath area;
    area.addRect(rect());
    if (!m_hole.isEmpty()) {
        QPainterPath hole;
        hole.addRoundedRect(m_hole, 8, 8);
        area = area.subtracted(hole);
        p.fillPath(area, QColor(15, 23, 42, 150));
        p.setPen(QPen(QColor(kBlue), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(m_hole, 8, 8);
    } else {
        p.fillPath(area, QColor(15, 23, 42, 150));
    }
}

void GuideOverlay::keyPressEvent(QKeyEvent *event) {
    switch (event->key()) {
    case Qt::Key_Escape:
        finish();
        break;
    case Qt::Key_Right:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (m_nextBtn->isEnabled()) next();
        break;
    case Qt::Key_Left:
        back();
        break;
    default:
        QWidget::keyPressEvent(event);
    }
}

bool GuideOverlay::eventFilter(QObject *watched, QEvent *event) {
    if (watched == window() && (event->type() == QEvent::Resize || event->type() == QEvent::Move)) {
        QTimer::singleShot(0, this, &GuideOverlay::relayout);
    }
    return QWidget::eventFilter(watched, event);
}
