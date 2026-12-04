#include "ImageMetadataPanel.hpp"
#include "../core/JpegQualityEstimator.hpp"
#include <QVBoxLayout>
#include <QLabel>
#include <QFileInfo>
#include <QProcess>
#include <QDir>
#include <QDesktopServices>
#include <QUrl>
#include <numeric>
#include <cmath>
#include <limits>

namespace {

// Přesně zjednodušený poměr (přes gcd) může u "ošklivých" rozlišení
// (nesoudělná čísla) vyjít jako trojciferný zlomek (např. 287:510) —
// nečitelné. Místo toho hledáme nejbližší "hezký" poměr: nejdřív
// jednociferný (1-9 : 1-9), pokud je dost blízko (do 2 % odchylky),
// jinak nejlepší dvouciferný (1-99 : 1-99).
QString niceAspectRatio(int w, int h) {
    const int divisor = std::gcd(w, h);
    const int exactP = w / divisor;
    const int exactQ = h / divisor;
    if (exactP <= 99 && exactQ <= 99) {
        return QString("%1:%2").arg(exactP).arg(exactQ);
    }

    const double ratio = static_cast<double>(w) / h;

    auto bestApprox = [ratio](int maxValue) {
        int bestP = 0, bestQ = 0;
        double bestErr = std::numeric_limits<double>::max();
        for (int q = 1; q <= maxValue; ++q) {
            const int p = static_cast<int>(std::lround(ratio * q));
            if (p < 1 || p > maxValue) continue;
            const double err = std::abs(static_cast<double>(p) / q - ratio) / ratio;
            if (err < bestErr) {
                bestErr = err;
                bestP = p;
                bestQ = q;
            }
        }
        return std::make_tuple(bestP, bestQ, bestErr);
    };

    const auto [singleP, singleQ, singleErr] = bestApprox(9);
    if (singleQ != 0 && singleErr < 0.02) {
        return QString("%1:%2").arg(singleP).arg(singleQ);
    }

    const auto [twoP, twoQ, twoErr] = bestApprox(99);
    if (twoQ != 0) {
        return QString("%1:%2").arg(twoP).arg(twoQ);
    }
    return QString("%1:%2").arg(exactP).arg(exactQ);  // nemělo by nastat
}

}  // namespace

ImageMetadataPanel::ImageMetadataPanel(QWidget *parent)
    : QWidget(parent)
{
    // Expanding jako ImageDropWidget vedle sebe — ať si podle 1:1 stretch
    // reálně rozdělí místo napůl, ne jen podle přirozené šířky textu.
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    createLayout();
}

void ImageMetadataPanel::createLayout() {
    auto layout = new QVBoxLayout(this);

    m_nameLabel = new QLabel("Název: —", this);
    m_nameLabel->setCursor(Qt::PointingHandCursor);
    m_nameLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_nameLabel->setToolTip("Zobrazit v Průzkumníku/Finderu");
    connect(m_nameLabel, &QLabel::linkActivated, this, &ImageMetadataPanel::onNameClicked);

    m_resolutionLabel = new QLabel("Rozlišení: —", this);
    m_aspectRatioLabel = new QLabel("Poměr stran: —", this);
    m_formatLabel = new QLabel("Formát: —", this);
    m_sizeLabel = new QLabel("Velikost: —", this);
    m_qualityLabel = new QLabel(this);
    m_qualityLabel->setVisible(false);  // jen u JPEG, viz setImage()

    for (auto label : {m_nameLabel, m_resolutionLabel, m_aspectRatioLabel,
                       m_formatLabel, m_sizeLabel, m_qualityLabel}) {
        label->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
        layout->addWidget(label, 0, Qt::AlignLeft);
    }

    layout->addStretch();

    clear();  // dokud není obrázek načtený, nezobrazuje se vůbec nic
}

void ImageMetadataPanel::setImage(const QImage &image, const QString &filePath) {
    m_filePath = filePath;
    QFileInfo info(filePath);

    for (auto label : {m_nameLabel, m_resolutionLabel, m_aspectRatioLabel,
                       m_formatLabel, m_sizeLabel}) {
        label->setVisible(true);
    }

    // Odkaz jen vizuálně vypadá jako text — href je nepodstatný, jen aby
    // QLabel vůbec vydal linkActivated a šlo se na text kliknout.
    m_nameLabel->setText(QString("Název: <a href=\"#\" style=\"color:#3f7fc4;\">%1</a>")
        .arg(info.fileName().toHtmlEscaped()));

    m_resolutionLabel->setText(QString("Rozlišení: %1×%2 px")
        .arg(image.width()).arg(image.height()));

    if (image.width() > 0 && image.height() > 0) {
        m_aspectRatioLabel->setText("Poměr stran: " + niceAspectRatio(image.width(), image.height()));
    } else {
        m_aspectRatioLabel->setText("Poměr stran: —");
    }

    m_formatLabel->setText("Formát: " + info.suffix().toUpper());

    const double sizeMb = info.size() / (1024.0 * 1024.0);
    m_sizeLabel->setText(QString::asprintf("Velikost: %.2f MB", sizeMb));

    // Odhad kvality dává smysl jen u JPEG (jediný běžný ztrátový formát,
    // u kterého jde kvalita spolehlivě vyčíst z kvantizačních tabulek) —
    // u bezztrátových formátů (PNG, BMP…) se řádek jednoduše skryje.
    const QString suffix = info.suffix().toLower();
    if (suffix == "jpg" || suffix == "jpeg") {
        const int quality = JpegQualityEstimator::estimate(filePath.toStdString());
        if (quality >= 0) {
            const bool good = quality >= 85;
            m_qualityLabel->setText(QString("Kvalita: %1").arg(good ? "Dobrá" : "Nízká"));
            m_qualityLabel->setStyleSheet(good
                ? "color: #2fa77a; font-weight: bold;"
                : "color: #c0392b; font-weight: bold;");
            m_qualityLabel->setVisible(true);
        } else {
            m_qualityLabel->setVisible(false);
        }
    } else {
        m_qualityLabel->setVisible(false);
    }
}

void ImageMetadataPanel::clear() {
    m_filePath.clear();
    // Dokud není obrázek načtený, se nezobrazuje vůbec nic (žádné "—"
    // placeholdery) — celý panel je prázdný.
    for (auto label : {m_nameLabel, m_resolutionLabel, m_aspectRatioLabel,
                       m_formatLabel, m_sizeLabel, m_qualityLabel}) {
        label->setVisible(false);
    }
}

void ImageMetadataPanel::onNameClicked() {
    if (m_filePath.isEmpty()) {
        return;
    }

#if defined(Q_OS_MAC)
    QProcess::startDetached("open", {"-R", m_filePath});
#elif defined(Q_OS_WIN)
    QProcess::startDetached("explorer.exe",
        {"/select," + QDir::toNativeSeparators(m_filePath)});
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_filePath).absolutePath()));
#endif
}
