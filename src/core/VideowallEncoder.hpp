#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>

// Nastavení sestavení "Videowall 2×2" — 4 FullHD videa (nebo méně, prázdné
// pozice = černá) bez škálování naskládaná do jednoho 4K (3840×2160)
// výstupu, 30 fps napevno. Na rozdíl od VideoToH26xSettings/
// VideoMergeSettings žádné rozlišení/fps/otočení k výběru — 4K je přesně
// 2×2×FullHD, takže "skládání" je jen kopírování rovin, ne přeškálování.
struct VideowallSettings {
    bool useH265 = false;
    int bitrateBps = 10'000'000;  // výchozí 10 Mbit/s
};

// Sestaví 1–4 existující FullHD videa do jednoho 4K MP4 — každé zabírá
// přesně jednu čtvrtinu (0=levá horní, 1=pravá horní, 2=levá dolní,
// 3=pravá dolní), neobsazená pozice (prázdný string) zůstává černá.
// Vždy bez zvuku.
class VideowallEncoder {
public:
    using ProgressCallback = std::function<bool(int percent)>;
    using PauseCallback = std::function<void()>;

    // targetDurationMs — už VYŘEŠENÁ délka výstupu (nejkratší z obsazených
    // pozic, pokud volající/uživatel potvrdil zkrácení; jinak společná/
    // jediná délka) — to je uživatelské rozhodnutí udělané před voláním,
    // encoder ho jen použije, neřeší znovu, kterou délku zvolit.
    //
    // Prázdný string = úspěch, jinak popis chyby (i při zrušení pomocí
    // ProgressCallback — chybová zpráva je pak "Zrušeno uživatelem.").
    // Při chybě i při zrušení je již vytvořený (torzo) výstupní soubor
    // smazán.
    static std::string encode(const std::array<std::string, 4> &sourcePaths,
                              const VideowallSettings &settings,
                              int64_t targetDurationMs,
                              const std::string &outputPath,
                              ProgressCallback progress = nullptr,
                              PauseCallback waitIfPaused = nullptr);

    // Ověří vytvořený soubor (1 video stream, správný kodek, rozlišení
    // 3840×2160, délka odpovídající zdroji, žádné poškození/oříznutí).
    static std::string verify(const std::string &path,
                              const VideowallSettings &settings,
                              int64_t expectedDurationMs);
};
