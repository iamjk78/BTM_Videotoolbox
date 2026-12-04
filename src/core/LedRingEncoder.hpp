#pragma once

#include <cstdint>
#include <functional>
#include <string>

// Které z výstupů dlaždice "LED prstenec" se má vyrobit. Zdrojové video je
// vždy FullHD, kde obsah tvoří ČTYŘI segmenty 720×240 v levé horní části
// snímku (segment 1 = (0,0), 2 = (720,0), 3 = (0,240), 4 = (720,240)) —
// rozvinutý plášť kruhové LED obrazovky zabalený do běžného FullHD
// kontejneru, který umí přehrát libovolný přehrávač.
enum class LedRingOutput {
    // Soubor, který se reálně přehrává na LED prstenci: segmenty přeskládané
    // o jednu pozici (2→vlevo nahoru, 3→vpravo nahoru, 4→vlevo dolů,
    // 1→vpravo dolů) na černém FullHD plátně.
    Final,
    // Kontrolní náhled celého rozvinutého prstence — segmenty 2,3,4,1 vedle
    // sebe (2880×240), zmenšené na šířku 1920.
    RingPreview,
    // Kontrola spoje: segment 4 (konec) vlevo, segment 1 (začátek) vpravo,
    // 1440×240 bez zmenšení — nejdetailnější pohled na to, jak na sebe
    // konec a začátek navazují.
    SeamDetail,
    // Kontrola spoje ve smyčce: 4,1,2,3,4,1 se žlutými oddělovači na obou
    // místech, kde se prstenec "uzavírá" (4340×240 → šířka 1920).
    SeamLoop,
};

struct LedRingSettings {
    LedRingOutput output = LedRingOutput::Final;
    bool useH265 = false;
    int bitrateBps = 6'000'000;

    // Pořadí segmentů v RingPreview — true = přirozené 1,2,3,4 (režim
    // "Zkontrolovat grafiku", čistá kontrola zdroje), false = posunuté
    // 2,3,4,1 (režim "Upravit grafiku", jak to appka dělala od začátku).
    // Netýká se Final (existuje jen v Upravit grafiku, tam se negeneruje)
    // ani SeamDetail/SeamLoop — hranice segment4∣segment1 je fyzická
    // vlastnost obsahu (kde se prsten uzavírá), nezávislá na tomhle
    // přepínači.
    bool naturalSegmentOrder = false;
};

// Sestaví jeden z výstupů LED prstence z FullHD zdrojového videa.
//
// Na rozdíl od Python nástroje, ze kterého tahle dlaždice vychází, se tu
// nespouští ffmpeg jako externí proces s filter_complex — appka nikde
// nezávisí na ffmpeg binárce (Windows instalátor ji nedistribuuje).
// Skládání je proto přímé kopírování YUV rovin (VideoEncoderCommon::
// blitYuv420pRegion), tedy i bez jakékoli ztráty kvality přeškálováním
// u výstupů, které se nezmenšují.
//
// Zvuk se nikdy nezapisuje (LED prstenec ho nepřehrává), fps se zachovává
// ze zdroje.
class LedRingEncoder {
public:
    // Vrací false = zrušit enkódování (volané po každém výstupním snímku).
    using ProgressCallback = std::function<bool(int percent)>;
    // Zavolané po každém výstupním snímku — má blokovat, dokud je aktivní pauza.
    using PauseCallback = std::function<void()>;

    // Rozměr výsledného souboru pro daný výstup — potřebuje ho i app vrstva
    // (živý popisek v UI), proto veřejné.
    static void canvasSizeFor(LedRingOutput output, int &width, int &height);

    // Přípona názvu odlišující jednotlivé výstupy ("" pro Final, který si
    // drží holý název zadaný uživatelem — je to ten soubor, co se opravdu
    // přehrává, náhledy jsou k němu doplňkem).
    static std::string fileNameSuffixFor(LedRingOutput output);

    // Prázdný string = úspěch, jinak popis chyby (i při zrušení pomocí
    // ProgressCallback — chybová zpráva je pak "Zrušeno uživatelem.").
    // Při chybě i při zrušení je již vytvořený (torzo) výstupní soubor smazán.
    static std::string encode(const std::string &sourcePath,
                              const LedRingSettings &settings,
                              const std::string &outputPath,
                              ProgressCallback progress = nullptr,
                              PauseCallback waitIfPaused = nullptr);

    // Ověří vytvořený soubor (1 video stream, správný kodek, rozměry podle
    // `output`, délka a počet snímků odpovídající zdroji).
    static std::string verify(const std::string &path,
                              const LedRingSettings &settings,
                              int64_t expectedDurationMs,
                              int effectiveFps);
};
