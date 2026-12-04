#include "VideoAnalysisPanel.hpp"
#include "HoverInfoLabel.hpp"
#include <QVBoxLayout>
#include <QFileInfo>

VideoAnalysisPanel::VideoAnalysisPanel(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
}

void VideoAnalysisPanel::createLayout() {
    auto layout = new QVBoxLayout(this);

    m_nameLabel = new HoverInfoLabel("Název: —", this);
    m_resolutionLabel = new HoverInfoLabel("Rozlišení: —", this);
    m_durationLabel = new HoverInfoLabel("Délka: —", this);
    m_fpsLabel = new HoverInfoLabel("FPS: —", this);
    m_codecLabel = new HoverInfoLabel("Kodek: —", this);
    m_bitrateLabel = new HoverInfoLabel("Bitrate: —", this);
    m_audioLabel = new HoverInfoLabel("Audio: —", this);

    // Labely se mají zabalit kolem textu (ne roztahovat na šířku). Bez
    // wordWrap — tenhle panel je vnořený uvnitř vodorovného contentLayout
    // (vedle přehrávače v ExploreVideoPage), kde QHBoxLayout neumí správně
    // spočítat heightForWidth() zalomeného textu (známé omezení Qt) a
    // řádky by se překrývaly. Bez zalomení dlouhý název jen přeteče na
    // jednom řádku — stejné chování jako u MetadataPanel, který má stejnou
    // sadu polí a se stejným řešením (žádný wordWrap) nikdy tenhle problém
    // neměl.
    m_nameLabel->setHoverInfo("Název souboru, ze kterého se video načetlo.");
    m_resolutionLabel->setHoverInfo(
        "Šířka a výška obrazu v pixelech. Doporučeno 1920×1080 px (FullHD).");
    m_durationLabel->setHoverInfo(
        "Celková délka videa. Záleží na konkrétním nasazení.");
    m_fpsLabel->setHoverInfo(
        "Snímková frekvence — kolik snímků za sekundu video obsahuje. Doporučeno 30 FPS.");
    m_codecLabel->setHoverInfo(
        "Způsob komprese obrazu. Doporučeno H.264 — nejširší kompatibilita se staršími/levnými zařízeními.");
    m_bitrateLabel->setHoverInfo(
        "Kolik dat za sekundu video zabírá. Doporučeno do 6 Mbit/s.");
    m_audioLabel->setHoverInfo(
        "Jestli video obsahuje zvukovou stopu. Doporučeno bez zvuku pro CMS smyčky.");

    for (auto label : {m_nameLabel, m_resolutionLabel, m_durationLabel,
                       m_fpsLabel, m_codecLabel, m_bitrateLabel, m_audioLabel}) {
        label->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
        layout->addWidget(label, 0, Qt::AlignLeft);
    }

    layout->addStretch();
}

void VideoAnalysisPanel::setMetadata(const VideoMetadata &meta) {
    QString fileName = QFileInfo(QString::fromStdString(meta.filePath)).fileName();
    m_nameLabel->setText("Název: " + (fileName.isEmpty() ? "—" : fileName));

    // Jednotka "px" jen když je rozlišení skutečně známé (jinak by
    // vyšlo matoucí "— px").
    const QString resolutionUnit = (meta.width > 0 && meta.height > 0) ? " px" : "";
    m_resolutionLabel->setText("Rozlišení: " + QString::fromStdString(meta.resolutionString()) +
                                resolutionUnit +
                                QString::fromStdString(meta.resolutionWarning()));

    const QString frames = meta.frameCount() > 0
        ? QString(", %1 snímků").arg(meta.frameCount()) : QString();
    m_durationLabel->setText("Délka: " + QString::fromStdString(meta.durationSecondsString()) +
                             frames +
                             QString::fromStdString(meta.durationWarning()) +
                             QString::fromStdString(meta.frameCountWarning()));

    m_fpsLabel->setText(QString("FPS: %1%2")
        .arg(meta.fps, 0, 'f', 2)
        .arg(QString::fromStdString(meta.fpsWarning())));

    m_codecLabel->setText("Kodek: " + QString::fromStdString(meta.videoCodec.empty() ? "—" : meta.videoCodec) +
                          QString::fromStdString(meta.codecWarning()));

    m_bitrateLabel->setText("Bitrate: " + QString::fromStdString(meta.bitRateMbitString()) +
                            QString::fromStdString(meta.bitrateWarning()));

    m_audioLabel->setText(QString("Audio: %1%2")
        .arg(meta.hasAudio() ? "ANO" : "NE")
        .arg(QString::fromStdString(meta.audioWarning())));
}

void VideoAnalysisPanel::clear() {
    setMetadata(VideoMetadata{});
}
