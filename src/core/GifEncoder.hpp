#pragma once

#include <cstdint>
#include <functional>
#include <string>

// Nastavení převodu videa na animovaný GIF — stejné technické parametry
// jako referenční skript MP4_to_gif.py (BTM_VideoRobot): fps a šířka
// nastavitelné (výchozí hodnoty odpovídají skriptu), výška se dopočítá se
// zachováním poměru stran. Vždy bez zvuku (GIF žádný nemá).
struct GifSettings {
    int fps = 10;    // z roletky: 5/10/15/20
    int width = 300;  // z roletky: 200/300/480/640 px (nebo šířka rámečku u "Vlastní zadání")
    // > 0 = "Vlastní zadání": width × maxHeight je rámeček, do kterého se GIF vejde se
    // zachováním poměru stran (jeden z rozměrů pak může být menší než zadaný).
    int maxHeight = 0;
    int rotationDegrees = 0;  // 0/90/-90/180 — otočení VÝSTUPU
};

// Zakóduje existující video jako animovaný GIF — dekóduje zdroj snímek po
// snímku (FrameDecoder), převzorkuje na cílový fps (nearest-frame, stejný
// vzor jako VideoToH26xEncoder) a přeškáluje na cílovou šířku do fixního
// 8bit RGB formátu (FrameConverter::scaleToRgb8Into — jednoduchá kvalita
// bez palettegen/paletteuse dvouprůchodové optimalizace, stejně jako
// skript). Kóduje se přes nativní FFmpeg GIF encoder (AV_CODEC_ID_GIF,
// gifflags=+transdiff — 1:1 replika `-gifflags transdiff` ze skriptu) do
// GIF kontejneru (nekonečná smyčka, výchozí chování).
class GifEncoder {
public:
    using ProgressCallback = std::function<bool(int percent)>;
    using PauseCallback = std::function<void()>;

    // Cílové rozměry GIFu ze zdrojových (PŘED otočením) — šířka je ze
    // settings, výška se dopočítá se zachováním poměru stran; ±90°
    // otočení prohodí W/H zdroje ještě před tímhle výpočtem. Sdílené mezi
    // encoderem a app vrstvou (živý odhad/ověření výstupu), ať vzorec
    // neexistuje ve dvou kopiích, které se můžou rozejít.
    static void computeTargetSize(int sourceWidth, int sourceHeight,
                                  const GifSettings &settings,
                                  int &outWidth, int &outHeight);

    // Prázdný string = úspěch, jinak popis chyby (i při zrušení pomocí
    // ProgressCallback — chybová zpráva je pak "Zrušeno uživatelem.").
    // Při chybě i při zrušení je již vytvořený (torzo) výstupní soubor smazán.
    static std::string encode(const std::string &sourcePath,
                              const GifSettings &settings,
                              const std::string &outputPath,
                              ProgressCallback progress = nullptr,
                              PauseCallback waitIfPaused = nullptr);

    // Ověří vytvořený soubor (přesný počet snímků odpovídající fps × délka
    // zdroje, žádná tolerance — viz VideoToH26xEncoder::verify() jako
    // vzor; a rozměry: očekávaná šířka přesně, výška v rámci ±1 px kvůli
    // zaokrouhlení poměru stran; obojí z computeTargetSize()).
    static std::string verify(const std::string &path,
                              const GifSettings &settings,
                              int64_t expectedDurationMs,
                              int expectedWidth,
                              int expectedHeight);
};
