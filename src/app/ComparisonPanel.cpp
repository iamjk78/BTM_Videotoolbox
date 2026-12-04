#include "ComparisonPanel.hpp"
#include "ZoomDialog.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPixmap>
#include <QTimer>
#include <QMouseEvent>
#include <cmath>

ComparisonPanel::ComparisonPanel(QWidget *parent)
    : QWidget(parent)
{
    createLayout();
}

void ComparisonPanel::createLayout() {
    auto layout = new QVBoxLayout(this);

    // Výsledek porovnání — průměrná podobnost
    m_resultLabel = new QLabel("Výsledek: —", this);
    m_resultLabel->setStyleSheet("font-weight: bold; font-size: 14px;");
    m_resultLabel->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);

    // Slovní vyhodnocení (jsou/nejsou stejné) — stejné písmo, tučně, s barvou
    m_verdictLabel = new QLabel("—", this);
    m_verdictLabel->setStyleSheet("font-weight: bold; font-size: 14px; padding: 2px 4px; margin: 0px;");
    m_verdictLabel->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);

    layout->addWidget(m_resultLabel, 0, Qt::AlignLeft);
    layout->addWidget(m_verdictLabel, 0, Qt::AlignLeft);

    // Poznámka k rozdílné délce videí (viz report.durationMismatch).
    // Bez explicitního zarovnání v addWidget() — s Qt::AlignLeft by se label
    // nenatáhl na celou dostupnou šířku a wordWrap by špatně spočítal
    // potřebnou výšku (text by se pak překrýval s widgetem pod ním).
    m_durationNoteLabel = new QLabel(this);
    m_durationNoteLabel->setStyleSheet("color: #b8860b; font-size: 12px;");
    m_durationNoteLabel->setWordWrap(true);
    m_durationNoteLabel->setVisible(false);
    layout->addWidget(m_durationNoteLabel);

    // Poznámka k rozdílnému rozlišení (viz report.resolutionMismatch) — stejná
    // logika jako u délky, jen bez alignmentu kvůli wordWrap (viz výše).
    m_resolutionNoteLabel = new QLabel(this);
    m_resolutionNoteLabel->setStyleSheet("color: #b8860b; font-size: 12px;");
    m_resolutionNoteLabel->setWordWrap(true);
    m_resolutionNoteLabel->setVisible(false);
    layout->addWidget(m_resolutionNoteLabel);

    layout->addSpacing(10);

    // Náhled nejrozdílnějšího frame — zobrazí se jen když videa NEJSOU
    // identická (u identických není co ukazovat).
    m_thumbCaption = new QLabel("Nejrozdílnější frame:", this);
    layout->addWidget(m_thumbCaption);

    m_thumb = new QLabel(this);
    m_thumb->setMinimumSize(320, 180);
    m_thumb->setAlignment(Qt::AlignCenter);
    m_thumb->setStyleSheet("border: 1px solid #888; cursor: pointer;");
    m_thumb->installEventFilter(this);

    auto thumbLayout = new QHBoxLayout();
    thumbLayout->addWidget(m_thumb);
    thumbLayout->addStretch();
    layout->addLayout(thumbLayout);

    layout->addStretch();

    // Timer na blikání obrázku
    m_blinkTimer = new QTimer(this);
    connect(m_blinkTimer, &QTimer::timeout, this, &ComparisonPanel::onBlinkTimer);

    clear();
}

