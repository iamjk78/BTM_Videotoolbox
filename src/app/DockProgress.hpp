#pragma once

class QWidget;

// Zobrazí/skryje procento postupu přímo v ikoně appky (Dock na macOS,
// taskbar na Windows) — ať uživatel vidí postup i po přepnutí na jinou
// appku (#29).
class DockProgress {
public:
    // Zaregistruje hlavní okno appky — Windows implementace
    // (ITaskbarList3::SetProgressValue) potřebuje jeho HWND, macOS ne
    // (NSApp dockTile je globální, bez vazby na konkrétní okno). Volat
    // jednou při startu appky (MainWindow), předtím je setPercent() na
    // Windows no-op.
    static void init(QWidget *mainWindow);

    // percent 0–100 zobrazí, záporná hodnota (< 0) badge/progress skryje.
    static void setPercent(int percent);
};
