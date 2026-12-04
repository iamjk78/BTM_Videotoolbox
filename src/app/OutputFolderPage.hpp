#pragma once

#include <QString>

// Rozhraní pro stránky nástrojů, které ukládají výstup do zvolené cílové
// složky — MainWindow přes něj (dynamic_cast na aktuální stránku, stejný
// vzor jako QueuedWorkPage/confirmDiscardQueue) zjistí aktuální cílovou
// složku pro tlačítko "Otevřít cílovou složku" v SystemUsageBar. Stránky
// bez výstupu (Prozkoumat video, Porovnání videí…) tohle rozhraní
// neimplementují — MainWindow pak tlačítko jen zašedí.
class OutputFolderPage {
public:
    virtual ~OutputFolderPage() = default;

    // Cesta odpovídající aktuálně vybrané položce v roletce cílové
    // složky stránky (i když appka zrovna nic negeneruje) — prázdný
    // řetězec, pokud roletka/výběr z nějakého důvodu chybí.
    virtual QString currentOutputDir() const = 0;
};