void ComparisonPanel::setReport(const ComparisonReport &report) {
    // Výsledek — průměrná podobnost
    m_resultLabel->setText(QString::asprintf("Výsledek: %.1f %% podobnosti",
                                              report.averageSimilarity));

    // Slovní vyhodnocení s barvou (zelená = stejná, červená = rozdílná)
    bool identical = report.areIdentical();
    QString verdict = identical
        ? "Videa jsou IDENTICKÁ"
        : "Videa NEJSOU identická";

    QString backgroundColor = identical
        ? "#27ae60"  // zelená
        : "#c0392b"; // červená
    QString style = QString(
        "font-weight: bold; font-size: 14px; padding: 2px 4px; margin: 0px;"
        "background-color: %1; color: white; border-radius: 2px; background-clip: padding-box;"
    ).arg(backgroundColor);

    m_verdictLabel->setText(verdict);
    m_verdictLabel->setStyleSheet(style);

    // Různá délka videí sama o sobě znamená, že NEJSOU identická — delší
    // video obsahuje navíc obsah, který to kratší nemá. Vysvětlíme to
    // uživateli, ať je jasné, proč, i když se překrývající se úsek shodoval.
    if (report.durationMismatch) {
        QString longerSide = report.durationDiffMs > 0 ? "Levé" : "Pravé";
        m_durationNoteLabel->setText(QString::asprintf(
            "%s video je o %.1f s delší, obsahuje tedy navíc obsah, který druhé "
            "video nemá — proto videa NEJSOU identická (přesahující část "
            "nebylo možné porovnat).",
            longerSide.toUtf8().constData(), std::abs(report.durationDiffMs) / 1000.0));
        m_durationNoteLabel->setVisible(true);
    } else {
        m_durationNoteLabel->setVisible(false);
    }

    // Rozdílné rozlišení sama o sobě znamená, že videa NEJSOU identická —
    // pixelové porovnání framů různé velikosti nedává smysl.
    if (report.resolutionMismatch) {
        m_resolutionNoteLabel->setText(QString::asprintf(
            "Levé video: %d×%d, Pravé video: %d×%d — rozdílné rozlišení, "
            "pixelové porovnání (a náhled rozdílů) mezi framy různé velikosti "
            "nedává smysl.",
            report.leftMetadata.width, report.leftMetadata.height,
            report.rightMetadata.width, report.rightMetadata.height));
        m_resolutionNoteLabel->setVisible(true);
    } else {
        m_resolutionNoteLabel->setVisible(false);
    }

    // U identických videí není co ukazovat — žádné rozdíly tam nejsou.
    if (identical) {
        m_thumbCaption->setVisible(false);
        m_thumb->setVisible(false);
        m_blinkTimer->stop();
        return;
    }

    // Diff náhled u rozdílného rozlišení engine ani negeneruje (viz
    // ComparisonEngine.cpp) — sekci schováme, vysvětlení už dala poznámka výše.
    if (report.resolutionMismatch) {
        m_thumbCaption->setVisible(false);
        m_thumb->setVisible(false);
        m_blinkTimer->stop();
        return;
    }

    m_thumbCaption->setVisible(true);
    m_thumb->setVisible(true);

    // Dekóduj JPEG do QPixmap zmenšené na velikost náhledu (bez side-efektu na label).
    auto decode = [](const std::vector<uint8_t> &jpeg) -> QPixmap {
        QPixmap pm;
        if (!jpeg.empty()) {
            pm.loadFromData(jpeg.data(), static_cast<uint>(jpeg.size()), "JPEG");
            pm = pm.scaled(320, 180, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        return pm;
    };

    // Náhled nejrozdílnějšího frame — zvýrazněná i original verze (pro blikání).
    m_thumbHighlighted = decode(report.leftThumbnailJpeg);
    m_thumbOriginal = decode(report.leftThumbnailJpegOriginal);

    // Úvodní stav = zvýrazněný náhled (nebo "—" když data chybí).
    if (m_thumbHighlighted.isNull()) {
        m_thumb->setText("—");
    } else {
        m_thumb->setPixmap(m_thumbHighlighted);
    }

    if (report.mostDifferentFrameMs >= 0) {
        // Čas, ne index vzorku — index vzorku (50ms odstup) by se plel se
        // skutečným číslem snímku videa, které appka ukazuje jinde (slider).
        m_thumbCaption->setText(QString::asprintf(
            "Nejrozdílnější místo (čas %.2f s):",
            report.mostDifferentFrameMs / 1000.0));
    }

    // Uložíme celý frame pro zoom dialog (obě verze — šedá a červená)
    m_fullFrameGray = report.leftFullFrameGray;
    m_fullFrameRed = report.leftFullFrameRed;

    // Začni blikání, pokud jsou obě sady obrázků k dispozici
    if (!m_thumbHighlighted.isNull() && !m_thumbOriginal.isNull()) {
        startBlink();
    }
}

void ComparisonPanel::clear() {
    m_resultLabel->setText("Výsledek: —");
    m_verdictLabel->setText("—");
    m_verdictLabel->setStyleSheet("font-weight: bold; font-size: 14px; padding: 2px 4px; margin: 0px;");
    m_durationNoteLabel->setVisible(false);
    m_resolutionNoteLabel->setVisible(false);
    m_thumbCaption->setVisible(false);
    m_thumb->setVisible(false);
    m_thumb->setText("—");
    m_thumbCaption->setText("Nejrozdílnější frame:");
    m_thumbHighlighted = QPixmap();
    m_thumbOriginal = QPixmap();
    if (m_blinkTimer) {
        m_blinkTimer->stop();
    }
}

QWidget *ComparisonPanel::mostRelevantWidget() const {
    return m_thumb->isVisible() ? static_cast<QWidget *>(m_thumb)
                                 : static_cast<QWidget *>(m_verdictLabel);
}

void ComparisonPanel::startBlink() {
    m_showHighlighted = true;
    m_blinkTimer->start(500);  // Blikání každých 500ms (highlighted/original)
}

void ComparisonPanel::onBlinkTimer() {
    m_showHighlighted = !m_showHighlighted;

    if (m_showHighlighted) {
        m_thumb->setPixmap(m_thumbHighlighted);
    } else {
        m_thumb->setPixmap(m_thumbOriginal);
    }
}

bool ComparisonPanel::eventFilter(QObject *obj, QEvent *event) {
    if (event->type() == QEvent::MouseButtonPress && obj == m_thumb) {
        // Klik na náhled → zoom dialog s celým frame a blikajícími diff pixely
        if (!m_fullFrameGray.empty() && !m_fullFrameRed.empty()) {
            auto zoomDialog = new ZoomDialog(
                m_fullFrameGray, m_fullFrameRed,
                "Zoom — Detail rozdílů",
                this);
            zoomDialog->exec();
            delete zoomDialog;
        }
        return true;
    }
    return QWidget::eventFilter(obj, event);
}
