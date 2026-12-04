#pragma once

#include <QFrame>
#include <QHBoxLayout>
#include <QString>

// Jediný zdroj stylů a stavebních prvků toolbaru dlaždic (viz CLAUDE.md
// "Design toolbaru"). Dřív měla každá stránka vlastní doslovnou kopii všech
// stylesheetů (9× ~50 řádků) — kopie byly bajtově shodné, ale každá změna
// vzhledu se musela dělat devětkrát a nová dlaždice vznikala kopírováním.
// Stránky dělají `using namespace ToolbarStyle;` v createLayout(), takže
// odkazy na `baseBtnStyle` apod. zůstávají beze změny.
namespace ToolbarStyle {

inline const QString baseBtnStyle =
    "QPushButton {"
    "  font-size: 12px; font-weight: 500; padding: 6px 12px;"
    "  border: 1px solid transparent; border-radius: 6px;"
    "  background: transparent; color: #2b2f36;"
    "}"
    "QPushButton:hover { background: #ffffff; border-color: #d7d9dd; }"
    "QPushButton:disabled { color: #a8a8a8; }";

// Všechna tlačítka uvnitř ostrůvků — dnes shodné s baseBtnStyle, vlastní
// jméno drží roli (viz tabulka stylů v CLAUDE.md).
inline const QString groupBtnStyle = baseBtnStyle;

// Jediná hlavní akce stránky (modré tlačítko).
inline const QString primaryBtnStyle =
    "QPushButton {"
    "  font-size: 12px; font-weight: 600; padding: 6px 14px;"
    "  border: 1px solid #3f7fc4; border-radius: 6px;"
    "  background: #3f7fc4; color: white;"
    "}"
    "QPushButton:hover { background: #326aa8; border-color: #326aa8; }"
    "QPushButton:disabled { background: #a8c5e3; border-color: #a8c5e3; color: #eef4fb; }";

// Rámeček ostrůvku (QFrame#toolbarGroup).
inline const QString groupFrameStyle =
    "QFrame#toolbarGroup {"
    "  background: #f6f7f9; border: 1px solid #d7d9dd; border-radius: 9px;"
    "}";

// Žlutá pilulka ostrůvku "← Zpět".
inline const QString backGroupFrameStyle =
    "QFrame#toolbarGroup {"
    "  background: #f6c343; border: 1px solid #e0b400; border-radius: 9px;"
    "}";

// Modrá pilulka ostrůvku primární akce.
inline const QString primaryGroupFrameStyle =
    "QFrame#toolbarGroup {"
    "  background: #3f7fc4; border: 1px solid #3f7fc4; border-radius: 9px;"
    "}";

// "⏹ Zastavit" (červený hover).
inline const QString stopBtnStyle = baseBtnStyle +
    "QPushButton:hover { background: #fbe9e7; border-color: #c0392b; color: #c0392b; }";

// Užší varianta pro Přehrát/Zastavit a tlačítka fronty — s plným paddingem
// (6px 12px) se toolbar nevešel do pevné šířky okna a "❓ Nápověda" na
// pravém okraji byla oříznutá. Menší padding, stejný vzhled jinak.
inline const QString compactBtnStyle =
    "QPushButton {"
    "  font-size: 12px; font-weight: 500; padding: 6px 8px;"
    "  border: 1px solid transparent; border-radius: 6px;"
    "  background: transparent; color: #2b2f36;"
    "}"
    "QPushButton:hover { background: #ffffff; border-color: #d7d9dd; }"
    "QPushButton:disabled { color: #a8a8a8; }";

inline const QString compactStopBtnStyle = compactBtnStyle +
    "QPushButton:hover { background: #fbe9e7; border-color: #c0392b; color: #c0392b; }";

// "← Zpět" (žluté).
inline const QString backBtnStyle =
    "QPushButton {"
    "  font-size: 12px; font-weight: 700; padding: 6px 12px;"
    "  border: 1px solid #e0b400; border-radius: 6px;"
    "  background: #f6c343; color: #4a3800;"
    "}"
    "QPushButton:hover { background: #f0b62e; border-color: #cc9c00; }";

// Ostrůvek toolbaru: QFrame#toolbarGroup s daným rámečkovým stylem a
// QHBoxLayout s okraji 3/3/3/3 a mezerou 2 (závazný vzor z CLAUDE.md).
// Tlačítka do něj volající přidává přes islandLayout(frame)->addWidget().
inline QFrame *makeIsland(QWidget *parent, const QString &frameStyle = groupFrameStyle) {
    auto *frame = new QFrame(parent);
    frame->setObjectName("toolbarGroup");
    frame->setStyleSheet(frameStyle);
    auto *layout = new QHBoxLayout(frame);
    layout->setContentsMargins(3, 3, 3, 3);
    layout->setSpacing(2);
    return frame;
}

inline QHBoxLayout *islandLayout(QFrame *island) {
    return static_cast<QHBoxLayout *>(island->layout());
}

}  // namespace ToolbarStyle
