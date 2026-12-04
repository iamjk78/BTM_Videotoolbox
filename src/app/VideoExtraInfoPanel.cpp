#include "VideoExtraInfoPanel.hpp"
#include "HoverInfoLabel.hpp"
#include <QGridLayout>
#include <QLabel>
#include <array>
#include <vector>

VideoExtraInfoPanel::VideoExtraInfoPanel(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
}

void VideoExtraInfoPanel::createLayout() {
    m_aspectRatioLabel = new HoverInfoLabel("Poměr stran: —", this);
    m_frameRateModeLabel = new HoverInfoLabel("Snímkování: —", this);
    m_gopLabel = new HoverInfoLabel("GOP (klíčové snímky): —", this);
    m_profileLevelLabel = new HoverInfoLabel("Profil/level: —", this);
    m_maxConsecutiveBFramesLabel = new HoverInfoLabel("B-snímky (nejdelší řetězec): —", this);
    m_pixelFormatLabel = new HoverInfoLabel("Pixel formát: —", this);
    m_containerBitrateLabel = new HoverInfoLabel("Bitrate (celý soubor): —", this);
    m_colorLabel = new HoverInfoLabel("Barevný prostor: —", this);
    m_rotationLabel = new HoverInfoLabel("Rotace: —", this);
    m_fileSizeLabel = new HoverInfoLabel("Velikost souboru: —", this);
    m_fastStartLabel = new HoverInfoLabel("Faststart (rychlý start): —", this);
    m_streamCountLabel = new HoverInfoLabel("Počet stop: —", this);
    m_audioChannelsLabel = new HoverInfoLabel("Kanály: —", this);

    m_aspectRatioLabel->setHoverInfo("Poměr šířky a výšky obrazu. Doporučeno 16:9.");
    m_frameRateModeLabel->setHoverInfo(
        "Konstantní (CFR) nebo proměnná (VFR) frekvence snímků. Doporučeno konstantní (CFR) — "
        "VFR umí na levných přehrávačích způsobit trhané přehrávání.");
    m_gopLabel->setHoverInfo(
        "Interval klíčových snímků, od kterých lze video začít přehrávat bez dekódování všeho "
        "od začátku. Doporučeno ~30 snímků (přibližně 1× za sekundu při 30 FPS).");
    m_profileLevelLabel->setHoverInfo(
        "Konkrétní varianta a náročnost kodeku. Doporučeno High/Main profil s levelem "
        "odpovídajícím rozlišení (4.1 pro FullHD).");
    m_maxConsecutiveBFramesLabel->setHoverInfo(
        "Skutečný nejdelší řetězec B-snímků (obousměrně predikovaných) za sebou — zjištěno "
        "rozborem samotného obrazového proudu, ne z hlavičky souboru (ta může být zavádějící). "
        "Vysoké hodnoty (8+) umí dělat problémy levným/hardwarovým dekodérům (např. Raspberry "
        "Pi signage playery). Appka při vlastním kódování drží max. 2.");
    m_pixelFormatLabel->setHoverInfo(
        "Jak jsou barevná data uvnitř souboru uložená. Doporučeno yuv420p — nejširší podpora "
        "napříč hardwarovými dekodéry.");
    m_containerBitrateLabel->setHoverInfo(
        "Datový tok celého souboru včetně zvuku a režie kontejneru, ne jen obrazu samotného.");
    m_colorLabel->setHoverInfo(
        "Barevná konvence použitá při uložení barev. Doporučeno BT.709 pro HD video.");
    m_rotationLabel->setHoverInfo(
        "Metadata o pootočení videa (běžné u telefonních videí). Doporučeno 0° — appka podle "
        "rotace obraz sama neotáčí a ne všechny přehrávače ji respektují.");
    m_fileSizeLabel->setHoverInfo("Celková velikost souboru na disku.");
    m_fastStartLabel->setHoverInfo(
        "Jestli jsou metadata (moov box) na začátku MP4 souboru. Doporučeno ano — video se pak "
        "dá začít přehrávat okamžitě, bez čekání na celý soubor.");
    m_streamCountLabel->setHoverInfo(
        "Kolik video/audio stop soubor obsahuje. Doporučeno 1 video (nejvýš 1 audio) — víc stop "
        "může plést některé přehrávače.");
    m_audioChannelsLabel->setHoverInfo(
        "Počet audio kanálů (mono/stereo/5.1…), relevantní jen pokud video má zvuk.");

    const std::array<HoverInfoLabel *, 13> labels = {
        m_aspectRatioLabel, m_frameRateModeLabel, m_gopLabel, m_profileLevelLabel,
        m_maxConsecutiveBFramesLabel, m_pixelFormatLabel, m_containerBitrateLabel,
        m_colorLabel, m_rotationLabel, m_fileSizeLabel, m_fastStartLabel,
        m_streamCountLabel, m_audioChannelsLabel,
    };

    // Mřížka po dvou sloupcích — pod sliderem je dost šířky, ať se
    // informace zbytečně nenatahují do jednoho dlouhého sloupce.
    m_grid = new QGridLayout(this);
    constexpr int kColumns = 2;
    for (size_t i = 0; i < labels.size(); ++i) {
        labels[i]->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);
        labels[i]->setWordWrap(true);
        m_grid->addWidget(labels[i], static_cast<int>(i / kColumns),
                          static_cast<int>(i % kColumns));
    }
    m_fixedRowCount = static_cast<int>((labels.size() + kColumns - 1) / kColumns);
}

