#include "ComparisonEngine.hpp"
#include "FFmpegWrapper.hpp"
#include "FrameDecoder.hpp"
#include "FrameConverter.hpp"
#include "FrameComparator.hpp"
#include "ThumbnailGenerator.hpp"
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <deque>
#include <future>
#include <memory>
#include <thread>

extern "C" {
#include <libavutil/frame.h>
}

namespace {

// Sekvenční vzorkovač: dekóduje video od začátku a na vyžádání vrací frame
// zarovnaný na zadaný čas. Cílové časy MUSÍ jít vzestupně — dekóduje se jen
// dopředu (žádný seek), takže každé video projde právě jednou.
struct SequentialSampler {
    FFmpegWrapper ffmpeg;
    std::unique_ptr<FrameDecoder> decoder;
    FrameConverter converter;
    VideoMetadata meta;

    AVFrame *current = nullptr;   // poslední dekódovaný frame
    AVFrame *scratch = nullptr;   // dočasný pro dekódování
    int64_t currentPtsMs = -1;
    bool haveFrame = false;
    bool eof = false;

    ~SequentialSampler() {
        if (current) av_frame_free(&current);
        if (scratch) av_frame_free(&scratch);
    }

    bool open(const std::string &path) {
        try {
            ffmpeg.openFile(path);
            meta = ffmpeg.getMetadata();
            decoder = std::make_unique<FrameDecoder>(ffmpeg);
            decoder->init();
            current = av_frame_alloc();
            scratch = av_frame_alloc();
            return current && scratch;
        } catch (const std::exception &) {
            return false;
        }
    }

    // Dekóduje dopředu na frame, jehož pts >= targetMs, a zapíše ho do
    // `out` (pokud video skončí dřív, zůstane poslední frame). Zápis do
    // předaného bufferu, ne návrat hodnotou — buffer se tak dá recyklovat
    // mezi vzorky; alokace ~8 MB pole na každý vzorek je totiž řádově
    // dražší než samotné dekódování (viz FrameConverter::toRgbaInto).
    // Vrací false, když se nepodařilo dekódovat vůbec nic.
    bool sampleInto(int64_t targetMs, FrameConverter::RgbaImage &out) {
        while (!haveFrame || currentPtsMs < targetMs) {
            if (eof) break;
            if (decoder->decodeNextFrame(scratch)) {
                std::swap(current, scratch);
                av_frame_unref(scratch);
                int64_t ptsMs = ffmpeg.ptsToMs(current->pts);
                if (ptsMs >= 0) currentPtsMs = ptsMs;  // jinak ponech předchozí
                haveFrame = true;
            } else {
                eof = true;
                break;
            }
        }
        if (!haveFrame) {
            out = {};
            return false;
        }
        converter.toRgbaInto(current, out);
        return out.isValid();
    }
};

}  // namespace

ComparisonEngine::ComparisonEngine(int sampleIntervalMs)
    : m_sampleIntervalMs(std::max(1, sampleIntervalMs))
{
}

