#pragma once

#include "FrameConverter.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct AVFrame;

// Poskytovatel snímků místo souboru: vrací hotový snímek 3840×2160 (YUV420P) pro
// libovolný čas — např. složený ze scénáře (viz ScenarioFrameProvider), aby
// šlo vizualizaci vyrobit přímo ze scénářů bez mezivideí.
class LedShopfrontFrameProvider {
public:
    virtual ~LedShopfrontFrameProvider() = default;
    virtual int64_t durationMs() const = 0;
    // Snímek platí do dalšího volání; false = chyba (popis v `error`).
    virtual bool frameAt(double timeMs, const AVFrame *&frame, std::string &error) = 0;
};

// Jeden ze tří zdrojů vizualizace LED Shopfront 31051 (3840×2160 px):
// video (videoPath) nebo statický obrázek (image). Nevyplněný zdroj
// (prázdná cesta i obrázek) se ve výsledku zobrazí jako černá plocha.
struct LedShopfrontSource {
    std::string videoPath;
    FrameConverter::RgbaImage image;
    std::shared_ptr<LedShopfrontFrameProvider> provider;

    bool isVideo() const { return !videoPath.empty(); }
    bool isImage() const { return image.isValid(); }
    bool isProvider() const { return provider != nullptr; }
    bool isEmpty() const { return !isVideo() && !isImage() && !isProvider(); }
};

// Jeden výstupní soubor vizualizace: celé plátno 6864×1872 px (scaled ==
// false), nebo plátno zmenšené na settings.outputWidth px na šířku.
struct LedShopfrontOutput {
    std::string path;
    bool scaled = true;
};

// Pořadí zdrojů v poli: Levá – HDMI1, Pravá – HDMI2, Center – HDMI3.
enum LedShopfrontInput { kLeftInput = 0, kRightInput = 1, kCenterInput = 2 };
using LedShopfrontSources = std::array<LedShopfrontSource, 3>;

struct LedShopfrontSettings {
    // Šířka zmenšené vizualizace; výška se dopočítá z poměru plátna.
    int outputWidth = 1080;
    bool useH265 = false;
    // Délka, když jsou všechny zdroje obrázky (jinak se řídí videi).
    int imageDurationSeconds = 10;
    int bitrateBps = 10'000'000;
    // Omezení vláken kodéru kvůli zátěži procesoru; 0 = všechna jádra.
    int encoderThreads = 0;
};

// Vizualizace obsahu na LED obrazovce kolem vstupu do prodejny: složí
// plátno 6864×1872 px (levá část | střední pruh | pravá část) a zmenší ho.
//
// Nahrazuje původní Python skript (OpenCV po pixelech + JPEG na disku):
// masky oblouků se spočítají jednou s vyhlazením okrajů a skládání jde
// přímo po YUV rovinách, jako u LED prstence. Oblouky otvoru vstupu
// jsou kruhové o poloměru 175 px a na hrany otvoru plynule navazují (tečna vodorovně nahoře a svisle po straně).
//
// Délka: samé obrázky → imageDurationSeconds; jinak nejdelší z videí
// (kratší video zůstane na posledním snímku, obrázek je statický).
class LedShopfrontEncoder {
public:
    using ProgressCallback = std::function<bool(int percent)>;
    using PauseCallback = std::function<void()>;

    // Přesné rozlišení zdroje, které karta přijímá.
    static constexpr int kSourceWidth = 3840;
    static constexpr int kSourceHeight = 2160;

    // Rozměry výstupu (výška se u zmenšeného dopočítá a zaokrouhlí na sudé).
    static void outputSizeFor(const LedShopfrontSettings &settings, bool scaled,
                              int &width, int &height);

    // Zdroje se dekódují a skládají jednou, výstupů může být víc (plné
    // plátno i zmenšené najednou). Prázdný string = úspěch, jinak popis
    // chyby (i při zrušení pomocí ProgressCallback — "Zrušeno uživatelem.").
    // Při chybě jsou torza výstupních souborů smazaná.
    static std::string encode(const LedShopfrontSources &sources,
                              const LedShopfrontSettings &settings,
                              const std::vector<LedShopfrontOutput> &outputs,
                              ProgressCallback progress = nullptr,
                              PauseCallback waitIfPaused = nullptr);

    // Ověří vytvořený soubor — jeden H.264 stream, rozměry a počet snímků
    // podle zdrojů. `durationMs`/`fps` vrací encode() přes planFor().
    struct Plan {
        int fps = 30;
        int64_t durationMs = 0;
        int64_t frames = 0;
    };
    // Spočítá fps a délku výstupu ze zdrojů; chyba (nečitelné/špatné
    // rozlišení video, žádný zdroj) = neprázdný `error`.
    static Plan planFor(const LedShopfrontSources &sources,
                        const LedShopfrontSettings &settings, std::string &error);
    static std::string verify(const LedShopfrontOutput &output, const LedShopfrontSettings &settings,
                              const Plan &plan);
};
