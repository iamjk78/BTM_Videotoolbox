#pragma once

#include "FrameConverter.hpp"
#include <functional>
#include <string>

// Nastavení převodu jednoho statického obrázku na video (H.264 MP4) —
// stejná enkódovací "receptura" (kodek, bitrate, preset), jakou používá
// produkční Python pipeline (BTM_VideoRobot/Video_to_MP4.py).
struct ImageToVideoSettings {
    // 0 = beze změny rozlišení (Originální). Jinak už dopočítaný cílový
    // rozměr (fit-to-box podle zvoleného rozlišení, viz ImageToVideoPage) —
    // volající je zodpovědný za zaokrouhlení na sudé číslo.
    int targetWidth = 0;
    int targetHeight = 0;

    int durationSeconds = 10;
    int fps = 30;
    int bitrateBps = 6'000'000;

    // false = H.264 (libx264, výchozí), true = H.265/HEVC (libx265) —
    // menší soubor při zachování kvality, i pro digital signage.
    bool useH265 = false;
};

// Zakóduje jeden statický RGBA obraz jako H.264 MP4 video (obraz se
// opakuje po celou zadanou délku) — obdoba ThumbnailGenerator::encodeJpeg,
// jen s AVFormatContext muxingem do MP4 místo prostého JPEG bufferu.
class ImageToVideoEncoder {
public:
    // Vrací false = zrušit enkódování (volané po každém snímku).
    using ProgressCallback = std::function<bool(int percent)>;
    // Zavolané po každém snímku — má blokovat, dokud je aktivní pauza.
    using PauseCallback = std::function<void()>;

    // Prázdný string = úspěch, jinak popis chyby (i při zrušení pomocí
    // ProgressCallback — v tom případě je chybová zpráva "Zrušeno uživatelem.").
    // Při chybě i při zrušení je již vytvořený (torzo) výstupní soubor smazán.
    static std::string encode(const FrameConverter::RgbaImage &image,
                              const ImageToVideoSettings &settings,
                              const std::string &outputPath,
                              ProgressCallback progress = nullptr,
                              PauseCallback waitIfPaused = nullptr);

    // Ztrátový MEZIKROK pro dvouprůchodové H.264 (viz ImageToVideoWorker) —
    // stejný obrázek zopakovaný po celou délku, zakódovaný přes MPEG-2
    // (ne H.264/libx264 — to je záměr, viz komentář u volání níž). Výstup
    // je jen dočasný vstup pro 2. průchod (VideoToH26xEncoder), appka ho
    // uživateli nikdy neukáže.
    //
    // PROČ MPEG-2, NE H.264: ověřeno na reálném zařízení (Raspberry Pi/
    // omxplayer) — mezikrok stejným postupem, ale zakódovaný H.264
    // Baseline, dal finální video, které hrálo jen část délky; mezikrok
    // zakódovaný starším MPEG kodekem (nejdřív MPEG-4, teď MPEG-2 — viz
    // níž proč právě MPEG-2) dal video, které hrálo celých 10 s. Ztrátová
    // kvantizace dá dekódovaným opakovaným snímkům drobné, ale reálné
    // rozdíly po celé délce (bez nich H.264 zakóduje prázdné "skip"
    // snímky, na kterých se hardwarové dekodéry zasekávají) — stejný
    // mechanismus jako druhý průchod x264, ale jiný, staršího typu kodek
    // se ukázal spolehlivější jako ZDROJ té odlišnosti.
    //
    // MPEG-2 místo MPEG-4: při srovnatelné obrazové kvalitě dá měřitelně
    // víc reálně odlišných snímků (přes dvojnásobek), beze změny rychlosti
    // — obojí je vestavěný FFmpeg kodek, žádná nová závislost. H.265 i
    // modernější kodeky (VP8/VP9) byly zkoušené a zavrženy: čím
    // efektivnější/kvalitnější kodek, tím rychleji se ustálí na dokonalé
    // (a tedy identické) rekonstrukci opakovaného snímku — H.265 ve
    // vysoké kvalitě dal už od prvního snímku bitově identickou
    // rekonstrukci, VP8 dal sice dobrý poměr kvalita/odlišnost, ale
    // appka libvpx vůbec nemá slinkovaný (vyžadovalo by novou závislost
    // a přestavbu celého buildu) a navíc je asi 12× pomalejší.
    // false = MPEG-2 mezikrok tenhle rozměr neumí (strana dělitelná 4096 px
    // nebo větší než 16383 px); volající pak H.264 kóduje přímo přes encode(),
    // bez mezikroku. Takové rozlišení (4K+) stejně nehrají HW přehrávače typu
    // Raspberry Pi/omxplayer, kvůli kterým mezikrok existuje.
    static bool intermediateSupportsSize(const FrameConverter::RgbaImage &image,
                                         const ImageToVideoSettings &settings);

    static std::string encodeLossyIntermediate(const FrameConverter::RgbaImage &image,
                                               const ImageToVideoSettings &settings,
                                               const std::string &outputPath,
                                               ProgressCallback progress = nullptr,
                                               PauseCallback waitIfPaused = nullptr);

    // Ověří, že vytvořený soubor je čitelný, má přesně jeden video stream
    // se správným kodekem, odpovídající délku a projde beze čtecích chyb
    // celým streamem (detekce poškození/oříznutí). Prázdný string = OK.
    // Nepoužívá externí ffprobe binárku — jen nalinkovaný libavformat,
    // konzistentně se zbytkem encoderu.
    static std::string verify(const std::string &path, const ImageToVideoSettings &settings);
};
