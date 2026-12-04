#pragma once

#include <cstdint>

// Změří celosystémové vytížení CPU (%) a spotřebu RAM vlastního procesu
// appky (bajty). Platformně specifické (macOS Mach API / Windows API),
// bez závislosti na Qt — stejná konvence jako zbytek src/core.
//
// Vytížení CPU se počítá z rozdílu dvou vzorků, takže si měřič musí
// pamatovat ten předchozí. Dřív ležel ve funkčních statikách — skrytý
// globální stav, který se nedal resetovat ani bezpečně použít z víc míst
// najednou (dva měřiče by si navzájem přepisovaly předchozí vzorek).
// Nově si stav drží instance; kdo měří, ať si drží vlastní.
class SystemUsageMonitor {
public:
    SystemUsageMonitor() = default;

    // Vrací 0–100, nebo -1.0 při chybě měření. První volání na dané
    // instanci vždy vrátí 0.0 (není s čím srovnat předchozí vzorek).
    double sampleCpuPercent();

    // Rezidentní paměť (RSS) vlastního procesu appky v bajtech. Nezávisí
    // na předchozím vzorku, proto zůstává statická.
    static uint64_t sampleProcessResidentBytes();

    // Odhad volné (reálně použitelné) paměti CELÉHO SYSTÉMU v bajtech —
    // ne jen vlastního procesu. Pro preflight kontrolu před pamětově
    // náročnými operacemi (např. 4K enkódování Videowallu). Vrací 0, když
    // se nepodaří zjistit (platforma to nepodporuje) — volající to musí
    // brát jako "nevíme", ne jako "nula volné paměti".
    static uint64_t sampleAvailableSystemMemoryBytes();

private:
    // Předchozí vzorek kumulativních časů CPU. Konkrétní význam je
    // platformní (Mach cpu_ticks / Windows FILETIME), proto jen surová
    // pole — hlavička tak nemusí tahat <mach/mach.h> ani <windows.h>.
    bool m_havePrevious = false;
    uint64_t m_prevIdle = 0;
    uint64_t m_prevBusy = 0;
};
