#pragma once

#include "FrameConverter.hpp"
#include <cstdint>
#include <functional>
#include <string>

// Nastavení "Zkrácení a prodloužení videa" — na rozdíl od
// VideoToH26xSettings tu není otočení, změna rozlišení ani zvuk: výstup
// má vždy rozlišení zdroje a je vždy bez zvukové stopy (viz konzultace —
// zpomalení u prodloužení by beze změny rychlosti zvuku okamžitě
// rozjelo synchronizaci, appka nemá filtr na změnu tempa/výšky zvuku).
struct TrimExtendSettings {
    // Jak naložit se zdrojem DELŠÍM než targetDurationMs — u kratšího
    // zdroje se vždy rovnoměrně zpomalí (prodloužení), tahle volba se
    // uplatní jen ve směru zkrácení.
    enum class ShortenMode {
        Cut,      // ořízne konec, prvních targetDurationMs beze změny rychlosti
        SpeedUp,  // rovnoměrně zrychlí celý zdroj, aby se vešel do targetDurationMs
    };

    int64_t targetDurationMs = 10000;  // z roletky: 5/10/20/30 s, 1 min
    ShortenMode shortenMode = ShortenMode::Cut;
    int targetFps = 0;  // 0 = beze změny (zachovat zdrojový fps)
    bool useH265 = false;
    int bitrateBps = 6'000'000;
};

// Zkrátí video delší než settings.targetDurationMs (ořízne konec, nebo
// zrychlí — podle settings.shortenMode), nebo prodlouží video kratší než
// cílová délka (rovnoměrně zpomalí celý zdroj) — výstup má vždy přesně
// settings.targetDurationMs. Stejný current/lookahead nearest-frame vzor
// jako VideoToH26xEncoder, jen se čas zdroje počítá přes pevný poměr
// cíl/zdroj (viz encode()).
class TrimExtendEncoder {
public:
    using ProgressCallback = std::function<bool(int percent)>;
    using PauseCallback = std::function<void()>;

    static int resolveEffectiveFps(double sourceFps, int targetFps);

    // Prázdný string = úspěch, jinak popis chyby (i při zrušení pomocí
    // ProgressCallback — chybová zpráva je pak "Zrušeno uživatelem.").
    // Při chybě i při zrušení je již vytvořený (torzo) výstupní soubor smazán.
    static std::string encode(const std::string &sourcePath,
                              const TrimExtendSettings &settings,
                              const std::string &outputPath,
                              ProgressCallback progress = nullptr,
                              PauseCallback waitIfPaused = nullptr);

    // Ověří vytvořený soubor (1 video stream, správný kodek, délka přesně
    // settings.targetDurationMs, žádné poškození/oříznutí) — stejný
    // princip jako VideoToH26xEncoder::verify().
    static std::string verify(const std::string &path,
                              const TrimExtendSettings &settings,
                              int effectiveFps);
};