ComparisonReport ComparisonEngine::compare(const std::string &leftPath,
                                           const std::string &rightPath,
                                           ProgressCallback progress) {
    ComparisonReport report;

    SequentialSampler left, right;
    if (!left.open(leftPath) || !right.open(rightPath)) {
        return report;  // prázdný report signalizuje chybu otevření
    }

    report.leftMetadata = left.meta;
    report.rightMetadata = right.meta;

    // Tolerance 500 ms kvůli zaokrouhlení kontejneru/keyframů — nad ni už jde
    // o reálně jinou délku, ne o nepřesnost formátu.
    constexpr int64_t kDurationMismatchToleranceMs = 500;
    report.durationDiffMs = left.meta.durationMs - right.meta.durationMs;
    report.durationMismatch = std::abs(report.durationDiffMs) > kDurationMismatchToleranceMs;

    report.resolutionMismatch = left.meta.width != right.meta.width ||
                                 left.meta.height != right.meta.height;

    // Vzorkujeme podle kratšího videa (aby oba framy existovaly).
    int64_t duration = std::min(left.meta.durationMs, right.meta.durationMs);
    if (duration <= 0) {
        duration = std::max(left.meta.durationMs, right.meta.durationMs);
    }
    if (duration <= 0) {
        return report;
    }

    // Interval: default po m_sampleIntervalMs (0.1 s). U extrémně dlouhých
    // videí interval zvětšíme, aby počet vzorků nepřekročil kMaxSamples.
    int intervalMs = m_sampleIntervalMs;
    if (duration / intervalMs > kMaxSamples) {
        intervalMs = static_cast<int>(duration / kMaxSamples) + 1;
    }
    const int sampleCount = static_cast<int>(duration / intervalMs);
    if (sampleCount <= 0) {
        return report;
    }

    double sumSimilarity = 0.0;
    double sumSSIM = 0.0, sumHist = 0.0, sumPhash = 0.0;

    float worstSimilarity = 101.0f;
    FrameConverter::RgbaImage worstL, worstR;

    // Recyklované RGBA buffery — alokace ~8 MB pole na každý vzorek je
    // řádově dražší než dekódování i samotné porovnání, proto se místo
    // toho půjčují dokola.
    //
    // Obsazenost se drží explicitně, ne přes shared_ptr::use_count() —
    // ten je v souběžném kódu ze standardu jen orientační a spoléhat na
    // konkrétní hodnotu je křehké. Buffer se vrací do poolu deleterem,
    // takže se to nedá zapomenout ani při předčasném `continue`.
    // inUse je atomický pro případ, že by poslední kopii handle uvolnilo
    // porovnávací vlákno (kdy přesně zanikne stav std::async úlohy, je
    // detail implementace) — buffer se vrací až po dokončení úlohy, takže
    // samotná logika "volný slot je opravdu volný" platí tak jako tak.
    //
    // Deklarováno PŘED `window`: lokální proměnné se ruší v obráceném pořadí,
    // takže při výjimce se nejdřív zruší `window` (destruktor std::future
    // počká na dokončení úloh) a teprve potom pool, do kterého deleter zapisuje.
    struct BufferSlot {
        FrameConverter::RgbaImage image;
        std::atomic<bool> inUse{false};
    };
    std::vector<std::unique_ptr<BufferSlot>> bufferPool;

    // Porovnání páru framů je vzájemně nezávislé (na rozdíl od dekódování,
    // které musí jít sekvenčně dopředu) — nejdražší část (SSIM, histogram,
    // dHash, diff region) proto rozdělíme napříč vlákny. Okno rozjetých
    // úloh je omezené na počet jader, aby paměť zůstala pod kontrolou
    // (nedrží se v paměti všechny vzorky najednou, jen "numWorkers" z nich).
    struct InFlight {
        int index;
        int64_t ts;
        // shared_ptr, ne hodnota — stejná data čte porovnávací vlákno
        // (jen ke čtení, viz FrameComparator::compare) i tohle okno (pro
        // případné využití jako "nejrozdílnější frame"), bez duplicitní
        // kopie celého RGBA bufferu (viz komentář níže u std::async).
        std::shared_ptr<FrameConverter::RgbaImage> imgL, imgR;
        std::future<FrameComparisonResult> fut;
    };

    const unsigned numWorkers = std::max(1u, std::thread::hardware_concurrency());
    std::deque<InFlight> window;
    bool cancelledByUser = false;

    // Vyhodnotí nejstarší rozjetou úlohu v okně (FIFO — stejné pořadí
    // agregace jako v sekvenční verzi, jen rychlejší). Vrací false, pokud
    // uživatel zrušil porovnání přes progress callback.
    auto drainOldest = [&]() -> bool {
        InFlight front = std::move(window.front());
        window.pop_front();

        FrameComparisonResult result = front.fut.get();

        FrameComparisonData data;
        data.frameNumber = front.index;
        data.result = result;
        report.frameComparisons.push_back(data);

        sumSimilarity += result.overallSimilarity;
        sumSSIM += result.ssimScore;
        sumHist += result.histogramSimilarity;
        sumPhash += 1.0f - (result.perceptualHashDistance / 64.0f);

        report.minSimilarity = std::min(report.minSimilarity, result.overallSimilarity);
        report.maxSimilarity = std::max(report.maxSimilarity, result.overallSimilarity);

        if (result.overallSimilarity < worstSimilarity) {
            worstSimilarity = result.overallSimilarity;
            report.mostDifferentFrame = front.index;
            report.mostDifferentFrameMs = front.ts;
            // Diff region rovnou odsud, ne zpětným dohledáním v report.frameComparisons
            // podle report.mostDifferentFrame — ten je index vzorku (front.index), ne
            // pozice ve vektoru (do kterého se kvůli přeskočeným neplatným framům
            // nemusí trefit) — indexování by tak mohlo číst mimo rozsah.
            report.hasDiffRegion = result.hasDiffRegion;
            report.diffRegionX = result.diffRegionX;
            report.diffRegionY = result.diffRegionY;
            report.diffRegionWidth = result.diffRegionWidth;
            report.diffRegionHeight = result.diffRegionHeight;
            worstL = *front.imgL;
            worstR = *front.imgR;
        }

        if (progress) {
            int pct = static_cast<int>((front.index + 1) * 100.0 / sampleCount);
            if (!progress(pct, "Porovnávám vzorek " + std::to_string(front.index + 1) +
                               "/" + std::to_string(sampleCount))) {
                return false;  // zrušeno uživatelem
            }
        }
        return true;
    };

    using BufferHandle = std::shared_ptr<FrameConverter::RgbaImage>;
    auto acquireBuffer = [&bufferPool]() -> BufferHandle {
        BufferSlot *slot = nullptr;
        for (auto &candidate : bufferPool) {
            if (!candidate->inUse.load()) {
                slot = candidate.get();
                break;
            }
        }
        if (!slot) {
            bufferPool.push_back(std::make_unique<BufferSlot>());
            slot = bufferPool.back().get();
        }
        slot->inUse.store(true);
        // Nevlastnící shared_ptr — vlastníkem zůstává pool, deleter jen
        // označí slot za volný, jakmile zanikne poslední kopie (InFlight
        // záznam i kopie držená úlohou porovnávacího vlákna).
        return BufferHandle(&slot->image, [slot](FrameConverter::RgbaImage *) {
            slot->inUse.store(false);
        });
    };

    for (int i = 0; i < sampleCount; ++i) {
        // Střed i-tého intervalu — vzorky pokrývají celou délku rovnoměrně.
        int64_t ts = static_cast<int64_t>((i + 0.5) * intervalMs);

        // Dekódování zůstává sekvenční (FFmpeg dekóduje jen dopředu).
        auto imgL = acquireBuffer();
        auto imgR = acquireBuffer();
        const bool okL = left.sampleInto(ts, *imgL);
        const bool okR = right.sampleInto(ts, *imgR);

        if (!okL || !okR) {
            continue;  // buffery se samy vrátí do poolu (zanikne shared_ptr)
        }

        // Sdílené vlastnictví — porovnávací vlákno i okno čtou stejný buffer,
        // žádná duplicitní kopie (viz komentář u InFlight výše).
        auto fut = std::async(std::launch::async,
            [imgL, imgR]() {
                FrameComparator localComparator;  // bezstavová, bezpečná per vlákno
                return localComparator.compare(*imgL, *imgR);
            });

        window.push_back({i, ts, imgL, imgR, std::move(fut)});

        if (window.size() >= numWorkers) {
            if (!drainOldest()) {
                cancelledByUser = true;
                break;
            }
        }
    }

    // Doklidit zbylé rozjeté úlohy — i po zrušení, ať se korektně dočkáme
    // všech std::async úloh (jinak by destruktor future zablokoval).
    while (!window.empty()) {
        if (cancelledByUser) {
            window.front().fut.wait();
            window.pop_front();
        } else if (!drainOldest()) {
            cancelledByUser = true;
        }
    }

    if (cancelledByUser) {
        report.cancelled = true;
    }

    // Při zrušení uživatelem jsou data jen částečná — nedopočítávat průměry
    // ani kódovat náhledy, výsledek se stejně nebude zobrazovat.
    const size_t n = report.frameComparisons.size();
    if (n > 0 && !report.cancelled) {
        report.averageSimilarity = static_cast<float>(sumSimilarity / n);
        report.avgSSIM = static_cast<float>(sumSSIM / n);
        report.avgHistogram = static_cast<float>(sumHist / n);
        report.avgPerceptualSimilarity = static_cast<float>(sumPhash / n);

        // Detekce velkých rozdílů podle NEJHORŠÍHO REGIONU, ne celkového průměru.
        // Lokální změna (text) srazí jeden region na nízkou hodnotu, i když je
        // celkový průměr přes frame vysoký (změna se rozpustí ve zbytku obrazu).
        // Kompresní artefakty se naopak v rámci celého regionu zprůměrují a
        // region zůstane vysoko → nezpůsobí falešnou detekci.
        // Práh 80 %: region musí klesnout výrazně, aby šlo o změnu obsahu.
        const int MIN_CONSECUTIVE = 2;
        const float REGION_THRESHOLD = 80.0f;
        int consecutiveCount = 0;

        for (const auto &frameData : report.frameComparisons) {
            if (frameData.result.worstRegionSimilarity < REGION_THRESHOLD) {
                consecutiveCount++;
                if (consecutiveCount >= MIN_CONSECUTIVE) {
                    report.hasSignificantDifference = true;
                    break;
                }
            } else {
                consecutiveCount = 0;
            }
        }

        // Náhled se zvýrazněnými rozdíly nemá u rozdílného rozlišení smysl —
        // highlightDifferences* při jiné velikosti framů tiše nic neudělá
        // (viz guard uvnitř), takže by šel prázdný/nezvýrazněný obrázek.
        if (!report.resolutionMismatch && worstL.isValid() && worstR.isValid()) {
            // Vytvořit dvě verze: ŠEDOU (skrytý stav) a ČERVENOU (viditelný stav).
            // Kódovat jen jednou na kvalitu 90, pak škálovat dle potřeby.
            // Zobrazuje se jen JEDEN náhled (levý, se zvýrazněnými rozdíly) —
            // pravá strana slouží jen jako referenční obraz pro highlight,
            // sama se nikdy nekóduje ani nezobrazuje.

            // Verze 1: Diff pixely ŠEDĚ (kvalita 90 pro zoom)
            auto worstLGray = worstL;
            FrameConverter::highlightDifferencesGray(worstLGray, worstR);
            report.leftFullFrameGray = ThumbnailGenerator::encodeJpeg(worstLGray, 90);
            // Thumbnail verze: UI bude škálovat z 90 na potřebnou velikost
            report.leftThumbnailJpegOriginal = report.leftFullFrameGray;

            // Verze 2: Diff pixely ČERVENĚ (kvalita 90 pro zoom)
            FrameConverter::highlightDifferences(worstL, worstR);
            report.leftFullFrameRed = ThumbnailGenerator::encodeJpeg(worstL, 90);
            // Thumbnail verze: UI bude škálovat z 90 na potřebnou velikost
            report.leftThumbnailJpeg = report.leftFullFrameRed;
        }
    }

    return report;
}
