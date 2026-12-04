#include "Application.hpp"
#include "MainWindow.hpp"
#include <QPalette>
#include <QColor>

Application::Application(int &argc, char **argv)
    : QApplication(argc, argv)
{
    setOrganizationName("BTM");
    setApplicationName("BTM Videotoolbox");
    setApplicationDisplayName("BTM Videotoolbox");
    // UpdateChecker s tímhle porovnává verzi nalezenou na síťové sdílené
    // složce (QVersionNumber::fromString).
    setApplicationVersion(QStringLiteral(APP_VERSION));

    // Appka nemá tmavý vzhled — barvy jsou natvrdo v setStyleSheet() napříč
    // desítkami souborů, spočítané pro světlé pozadí. Bez tohohle by
    // systémový tmavý režim přepnul barvu textu u prvků BEZ vlastního
    // stylu (jde přes tuhle paletu automaticky), ale ne ta natvrdo
    // nastavená světlá pozadí — výsledek je bílý text na bílém pozadí.
    // Vynucená světlá paleta appku sjednotí bez ohledu na systémové téma
    // (na macOS navíc NSRequiresAquaSystemAppearance v Info.plist.in,
    // to samé i pro titulkový pruh okna, který paletu nečte).
    QPalette lightPalette;
    lightPalette.setColor(QPalette::Window, QColor(240, 240, 240));
    lightPalette.setColor(QPalette::WindowText, Qt::black);
    lightPalette.setColor(QPalette::Base, Qt::white);
    lightPalette.setColor(QPalette::AlternateBase, QColor(245, 245, 245));
    lightPalette.setColor(QPalette::ToolTipBase, Qt::white);
    lightPalette.setColor(QPalette::ToolTipText, Qt::black);
    lightPalette.setColor(QPalette::Text, Qt::black);
    lightPalette.setColor(QPalette::Button, QColor(240, 240, 240));
    lightPalette.setColor(QPalette::ButtonText, Qt::black);
    lightPalette.setColor(QPalette::BrightText, Qt::red);
    lightPalette.setColor(QPalette::Link, QColor(0, 0, 255));
    lightPalette.setColor(QPalette::Highlight, QColor(76, 163, 224));
    lightPalette.setColor(QPalette::HighlightedText, Qt::black);
    lightPalette.setColor(QPalette::Disabled, QPalette::Text, QColor(160, 160, 160));
    lightPalette.setColor(QPalette::Disabled, QPalette::WindowText, QColor(160, 160, 160));
    lightPalette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(160, 160, 160));
    setPalette(lightPalette);

    m_mainWindow = std::make_unique<MainWindow>();
    m_mainWindow->show();
}

Application::~Application() = default;
