#include "EncodeProgressDialog.hpp"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QProgressBar>
#include <QLabel>
#include <QPushButton>
#include <QShortcut>

namespace {
QString formatEta(qint64 etaMs) {
    if (etaMs <= 0) {
        return QString();
    }
    const qint64 totalSeconds = etaMs / 1000;
    const qint64 minutes = totalSeconds / 60;
    const qint64 seconds = totalSeconds % 60;
    if (minutes > 0) {
        return QString("Zbývá přibližně %1 min %2 s").arg(minutes).arg(seconds);
    }
    return QString("Zbývá přibližně %1 s").arg(seconds);
}
}

EncodeProgressDialog::EncodeProgressDialog(const QString &actionLabel, QWidget *parent)
    : QDialog(parent), m_actionLabel(actionLabel)
{
    setWindowTitle(actionLabel + "…");
    setModal(true);
    setFixedWidth(360);

    auto layout = new QVBoxLayout(this);

    m_statusLabel = new QLabel(actionLabel + "…", this);
    layout->addWidget(m_statusLabel);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    layout->addWidget(m_progressBar);

    m_etaLabel = new QLabel(this);
    m_etaLabel->setStyleSheet("color: #6b7280; font-size: 11px;");
    layout->addWidget(m_etaLabel);

    auto buttonsLayout = new QHBoxLayout();
    m_pauseBtn = new QPushButton("⏸ Pozastavit", this);
    m_cancelBtn = new QPushButton("✕ Zrušit", this);
    buttonsLayout->addWidget(m_pauseBtn);
    buttonsLayout->addWidget(m_cancelBtn);
    layout->addLayout(buttonsLayout);

    connect(m_pauseBtn, &QPushButton::clicked, this, &EncodeProgressDialog::pauseToggleRequested);
    connect(m_cancelBtn, &QPushButton::clicked, this, [this]() {
        // Zrušení je nevratné — zabránit dalším kliknutím, dokud worker
        // doopravdy neskončí (allFinished v ImageToVideoPage dialog zavře).
        m_cancelBtn->setEnabled(false);
        m_pauseBtn->setEnabled(false);
        m_statusLabel->setText("Ruším…");
        emit cancelRequested();
    });

    // Mezerník = Pozastavit/Pokračovat, bez ohledu na to, který widget
    // uvnitř dialogu má zrovna fokus (#31).
    m_pauseShortcut = new QShortcut(QKeySequence(Qt::Key_Space), this);
    connect(m_pauseShortcut, &QShortcut::activated, this, [this]() {
        if (m_pauseBtn->isEnabled()) {
            m_pauseBtn->click();
        }
    });
}

void EncodeProgressDialog::setProgress(int percent, qint64 etaMs, int jobIndex, int jobCount) {
    m_progressBar->setValue(percent);
    m_statusLabel->setText(jobCount > 1
        ? QString("%1… (%2/%3)").arg(m_actionLabel).arg(jobIndex).arg(jobCount)
        : m_actionLabel + "…");
    m_etaLabel->setText(formatEta(etaMs));
}

void EncodeProgressDialog::setPaused(bool isPaused) {
    m_pauseBtn->setText(isPaused ? "▶ Pokračovat" : "⏸ Pozastavit");
}

void EncodeProgressDialog::reject() {
    if (m_cancelBtn->isEnabled()) {
        m_cancelBtn->click();
    }
    // Nezavírat okno rovnou — počká na explicitní close() z ImageToVideoPage.
}