void VideoExtraInfoPanel::setMetadata(const VideoMetadata &meta) {
    m_aspectRatioLabel->setText("Poměr stran: " +
        QString::fromStdString(meta.displayAspectRatio.empty() ? "—" : meta.displayAspectRatio));
    m_frameRateModeLabel->setText("Snímkování: " + QString::fromStdString(meta.frameRateModeString()));
    m_gopLabel->setText("GOP (klíčové snímky): " + QString::fromStdString(meta.gopString()));
    m_profileLevelLabel->setText("Profil/level: " + QString::fromStdString(meta.profileLevelString()));
    m_maxConsecutiveBFramesLabel->setText("B-snímky (nejdelší řetězec): " + QString::fromStdString(meta.maxConsecutiveBFramesString()));
    m_pixelFormatLabel->setText("Pixel formát: " +
        QString::fromStdString(meta.pixelFormat.empty() ? "—" : meta.pixelFormat));
    m_containerBitrateLabel->setText("Bitrate (celý soubor): " +
        QString::fromStdString(meta.containerBitRateMbitString()));
    m_colorLabel->setText("Barevný prostor: " + QString::fromStdString(meta.colorInfoString()));
    m_rotationLabel->setText("Rotace: " + QString::fromStdString(meta.rotationString()));
    m_fileSizeLabel->setText("Velikost souboru: " + QString::fromStdString(meta.fileSizeString()));
    m_fastStartLabel->setText("Faststart (rychlý start): " + QString::fromStdString(meta.fastStartString()));
    m_streamCountLabel->setText(QString("Počet stop: %1 video, %2 audio%3")
        .arg(meta.videoStreamCount)
        .arg(meta.audioStreamCount)
        .arg(QString::fromStdString(meta.streamCountWarning())));
    m_audioChannelsLabel->setText("Kanály: " + QString::fromStdString(meta.audioChannelsString()));

    // Volné metadata tagy — jen ty, které se u tohohle konkrétního
    // souboru podařilo vyčíst (jiný soubor jich může mít jiný počet),
    // proto se vytváří/ruší dynamicky, ne jako pevná sada výš.
    for (QLabel *label : m_dynamicTagLabels) {
        m_grid->removeWidget(label);
        label->deleteLater();
    }
    m_dynamicTagLabels.clear();

    std::vector<QString> tagLines;
    auto addIfPresent = [&](const std::string &value, const QString &label) {
        if (!value.empty()) {
            tagLines.push_back(label + ": " + QString::fromStdString(value));
        }
    };
    addIfPresent(meta.metaEncoder, "Vytvořeno v");
    addIfPresent(meta.creationTimeString(), "Datum vytvoření");
    addIfPresent(meta.metaDeviceMake, "Výrobce zařízení");
    addIfPresent(meta.metaDeviceModel, "Model zařízení");
    addIfPresent(meta.metaAuthor, "Autor");
    addIfPresent(meta.metaCopyright, "Copyright");
    addIfPresent(meta.metaComment, "Poznámka");

    constexpr int kColumns = 2;
    for (size_t i = 0; i < tagLines.size(); ++i) {
        auto label = new QLabel(tagLines[i], this);
        label->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);
        label->setWordWrap(true);
        m_grid->addWidget(label, m_fixedRowCount + static_cast<int>(i / kColumns),
                          static_cast<int>(i % kColumns));
        m_dynamicTagLabels.push_back(label);
    }
}

void VideoExtraInfoPanel::clear() {
    setMetadata(VideoMetadata{});
}
