#include "AnimatedTileIcon.hpp"
#include <QTimer>
#include <QPainter>
#include <QtConcurrent/QtConcurrent>

namespace {
constexpr int kIntervalMs = 150;
}

AnimatedTileIcon::AnimatedTileIcon(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(162, 90);
    setAttribute(Qt::WA_TranslucentBackground);

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, [this] {
        m_t += kIntervalMs / 1000.0;
        scheduleNextFrame();
    });

    connect(&m_watcher, &QFutureWatcher<QImage>::finished, this, [this] {
        m_currentFrame = m_watcher.result();
        m_renderPending = false;
        update();
    });
}

AnimatedTileIcon::~AnimatedTileIcon() {
    stopRendering();  // pojistka — odvozené třídy to dělají samy, viz stopRendering()
}

void AnimatedTileIcon::stopRendering() {
    // Renderovací lambda ve scheduleNextFrame() drží "this" a běží na
    // worker vlákně nezávisle na Qt signálech/slotech (jejich bezpečné
    // auto-odpojení při zániku objektu tu proto nestačí) — počkat, ať
    // neběží ještě ve chvíli, kdy se widget začne uvolňovat.
    m_timer->stop();
    m_watcher.waitForFinished();
}

void AnimatedTileIcon::scheduleNextFrame() {
    if (m_renderPending) {
        return;  // předchozí snímek se ještě počítá, tenhle tik přeskočíme
    }
    m_renderPending = true;
    const qreal t = m_t;
    const QSize sz = size();
    m_watcher.setFuture(QtConcurrent::run([this, t, sz] {
        return renderFrame(t, sz);
    }));
}

void AnimatedTileIcon::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    m_timer->start(kIntervalMs);
    scheduleNextFrame();  // hned první snímek, nečekat na první tik
}

void AnimatedTileIcon::hideEvent(QHideEvent *event) {
    QWidget::hideEvent(event);
    m_timer->stop();
}

void AnimatedTileIcon::paintEvent(QPaintEvent *) {
    if (m_currentFrame.isNull()) {
        return;
    }
    QPainter p(this);
    p.drawImage(0, 0, m_currentFrame);
}
