#include "LauncherWidget.hpp"
#include "AppHelpDialog.hpp"
#include "NewsDialog.hpp"
#include "ContactDialog.hpp"
#include "ScrollToTopButton.hpp"
#include "ToolCardWidget.hpp"
#include "FilmScanAnimation.hpp"
#include "CompareFlowAnimation.hpp"
#include "TranscodeAnimation.hpp"
#include "MergeAnimation.hpp"
#include "ImageToVideoAnimation.hpp"
#include "GifAnimation.hpp"
#include "ShrinkAnimation.hpp"
#include "ThumbnailAnimation.hpp"
#include "VideowallAnimation.hpp"
#include "LedRingAnimation.hpp"
#include "LedWallAnimation.hpp"
#include "TrimAnimation.hpp"
#include "TotemScreenAnimation.hpp"
#include <QVBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QFrame>
#include <QLabel>
#include <QKeyEvent>
#include <QPushButton>

LauncherWidget::LauncherWidget(QWidget *parent)
    : QWidget(parent), m_cards(buildCards())
{
    setFocusPolicy(Qt::StrongFocus);

    // Obsah je uvnitř QScrollArea — s rostoucím počtem karet se appka
    // nezačne "ořezávat" mimo okno, jen se objeví svislý scrollbar.
    auto content = new QWidget;
    content->setStyleSheet("background-color: #f0f1f4;");

    auto scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidget(content);

    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->addWidget(scrollArea);

    auto layout = new QVBoxLayout(content);
    layout->setContentsMargins(24, 24, 24, 24);

    // Titulek vlevo, tlačítka Aktualizace/Nápověda vpravo nahoře — stejný
    // "ghost" styl tlačítek jako v ComparisonPage (Zpět/Nápověda), pro
    // vizuální konzistenci napříč appkou.
    auto headerLayout = new QHBoxLayout();

    auto titleColumn = new QVBoxLayout();
    auto title = new QLabel("BTM Videotoolbox", content);
    title->setStyleSheet("font-size: 20px; font-weight: bold; background: transparent;");
    titleColumn->addWidget(title);

    auto subtitle = new QLabel("Vyber si nástroj (nebo stiskni písmeno)", content);
    subtitle->setStyleSheet("font-size: 13px; color: #666666; background: transparent;");
    titleColumn->addWidget(subtitle);

    headerLayout->addLayout(titleColumn);
    headerLayout->addStretch();

    // Stejné styly jako toolbar uvnitř dlaždic (groupBtnStyle/
    // groupFrameStyle, viz CLAUDE.md "Design toolbaru") — dřív měla tahle
    // hlavičková tlačítka vlastní "ghost" styl (viditelný okraj, šedý
    // text), což vypadalo jako jiná appka. Teď jsou to ostrůvky
    // (QFrame#toolbarGroup) se stejnými tlačítky jako všude jinde.
    const QString groupBtnStyle =
        "QPushButton {"
        "  font-size: 12px; font-weight: 500; padding: 6px 12px;"
        "  border: 1px solid transparent; border-radius: 6px;"
        "  background: transparent; color: #2b2f36;"
        "}"
        "QPushButton:hover { background: #ffffff; border-color: #d7d9dd; }"
        "QPushButton:disabled { color: #a8a8a8; }";

    const QString groupFrameStyle =
        "QFrame#toolbarGroup {"
        "  background: #f6f7f9; border: 1px solid #d7d9dd; border-radius: 9px;"
        "}";

    // Každé tlačítko má vlastní ostrůvek — i samo v ostrůvku je to platný
    // vzor (viz "Otevřít video" na kartě Prozkoumat video, CLAUDE.md).
    auto islanded = [&groupBtnStyle, &groupFrameStyle, content](QPushButton *btn) {
        auto frame = new QFrame(content);
        frame->setObjectName("toolbarGroup");
        frame->setStyleSheet(groupFrameStyle);
        auto frameLayout = new QHBoxLayout(frame);
        frameLayout->setContentsMargins(3, 3, 3, 3);
        frameLayout->setSpacing(2);
        btn->setStyleSheet(groupBtnStyle);
        frameLayout->addWidget(btn);
        return frame;
    };

    auto updateBtn = new QPushButton("⬆️ Aktualizace", content);
    connect(updateBtn, &QPushButton::clicked, this, &LauncherWidget::onCheckUpdates);

    auto newsBtn = new QPushButton("🗞️ Novinky", content);
    connect(newsBtn, &QPushButton::clicked, this, &LauncherWidget::onShowNews);

    auto updateColumn = new QVBoxLayout();
    updateColumn->setSpacing(6);
    updateColumn->addWidget(islanded(updateBtn));
    updateColumn->addWidget(islanded(newsBtn));

    auto helpBtn = new QPushButton("❓ Nápověda", content);
    connect(helpBtn, &QPushButton::clicked, this, &LauncherWidget::onShowHelp);

    auto contactBtn = new QPushButton("✉️ Kontakt", content);
    connect(contactBtn, &QPushButton::clicked, this, &LauncherWidget::onShowContact);

    auto helpColumn = new QVBoxLayout();
    helpColumn->setSpacing(6);
    helpColumn->addWidget(islanded(helpBtn));
    helpColumn->addWidget(islanded(contactBtn));

    headerLayout->addLayout(updateColumn);
    headerLayout->addLayout(helpColumn);

    layout->addLayout(headerLayout);
    layout->addSpacing(16);

    auto grid = new QGridLayout();
    grid->setSpacing(16);

    constexpr int kColumns = 4;
    // Stejný poměr všech sloupců — dlaždice mají mít stejnou šířku bez ohledu
    // na délku textu uvnitř.
    for (int column = 0; column < kColumns; ++column) {
        grid->setColumnStretch(column, 1);
    }
    for (size_t i = 0; i < m_cards.size(); ++i) {
        const auto &def = m_cards[i];
        const QString shortcutLabel(QChar('A' + static_cast<int>(i)));
        auto card = new ToolCardWidget(shortcutLabel, def.emoji,
                                        def.title, def.subtitle,
                                        def.available, content);
        if (def.available) {
            connect(card, &ToolCardWidget::clicked, this, [this, id = def.id, title = def.title] {
                emit toolRequested(id, title);
            });
        }
        // Každá karta má animaci odpovídající tomu, co nástroj dělá —
        // i nedostupné/zástupné (jen ztlumenou barvou, viz jednotlivé
        // Animation třídy). Frekvence překreslování je nízká (150 ms,
        // viz #33), aby appka i s animací na všech 13 dlaždicích najednou
        // zbytečně nezatěžovala procesor v klidu na launcheru.
        if (def.id == "prozkoumat_video") {
            card->setIconWidget(new FilmScanAnimation(card));
        } else if (def.id == "porovnani") {
            card->setIconWidget(new CompareFlowAnimation(card));
        } else if (def.id == "prekodovani") {
            card->setIconWidget(new TranscodeAnimation(card));
        } else if (def.id == "spojovani") {
            card->setIconWidget(new MergeAnimation(card));
        } else if (def.id == "obrazek_na_video") {
            card->setIconWidget(new ImageToVideoAnimation(card));
        } else if (def.id == "video_na_gif") {
            card->setIconWidget(new GifAnimation(card));
        } else if (def.id == "zmenseni_obrazku") {
            card->setIconWidget(new ShrinkAnimation(card));
        } else if (def.id == "nahledy_videa") {
            card->setIconWidget(new ThumbnailAnimation(card));
        } else if (def.id == "videowall") {
            card->setIconWidget(new VideowallAnimation(card));
        } else if (def.id == "led_prstenec") {
            card->setIconWidget(new LedRingAnimation(card));
        } else if (def.id == "led_velkoformat") {
            card->setIconWidget(new LedWallAnimation(card));
        } else if (def.id == "zkraceni_prodlouzeni") {
            card->setIconWidget(new TrimAnimation(card));
        } else if (def.id == "test_totem_31015") {
            card->setIconWidget(new TotemScreenAnimation(card));
        }
        grid->addWidget(card, static_cast<int>(i / kColumns),
                         static_cast<int>(i % kColumns));
    }

    layout->addLayout(grid);
    layout->addStretch();

    new ScrollToTopButton(this, scrollArea);
}

