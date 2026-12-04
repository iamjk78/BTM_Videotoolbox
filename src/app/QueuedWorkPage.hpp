#pragma once

#include <QPushButton>
#include <QString>

// Rozhraní pro stránky nástrojů, které mají frontu nezpracovaných úkolů —
// MainWindow přes něj (dynamic_cast na aktuální stránku) zjistí, jestli je
// bezpečné odejít/zavřít appku bez ztráty rozpracované fronty, viz
// MainWindow::confirmDiscardQueue().
class QueuedWorkPage {
public:
    virtual ~QueuedWorkPage() = default;

    virtual bool hasUnfinishedQueue() const = 0;

    // Zahodí frontu (zavře i frontový dialog, pokud je otevřený) — volá se
    // až po odsouhlasení uživatelem v MainWindow::confirmDiscardQueue().
    virtual void clearQueue() = 0;
};

// Text a povolení tlačítka primární akce stránky s frontou — s neprázdnou
// frontou se přejmenuje na "Zpracovat úkoly ve frontě" a je vždy povolené
// (samostatné tlačítko "Zpracovat" appka nemá, primární akce ho nahrazuje),
// s prázdnou frontou má výchozí text nástroje a `readyWithoutQueue`.
// Jedno místo pro všech 7 stránek — texty i chování se mění tady, ne v
// sedmi kopiích (stránkám zbývá jen jejich onPrimaryAction s rozhodnutím,
// kterou akci spustit).
inline void updatePrimaryButtonForQueue(QPushButton *btn, bool queueNonEmpty,
                                        const QString &defaultText, bool readyWithoutQueue) {
    if (queueNonEmpty) {
        btn->setText(QStringLiteral("▶ Zpracovat úkoly ve frontě"));
        btn->setEnabled(true);
    } else {
        btn->setText(defaultText);
        btn->setEnabled(readyWithoutQueue);
    }
}
