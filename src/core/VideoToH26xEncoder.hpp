#pragma once

#include "FrameConverter.hpp"
#include <cstdint>
#include <functional>
#include <string>

// Nastavení převodu existujícího videa na jiný kodek/rozlišení/fps/otočení
// (bez zvukové stopy) — na rozdíl od ImageToVideoSettings tady jde o
// skutečné sekvenční čtení zdrojových snímků, ne opakování jednoho obrázku.
struct VideoToH26xSettings {
    int targetWidth = 0;      // 0 = beze změny (po zohlednění otočení)
    int targetHeight = 0;
    int targetFps = 0;        // 0 = beze změny (zachovat zdrojový fps)
    int rotationDegrees = 0;  // 0/90/-90/180 — otočení VÝSTUPU
    bool useH265 = false;
    int bitrateBps = 6'000'000;

    // true = finální H.264 enkódování poběží jako 2-pass ABR (stejné VBV i
    // omezení B-snímků jako dnešní CRF, jen jiné rate control) místo CRF —
    // používá VÝHRADNĚ 2. průchod Obrázku na video (ImageToVideoWorker), kde
    // opakovaný/téměř opakovaný obsah s CRF na Raspberry Pi/omxplayer hrál
    // jen z části (ukončil se o pár sekund dřív). Ověřeno kontrolovaným
    // testem na reálném zařízení — 160/160 celých přehrání při 6 Mb/s ABR
    // proti nespolehlivému CRF. Ostatní nástroje (Převod videa do H264/H265)
    // zůstávají na CRF beze změny.
    bool twoPassAbr = false;

    // Cílová délka výstupu. 0 = původní délka zdroje. Jinak má výstup
    // přesně targetDurationMs: buď se konec zdroje usekne (kratší zdroj se
    // beze změny rychlosti prostě nevyplní), nebo — stretchToTarget — se
    // celý zdroj zrychlí/zpomalí, aby se do cílové délky vešel.
    int targetDurationMs = 0;
    bool stretchToTarget = false;

    // true = zachovat původní zvukovou stopu (stream copy, beze změny
    // kvality/kodeku) — false (výchozí) = výstup bude bez zvuku, stejně
    // jako u ostatních nástrojů appky (viz "Zvuk" nastavení ve stránce).
    // Nelze zkombinovat s targetDurationMs — zvuk se kopíruje celý, takže by
    // po useknutí/zrychlení nesouhlasil s obrazem; encoder ho v tom případě
    // vynechá.
    bool keepAudio = false;
};

// Zakóduje existující video jako nové H.264/H.265 MP4 (bez audia) —
// dekóduje zdroj snímek po snímku (FrameDecoder), volitelně otočí/přeškáluje/
// převzorkuje na jiný fps a zapíše přes sdílené MP4/H26x helpery
// (VideoEncoderCommon), stejné jako používá ImageToVideoEncoder.
class VideoToH26xEncoder {
public:
    // Vrací false = zrušit enkódování (volané po každém výstupním snímku).
    using ProgressCallback = std::function<bool(int percent)>;
    // Zavolané po každém výstupním snímku — má blokovat, dokud je aktivní pauza.
    using PauseCallback = std::function<void()>;

    // Délka výstupu v ms, kterou encode() vyrobí a verify() očekává — původní
    // délka zdroje, nebo (podle settings.targetDurationMs) cílová délka;
    // useknutí kratšího zdroje ho nikdy neprodlouží.
    static int64_t outputDurationMs(const VideoToH26xSettings &settings, int64_t sourceDurationMs);

    // Skutečný výstupní fps, který encode()/verify() použijí — přeposílá
    // na VideoEncoderCommon::resolveEffectiveFps() (sdílené i s
    // VideoMergeEncoder), ponecháno tady kvůli existujícím volajícím
    // (VideoToH26xPage).
    static int resolveEffectiveFps(double sourceFps, int targetFps);

    // Prázdný string = úspěch, jinak popis chyby (i při zrušení pomocí
    // ProgressCallback — chybová zpráva je pak "Zrušeno uživatelem.").
    // Při chybě i při zrušení je již vytvořený (torzo) výstupní soubor smazán.
    static std::string encode(const std::string &sourcePath,
                              const VideoToH26xSettings &settings,
                              const std::string &outputPath,
                              ProgressCallback progress = nullptr,
                              PauseCallback waitIfPaused = nullptr);

    // Ověří vytvořený soubor (1 video stream, správný kodek, délka
    // odpovídající zdroji, žádné poškození/oříznutí) — stejný princip jako
    // ImageToVideoEncoder::verify(), jen očekávaná délka/fps se odvozují od
    // zdrojového videa, ne od pevně zadané délky statického obrázku.
    static std::string verify(const std::string &path,
                              const VideoToH26xSettings &settings,
                              int64_t expectedDurationMs,
                              int effectiveFps);
};
