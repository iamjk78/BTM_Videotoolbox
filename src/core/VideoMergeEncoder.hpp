#pragma once

#include "FrameConverter.hpp"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// Nastavení spojení 2+ existujících videí do jednoho MP4 (jiný
// kodek/rozlišení/fps/otočení, volitelně bez zvukové stopy) — na rozdíl od
// VideoToH26xSettings tady jde o N zdrojů řazených za sebe do jednoho
// souvislého výstupu, ne o převod jednoho videa.
struct VideoMergeSettings {
    int targetWidth = 0;      // 0 = beze změny (rozměr prvního/referenčního videa)
    int targetHeight = 0;
    int targetFps = 0;        // 0 = fps prvního/referenčního videa
    int rotationDegrees = 0;  // 0/90/-90/180 — otočení VÝSTUPU, stejné pro všechny klipy
    bool useH265 = false;
    int bitrateBps = 6'000'000;

    // true = zachovat zvuk — NENÍ ZATÍM IMPLEMENTOVÁNO (viz plán, Fáze F).
    // encode() s touto hodnotou rovnou vrátí chybu, ať appka nikdy tiše
    // nevytvoří video bez zvuku, i když ho uživatel výslovně chtěl.
    bool keepAudio = false;
};

// Spojí 2 a víc existujících videí do jednoho H.264/H.265 MP4 — dekóduje
// zdroje v zadaném pořadí (FrameDecoder), volitelně otočí/přeškáluje/
// převzorkuje na jiný fps a zapíše přes sdílené MP4/H26x helpery
// (VideoEncoderCommon), stejné jako VideoToH26xEncoder. Výstupní PTS roste
// průběžně napříč celým spojením — výsledek je jedno souvislé video, ne N
// zřetězených klipů se skoky v čase.
class VideoMergeEncoder {
public:
    // Vrací false = zrušit spojování (volané po každém výstupním snímku).
    using ProgressCallback = std::function<bool(int percent)>;
    // Zavolané po každém výstupním snímku — má blokovat, dokud je aktivní pauza.
    using PauseCallback = std::function<void()>;

    // Prázdný string = úspěch, jinak popis chyby (i při zrušení pomocí
    // ProgressCallback — chybová zpráva je pak "Zrušeno uživatelem.").
    // Při chybě i při zrušení je již vytvořený (torzo) výstupní soubor
    // smazán. Vyžaduje aspoň 2 zdroje a shodné rozlišení napříč všemi
    // (UI tomu má zabránit dřív, encoder to i tak ověří — defense in depth).
    static std::string encode(const std::vector<std::string> &sourcePaths,
                              const VideoMergeSettings &settings,
                              const std::string &outputPath,
                              ProgressCallback progress = nullptr,
                              PauseCallback waitIfPaused = nullptr);

    // Ověří vytvořený soubor (1 video stream, správný kodek, délka i počet
    // snímků naprosto přesně odpovídající součtu zdrojů, žádné poškození/
    // oříznutí). Očekávaný počet snímků se počítá stejným součtem po
    // zdrojích jako v encode() (ne z jedné souhrnné délky) — jinak by
    // zaokrouhlení po jednotlivých segmentech mohlo neshodovat se
    // souhrnným vzorcem a vynucovalo si toleranci.
    static std::string verify(const std::string &path,
                              const VideoMergeSettings &settings,
                              const std::vector<std::string> &sourcePaths,
                              int effectiveFps);
};