void LauncherWidget::onCheckUpdates() {
    emit updateCheckRequested();
}

void LauncherWidget::onShowNews() {
    NewsDialog dlg(this);
    dlg.exec();
}

void LauncherWidget::onShowHelp() {
    AppHelpDialog dlg(this);
    dlg.exec();
}

void LauncherWidget::onShowContact() {
    ContactDialog dlg(this);
    dlg.exec();
}

void LauncherWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    // Zajistí, že klávesové zkratky fungují hned po zobrazení launcheru
    // (i po návratu ze stránky nástroje).
    setFocus();
}

void LauncherWidget::keyPressEvent(QKeyEvent *event) {
    // Písmeno A → první karta, B → druhá atd.
    if (event->key() >= Qt::Key_A && event->key() <= Qt::Key_Z) {
        const size_t index = static_cast<size_t>(event->key() - Qt::Key_A);
        if (index < m_cards.size() && m_cards[index].available) {
            emit toolRequested(m_cards[index].id, m_cards[index].title);
            return;
        }
    }

    QWidget::keyPressEvent(event);
}

std::vector<LauncherWidget::CardDef> LauncherWidget::buildCards() {
    return {
        {"prozkoumat_video", "🔎", "Prozkoumat video",
         "Ověří, jestli je video vhodné pro CMS", true},
        {"porovnani", "🔍", "Porovnání videí",
         "Zjistí obsahové rozdíly mezi dvěma soubory", true},
        {"obrazek_na_video", "🖼️", "Obrázek na video",
         "Nastavitelná délka a otočení", true},
        {"prekodovani", "🎬", "Převod videa do H264/H265",
         "Kodek, rozlišení, fps a otočení podle potřeby", true},
        {"spojovani", "🔗", "Spojování videí",
         "Sloučí víc souborů do jednoho", true},
        {"videowall", "🧩", "Videowall 2×2",
         "Spojení videa pro videwall", true},
        {"zkraceni_prodlouzeni", "✂️", "Zkrácení a prodloužení videa",
         "Zkrátí (ořez/zrychlení), nebo prodlouží zpomalením", true},
        {"video_na_gif", "🎞️", "Video na GIF",
         "Převod do animovaného GIF", true},
        {"zmenseni_obrazku", "🖼️", "Zmenšení obrázků",
         "Hromadné zmenšení rozlišení", true},
        {"nahledy_videa", "📸", "Náhledy videa",
         "Vygeneruje náhledové obrázky", true},
        {"led_prstenec", "⭕", "LED prstenec",
         "Úprava pro kruhovou LED obrazovku + náhledy spoje", true},
        {"test_totem_31015", "📺", "Test spotu pro totem 31015",
         "Udělá náhledy grafiky pro kontrolu, co se bude na LCD zobrazovat.", true},
        {"led_velkoformat", "🖥️", "LED Shopfront 31051",
         "Vizualizace a tvorba obsahu pro LED Shopfront", true},
    };
}
