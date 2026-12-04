#include "ToolCardWidget.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QGraphicsDropShadowEffect>
#include <QColor>
#include <QFont>
#include <QFontMetrics>

ToolCardWidget::ToolCardWidget(const QString &shortcutLabel, const QString &emoji,
                               const QString &title, const QString &subtitle,
                               bool available, QWidget *parent)
    : QFrame(parent), m_available(available)
{
    setObjectName("toolCard");
    setAttribute(Qt::WA_StyledBackground, true);
    setFrameShape(QFrame::NoFrame);
    setMinimumSize(210, 175);
    setCursor(available ? Qt::PointingHandCursor : Qt::ArrowCursor);

    // Jemný gradient + zaoblené rohy dávají dlaždici prostorový, "lesklý"
    // dojem. Hover zesvětlí povrch a zbarví okraj — vizuální potvrzení,
    // že je karta klikatelná.
    setStyleSheet(
        "QFrame#toolCard {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
        "              stop:0 #ffffff, stop:0.5 #f6f7f9, stop:1 #eaecef);"
        "  border: 1px solid #d7d9dd;"
        "  border-radius: 14px;"
        "}"
        "QFrame#toolCard:hover {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
        "              stop:0 #ffffff, stop:0.5 #eef5fc, stop:1 #ddeaf8);"
        "  border: 1px solid #6ba3e0;"
        "}"
        "QFrame#toolCard:disabled {"
        "  background: #eeeeee;"
        "  border: 1px solid #e2e2e2;"
        "}"
    );

    // Vznášející se dojem ("prostorové") — jemný stín pod dlaždicí.
    // Neaktivní karty stín nemají, ať vizuálně "leží" níž.
    if (available) {
        auto shadow = new QGraphicsDropShadowEffect(this);
        shadow->setBlurRadius(20);
        shadow->setOffset(0, 4);
        shadow->setColor(QColor(0, 0, 0, 45));
        setGraphicsEffect(shadow);
    }

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 10, 14, 14);

    // Horní řádek: písmeno (klávesová zkratka) vlevo, badge "Připravujeme"
    // vpravo — jen u nedostupných karet. U dostupných se badge nezobrazuje
    // vůbec (nezabírá zbytečně místo).
    auto topRow = new QHBoxLayout();

    // Klávesová zkratka vypadá jako skutečná klávesnicová klávesa (keycap) —
    // dvojnásobná velikost oproti dřívějšímu prostému písmenku, ať je jasné,
    // že jde o něco, co se dá stisknout, ne jen popisek.
    auto shortcutLabelWidget = new QLabel(shortcutLabel, this);
    shortcutLabelWidget->setFixedSize(30, 30);
    shortcutLabelWidget->setAlignment(Qt::AlignCenter);
    shortcutLabelWidget->setStyleSheet(available
        // Tmavá klávesa jako na skutečné klávesnici — gradient světlejší
        // nahoře/tmavší dole napodobuje zkosenou horní plochu, silnější
        // spodní okraj dodává hloubku (klávesa "vystupuje" z dlaždice).
        ? "font-weight: bold; font-size: 15px; color: #f5f5f5;"
          "background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
          "            stop:0 #52565d, stop:1 #2b2d31);"
          "border: 1px solid #1c1d20; border-bottom: 2px solid #121316;"
          "border-radius: 5px;"
        : "font-weight: bold; font-size: 15px; color: #f0f0f0;"
          "background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
          "            stop:0 #b3b3b3, stop:1 #939393);"
          "border: 1px solid #808080; border-bottom: 2px solid #737373;"
          "border-radius: 5px;");
    topRow->addWidget(shortcutLabelWidget);
    topRow->addStretch();

    if (!available) {
        auto badge = new QLabel("Připravujeme", this);
        badge->setStyleSheet(
            "background-color: #e0e0e0; color: #888888;"
            "padding: 1px 6px; border-radius: 3px; font-size: 9px;");
        topRow->addWidget(badge);
    }

    layout->addLayout(topRow);
    layout->addStretch();

    // Ikona (nebo animace) vycentrovaná na střed dlaždice.
    m_iconRow = new QHBoxLayout();
    m_iconRow->addStretch();

    auto emojiPlate = new QLabel(emoji, this);
    emojiPlate->setFixedSize(84, 84);
    emojiPlate->setAlignment(Qt::AlignCenter);
    emojiPlate->setStyleSheet(available
        ? "background-color: #e3f0fc; border-radius: 42px; font-size: 36px;"
        : "background-color: #e2e2e2; border-radius: 42px; font-size: 36px;");
    m_iconWidget = emojiPlate;
    m_iconRow->addWidget(m_iconWidget);
    m_iconRow->addStretch();

    layout->addLayout(m_iconRow);
    layout->addStretch();

    auto titleLabel = new QLabel(title, this);
    // Bez zalamování by dlouhý název (např. "Zkrácení a prodloužení videa")
    // nastavil minimální šířku karty a sloupec s ní by byl širší než ostatní.
    titleLabel->setWordWrap(true);
    titleLabel->setStyleSheet(available
        ? "font-weight: bold; font-size: 14px; background: transparent;"
        : "font-weight: bold; font-size: 14px; color: #888888; background: transparent;");
    layout->addWidget(titleLabel);

    auto subtitleLabel = new QLabel(subtitle, this);
    subtitleLabel->setWordWrap(true);
    subtitleLabel->setStyleSheet(available
        ? "font-size: 12px; color: #555555; background: transparent;"
        : "font-size: 12px; color: #aaaaaa; background: transparent;");
    layout->addWidget(subtitleLabel);

    // Pevné místo pro 1 řádek názvu a 2 řádky popisku, ať je ikona na všech
    // dlaždicích v řadě na stejné výšce bez ohledu na délku textu. Výška se
    // počítá z písma (px stejné jako ve stylesheetu výš), ne z čísla;
    // minimum (ne pevná výška), aby se delší text nikdy neořízl.
    QFont titleFont = titleLabel->font();
    titleFont.setPixelSize(14);
    titleFont.setBold(true);
    QFont subtitleFont = subtitleLabel->font();
    subtitleFont.setPixelSize(12);
    titleLabel->setMinimumHeight(QFontMetrics(titleFont).lineSpacing());
    subtitleLabel->setMinimumHeight(2 * QFontMetrics(subtitleFont).lineSpacing());
    titleLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    subtitleLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);

    if (!available) {
        setEnabled(false);
    }
}

void ToolCardWidget::setIconWidget(QWidget *widget) {
    m_iconRow->removeWidget(m_iconWidget);
    m_iconWidget->deleteLater();
    m_iconWidget = widget;
    m_iconRow->insertWidget(1, m_iconWidget);
}

void ToolCardWidget::mousePressEvent(QMouseEvent *event) {
    if (m_available && event->button() == Qt::LeftButton) {
        emit clicked();
    }
    QFrame::mousePressEvent(event);
}
