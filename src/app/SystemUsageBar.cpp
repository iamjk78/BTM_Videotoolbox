#include "SystemUsageBar.hpp"
#include "EncodeSessionRunner.hpp"
#include "SystemThermalState.hpp"
#include "../core/SystemUsageMonitor.hpp"
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QSettings>

SystemUsageBar::SystemUsageBar(QWidget *parent)
    : QWidget(parent)
{
    setStyleSheet("background-color: #e8e9ec; border-bottom: 1px solid #d7d9dd;");
    setFixedHeight(28);

    auto layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 4, 12, 4);

    m_cpuLabel = new QLabel("CPU: — %", this);
    m_cpuLabel->setStyleSheet("font-size: 11px; font-weight: 600; background: transparent;");
    layout->addWidget(m_cpuLabel);

    m_ramLabel = new QLabel("Aktuálně využitá RAM: — MB", this);
    m_ramLabel->setStyleSheet("font-size: 11px; color: #6b7280; background: transparent;");
    layout->addWidget(m_ramLabel);

    // Tepelný stav systému — schovaný, dokud ho OS neumí poskytnout (jen macOS).
    m_thermalLabel = new QLabel(this);
    m_thermalLabel->setStyleSheet("font-size: 11px; font-weight: 600; background: transparent;");
    m_thermalLabel->setToolTip("Tepelný stav systému podle macOS. Při \"Vysoký\" a \"Kritický\" "
                               "systém snižuje výkon procesoru kvůli přehřátí.");
    m_thermalLabel->setVisible(false);
    layout->addWidget(m_thermalLabel);

    layout->addStretch();

    // Jeden sdílený vypínač napříč VŠEMI nástroji, které vytvářejí soubory
    // (ne per-nástroj) — viz EncodeSession::run()/revealInFileManager().
    // Reset nastavení na jednotlivých stránkách nástrojů se tohohle
    // zaškrtávátka záměrně netýká (je to globální, ne stránkové nastavení).
    m_openFolderCheck = new QCheckBox("Otevřít složku po vytvoření", this);
    // Stejný vizuální rámeček (border/radius/hover) jako sousední tlačítka
    // (m_historyBtn, m_openFolderNowBtn), ne výchozí bezrámečkový QCheckBox.
    m_openFolderCheck->setStyleSheet(
        "QCheckBox { font-size: 11px; padding: 2px 8px; border: 1px solid #d7d9dd; "
        "border-radius: 4px; background: transparent; }"
        "QCheckBox:hover { background: #ffffff; }");
    m_openFolderCheck->setChecked(
        QSettings().value(EncodeSession::kOpenFolderAfterCreateSettingsKey, true).toBool());
    connect(m_openFolderCheck, &QCheckBox::toggled, this, [](bool checked) {
        QSettings().setValue(EncodeSession::kOpenFolderAfterCreateSettingsKey, checked);
    });
    layout->addWidget(m_openFolderCheck);

    m_openFolderNowBtn = new QPushButton("📂 Otevřít cílovou složku", this);
    m_openFolderNowBtn->setStyleSheet(
        "QPushButton { font-size: 11px; padding: 2px 8px; border: 1px solid #d7d9dd; "
        "border-radius: 4px; background: transparent; }"
        "QPushButton:hover { background: #ffffff; }"
        "QPushButton:disabled { color: #a8a8a8; }");
    connect(m_openFolderNowBtn, &QPushButton::clicked,
            this, &SystemUsageBar::openCurrentOutputFolderRequested);
    layout->addWidget(m_openFolderNowBtn);

    layout->addSpacing(12);

    m_historyBtn = new QPushButton("🕘 Historie souborů", this);
    m_historyBtn->setStyleSheet(
        "QPushButton { font-size: 11px; padding: 2px 8px; border: 1px solid #d7d9dd; "
        "border-radius: 4px; background: transparent; }"
        "QPushButton:hover { background: #ffffff; }");
    connect(m_historyBtn, &QPushButton::clicked, this, &SystemUsageBar::historyRequested);
    layout->addWidget(m_historyBtn);
}

void SystemUsageBar::setOutputControlsVisible(bool visible) {
    m_openFolderCheck->setVisible(visible);
    m_openFolderNowBtn->setVisible(visible);
}

void SystemUsageBar::refresh() {
    const double cpuPercent = m_monitor.sampleCpuPercent();
    if (cpuPercent >= 0.0) {
        const int rounded = static_cast<int>(cpuPercent + 0.5);
        QString color = "#2fa77a";  // zelená
        if (rounded > 75) {
            color = "#d64545";  // červená
        } else if (rounded > 50) {
            color = "#e2793d";  // oranžová
        }
        m_cpuLabel->setText(QString("CPU: %1 %").arg(rounded));
        m_cpuLabel->setStyleSheet(
            QString("font-size: 11px; font-weight: 600; background: transparent; color: %1;").arg(color));
    }

    const uint64_t ramBytes = SystemUsageMonitor::sampleProcessResidentBytes();
    if (ramBytes > 0) {
        const uint64_t ramMb = ramBytes / (1024 * 1024);
        m_ramLabel->setText(QString("Aktuálně využitá RAM: %1 MB").arg(ramMb));
    }

    const ThermalState thermal = currentThermalState();
    if (thermal == ThermalState::Unknown) {
        m_thermalLabel->setVisible(false);
    } else {
        QString text, color;
        switch (thermal) {
        case ThermalState::Fair: text = "mírně zvýšená"; color = "#e2793d"; break;
        case ThermalState::Serious: text = "vysoká"; color = "#d64545"; break;
        case ThermalState::Critical: text = "kritická"; color = "#d64545"; break;
        default: text = "normální"; color = "#2fa77a"; break;
        }
        m_thermalLabel->setText(QString("Teplota: %1").arg(text));
        m_thermalLabel->setStyleSheet(
            QString("font-size: 11px; font-weight: 600; background: transparent; color: %1;").arg(color));
        m_thermalLabel->setVisible(true);
    }
}
