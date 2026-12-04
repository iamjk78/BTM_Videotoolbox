#pragma once

// RAII hlídač pro vlákna na pozadí, která volají FFmpeg s HW akcelerací
// (VideoToolbox na macOS interně používá Cocoa/CoreVideo API). Na macOS
// má jen hlavní vlákno appky automaticky založený autorelease pool (přes
// NSApplication) — libovolné jiné vlákno (QThread), které se dotkne
// Cocoa-adjacent API, ho potřebuje založit samo, jinak hrozí kolize s
// jinými Cocoa operacemi běžícími souběžně na hlavním vlákně (např.
// nespolehlivé zobrazení NSOpenPanel, pokud na pozadí zrovna běží
// VideoOpenWorker). Na ostatních platformách je to no-op.
//
// Volitelně zároveň sníží prioritu vlákna (Throttled/Background) — na
// macOS přes QoS třídu, takže systém práci (i vlákna kodéru, která ji
// dědí) přesune na úsporná jádra a procesor se tolik nezahřívá; na
// Windows přes prioritu vlákna; jinde se ignoruje. Platí do konce vlákna.
class PlatformThreadGuard {
public:
    enum class Priority { Normal, Throttled, Background };

    explicit PlatformThreadGuard(Priority priority = Priority::Normal);
    ~PlatformThreadGuard();

    PlatformThreadGuard(const PlatformThreadGuard &) = delete;
    PlatformThreadGuard &operator=(const PlatformThreadGuard &) = delete;

private:
    void *m_impl = nullptr;
};
