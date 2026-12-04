#include "MetadataPanel.hpp"
#include <QVBoxLayout>
#include <QGroupBox>
#include <QFileInfo>

MetadataPanel::MetadataPanel(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
}

void MetadataPanel::createLayout() {
    auto layout = new QVBoxLayout(this);

    m_nameLabel = new QLabel("Název: —", this);
    m_resolutionLabel = new QLabel("Rozlišení: —", this);
    m_durationLabel = new QLabel("Délka: —", this);
    m_fpsLabel = new QLabel("FPS: —", this);
    m_codecLabel = new QLabel("Kodek: —", this);
    m_bitrateLabel = new QLabel("Bitrate: —", this);
    m_fileSizeLabel = new QLabel("Velikost: —", this);
    m_audioLabel = new QLabel("Audio: —", this);

    // Labely se mají zabalit kolem textu (ne roztahovat na šířku), takže jim
    // nastavím minimální size policy a přidávám je do left-aligned layoutu.
    for (auto label : {m_nameLabel, m_resolutionLabel, m_durationLabel,
                       m_fpsLabel, m_codecLabel, m_bitrateLabel, m_fileSizeLabel,
                       m_audioLabel}) {
        label->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
        layout->addWidget(label, 0, Qt::AlignLeft);
    }

    layout->addStretch();
}

void MetadataPanel::setMetadata(const VideoMetadata &meta) {
    QString fileName = QFileInfo(QString::fromStdString(meta.filePath)).fileName();
    m_nameLabel->setText("Název: " + (fileName.isEmpty() ? "—" : fileName));

    m_resolutionLabel->setText("Rozlišení: " + QString::fromStdString(meta.resolutionString()) +
                                QString::fromStdString(meta.resolutionWarning()));

    m_durationText = QString::fromStdString(meta.durationSecondsString()) +
                     QString::fromStdString(meta.durationWarning());
    m_framesText = meta.frameCount() > 0
        ? QString("%1 snímků").arg(meta.frameCount()) + QString::fromStdString(meta.frameCountWarning())
        : QString();
    m_durationDeviates = meta.durationDeviates();
    m_framesDeviate = meta.frameCountDeviates();
    renderDuration();
    updateBlinkTimer();

    m_fpsLabel->setText(QString("FPS: %1%2")
        .arg(meta.fps, 0, 'f', 2)
        .arg(QString::fromStdString(meta.fpsWarning())));

    m_codecLabel->setText("Kodek: " + QString::fromStdString(meta.videoCodec.empty() ? "—" : meta.videoCodec) +
                          QString::fromStdString(meta.codecWarning()));

    m_bitrateLabel->setText("Bitrate: " + QString::fromStdString(meta.bitRateMbitString()) +
                            QString::fromStdString(meta.bitrateWarning()));

    m_fileSizeLabel->setText("Velikost: " + QString::fromStdString(meta.fileSizeString()));

    m_audioLabel->setText(QString("Audio: %1%2")
        .arg(meta.hasAudio() ? "ANO" : "NE")
        .arg(QString::fromStdString(meta.audioWarning())));
}

void MetadataPanel::setMismatch(bool resolution, bool duration, bool fps, bool codec, bool audio) {
    static const char *kRed =
        "QLabel { background-color: #c0392b; color: white;"
        " border-radius: 2px; padding: 2px 4px; margin: 0px;"
        " background-clip: padding-box; }";
    m_resolutionLabel->setStyleSheet(resolution ? kRed : "");
    m_durationLabel->setStyleSheet(duration ? kRed : "");
    m_fpsLabel->setStyleSheet(fps ? kRed : "");
    m_codecLabel->setStyleSheet(codec ? kRed : "");
    m_audioLabel->setStyleSheet(audio ? kRed : "");
}

void MetadataPanel::clear() {
    m_nameLabel->setText("Název: —");
    m_resolutionLabel->setText("Rozlišení: —");
    m_durationText.clear();
    m_framesText.clear();
    m_durationDeviates = false;
    m_framesDeviate = false;
    renderDuration();
    updateBlinkTimer();
    m_fpsLabel->setText("FPS: —");
    m_codecLabel->setText("Kodek: —");
    m_bitrateLabel->setText("Bitrate: —");
    m_fileSizeLabel->setText("Velikost: —");
    m_audioLabel->setText("Audio: —");
    setMismatch(false, false, false, false, false);
}

void MetadataPanel::setBlinkOnDeviation(bool enable) {
    m_blinkEnabled = enable;
    m_blinkRed = false;
    renderDuration();
    updateBlinkTimer();
}

void MetadataPanel::renderDuration() {
    if (!m_blinkEnabled) {
        m_durationLabel->setTextFormat(Qt::PlainText);
        m_durationLabel->setText("Délka: " + (m_durationText.isEmpty() ? QString("—") : m_durationText) +
                                 (m_framesText.isEmpty() ? QString() : ", " + m_framesText));
        return;
    }

    // Bez barvy = výchozí (černá) barva textu, "červená" fáze blikání ji
    // přebije jen u úseku, který se odchyluje od standardu.
    auto segment = [this](const QString &text, bool deviates) {
        const QString escaped = text.toHtmlEscaped();
        return deviates && m_blinkRed
            ? QString("<span style=\"color:#c0392b;\">%1</span>").arg(escaped)
            : escaped;
    };
    QString html = "Délka: " + (m_durationText.isEmpty() ? QString("—")
                                                           : segment(m_durationText, m_durationDeviates));
    if (!m_framesText.isEmpty()) {
        html += ", " + segment(m_framesText, m_framesDeviate);
    }
    m_durationLabel->setTextFormat(Qt::RichText);
    m_durationLabel->setText(html);
}

void MetadataPanel::updateBlinkTimer() {
    const bool needsBlink = m_blinkEnabled && (m_durationDeviates || m_framesDeviate);
    if (!needsBlink) {
        if (m_blinkTimer) m_blinkTimer->stop();
        if (m_blinkRed) {
            m_blinkRed = false;
            renderDuration();
        }
        return;
    }
    if (!m_blinkTimer) {
        m_blinkTimer = new QTimer(this);
        m_blinkTimer->setInterval(500);
        connect(m_blinkTimer, &QTimer::timeout, this, [this] {
            m_blinkRed = !m_blinkRed;
            renderDuration();
        });
    }
    if (!m_blinkTimer->isActive()) {
        m_blinkTimer->start();
    }
}
