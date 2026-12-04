#pragma once

#include "FrameConverter.hpp"
#include "LedShopfrontEncoder.hpp"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Jeden soubor ve scénáři (Pozadí nebo Spot) pro sestavení komplexního videa.
struct ComplexItem {
    std::string path;
    bool isVideo = false;       // false = statický obrázek
    int width = 0;
    int height = 0;
    int64_t durationMs = 0;     // použitá délka (po případném zkrácení na 10 s)
};

// Blok scénáře: Pozadí a k němu Spoty, které se na něm přehrávají postupně.
struct ComplexBlock {
    ComplexItem background;
    std::vector<ComplexItem> spots;
};

// Obdélník ve snímku 3840×2160, kam se vkládá Spot (x, y sudé).
struct ComplexSpotRect {
    bool enabled = false;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

struct ComplexSettings {
    bool useH265 = false;
    int bitrateBps = 20'000'000;
    // 0 = bez zvuku, 1 = zvuk Pozadí, 2 = zvuk Spotů.
    int audioMode = 0;
    int encoderThreads = 0;  // 0 = všechna jádra
    ComplexSpotRect spotRect;
    // Načtení statického obrázku (PNG/JPEG…) do RGBA — dodává aplikace (Qt);
    // sestava FFmpeg nemá dekodér PNG, takže obrázky nejdou přes FFmpeg.
    std::function<bool(const std::string &path, FrameConverter::RgbaImage &image)> loadStill;
};

struct AVFrame;

// Skládá snímky jedné části LED obrazovky ze scénáře: pro libovolný čas vrátí
// celý snímek 3840×2160 (YUV420P) — Pozadí aktuálního bloku s Spotem na pevné
// pozici (Spot 1920×1080 otočený o 90° po směru hodinových ručiček). Po konci
// scénáře zůstane poslední snímek. Slouží kódování komplexního videa i
// náhledové vizualizaci.
class ScenarioRenderer {
public:
    ScenarioRenderer(std::vector<ComplexBlock> blocks, ComplexSettings settings);
    ~ScenarioRenderer();

    int64_t totalMs() const;

    // Snímek platí do dalšího volání. false = chyba (popis v `error`).
    bool frameAt(double timeMs, const AVFrame *&frame, std::string &error);

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

// Sestaví jedno "komplexní" video jedné části LED obrazovky (Levá/Pravá/
// Center): bloky za sebou, v každém Pozadí po celou jeho délku a přes něj
// postupně Spoty na pevné pozici a velikosti (Spot 1920×1080 se předtím
// otočí o 90° po směru hodinových ručiček). Výstup je vždy 3840×2160, 30 fps,
// kódovaný podle ComplexSettings (CRF 18, preset veryslow); zdroje se
// nepřekrývají mimo obdélník Spotu a obraz mimo něj zůstává beze změny.
class ComplexVideoEncoder {
public:
    static constexpr int kWidth = 3840;
    static constexpr int kHeight = 2160;
    static constexpr int kFps = 30;

    using ProgressCallback = std::function<bool(int percent)>;
    using PauseCallback = std::function<void()>;

    static int64_t totalDurationMs(const std::vector<ComplexBlock> &blocks);

    // Prázdný string = úspěch, jinak popis chyby (i při zrušení — "Zrušeno
    // uživatelem."). Při chybě je torzo výstupního souboru smazané.
    static std::string encode(const std::vector<ComplexBlock> &blocks, const ComplexSettings &settings,
                              const std::string &outputPath, ProgressCallback progress = nullptr,
                              PauseCallback waitIfPaused = nullptr);

    static std::string verify(const std::string &path, const std::vector<ComplexBlock> &blocks,
                              const ComplexSettings &settings);
};

// Adaptér pro vizualizaci LED Shopfront: zdroj snímků ze scénáře.
class ScenarioFrameProvider : public LedShopfrontFrameProvider {
public:
    ScenarioFrameProvider(std::vector<ComplexBlock> blocks, ComplexSettings settings)
        : m_renderer(std::move(blocks), std::move(settings)) {}

    int64_t durationMs() const override { return m_renderer.totalMs(); }
    bool frameAt(double timeMs, const AVFrame *&frame, std::string &error) override {
        return m_renderer.frameAt(timeMs, frame, error);
    }

private:
    ScenarioRenderer m_renderer;
};
