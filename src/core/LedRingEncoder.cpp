#include "LedRingEncoder.hpp"
#include "VideoEncoderCommon.hpp"
#include "FFmpegWrapper.hpp"
#include "FrameDecoder.hpp"
#include "FrameConverter.hpp"
#include "VideoMetadata.hpp"

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
}

#include <algorithm>
#include <array>
#include <cmath>

using VideoEncoderCommon::avErr;

namespace {

// Zdroj — jediné podporované rozlišení (viz komentář v hlavičce).
constexpr int kSourceWidth = 1920;
constexpr int kSourceHeight = 1080;

constexpr int kSegmentWidth = 720;
constexpr int kSegmentHeight = 240;
constexpr int kSegmentCount = 4;

// Pozice segmentů 1–4 ve zdrojovém snímku.
struct Point { int x, y; };
constexpr Point kSourceSegments[kSegmentCount] = {
    {0, 0},                              // segment 1
    {kSegmentWidth, 0},                  // segment 2
    {0, kSegmentHeight},                 // segment 3
    {kSegmentWidth, kSegmentHeight},     // segment 4
};

// Žlutý oddělovač ve smyčkovém náhledu — YUV420P limited range
// (BT.601), tedy RGB 255,255,0.
constexpr int kSeparatorWidth = 10;
constexpr uint8_t kYellowY = 210;
constexpr uint8_t kYellowU = 16;
constexpr uint8_t kYellowV = 146;

// Jeden krok skládání: buď segment zdroje na danou pozici v plátně, nebo
// žlutý oddělovač (segmentIndex < 0).
struct Placement {
    int segmentIndex;  // 0..3 = segment 1..4, -1 = oddělovač
    int dstX;
    int dstY;
};

// Rozvržení jednotlivých výstupů. Rozměry "staging" plátna, do kterého se
// skládá; u zmenšovaných náhledů se pak jednou přeškáluje na výsledek.
struct Layout {
    int stagingWidth;
    int stagingHeight;
    int outputWidth;
    int outputHeight;
    bool clearToBlack;  // Final má plátno větší než obsah — zbytek musí být černý
    std::array<Placement, 8> placements;
    int placementCount;
};

// `naturalSegmentOrder` se týká VÝHRADNĚ RingPreview (viz komentář u pole
// LedRingSettings::naturalSegmentOrder v hlavičce) — Final existuje jen
// v režimu "Upravit grafiku" (natural=false) a SeamDetail/SeamLoop
// ukazují fyzickou hranici segment4∣segment1, která na tomhle přepínači
// nezávisí.
Layout layoutFor(LedRingOutput output, bool naturalSegmentOrder) {
    switch (output) {
    case LedRingOutput::Final:
        // Přeskládání o jednu pozici: 2→(0,0), 3→(720,0), 4→(0,240), 1→(720,240).
        return {kSourceWidth, kSourceHeight, kSourceWidth, kSourceHeight, true,
                {{{1, 0, 0}, {2, kSegmentWidth, 0}, {3, 0, kSegmentHeight},
                  {0, kSegmentWidth, kSegmentHeight}}},
                4};

    case LedRingOutput::RingPreview:
        if (naturalSegmentOrder) {
            // Přirozené pořadí 1,2,3,4 — čistá kontrola zdroje bez
            // předpokladu, který segment je fyzicky "první".
            return {4 * kSegmentWidth, kSegmentHeight, 1920, 160, false,
                    {{{0, 0, 0}, {1, kSegmentWidth, 0}, {2, 2 * kSegmentWidth, 0},
                      {3, 3 * kSegmentWidth, 0}}},
                    4};
        }
        // Rozvinutý prstenec: 2,3,4,1 vedle sebe → 2880×240, zmenšeno na 1920×160.
        return {4 * kSegmentWidth, kSegmentHeight, 1920, 160, false,
                {{{1, 0, 0}, {2, kSegmentWidth, 0}, {3, 2 * kSegmentWidth, 0},
                  {0, 3 * kSegmentWidth, 0}}},
                4};

    case LedRingOutput::SeamDetail:
        // Spoj zblízka: segment 4 | segment 1 → 1440×240, bez zmenšení.
        return {2 * kSegmentWidth, kSegmentHeight, 2 * kSegmentWidth, kSegmentHeight, false,
                {{{3, 0, 0}, {0, kSegmentWidth, 0}}},
                2};

    case LedRingOutput::SeamLoop:
    default:
        // Smyčka: 4 | žlutá | 1 2 3 4 | žlutá | 1 → 4340×240, zmenšeno na 1920×106.
        return {6 * kSegmentWidth + 2 * kSeparatorWidth, kSegmentHeight, 1920, 106, false,
                {{{3, 0, 0},
                  {-1, kSegmentWidth, 0},
                  {0, kSegmentWidth + kSeparatorWidth, 0},
                  {1, 2 * kSegmentWidth + kSeparatorWidth, 0},
                  {2, 3 * kSegmentWidth + kSeparatorWidth, 0},
                  {3, 4 * kSegmentWidth + kSeparatorWidth, 0},
                  {-1, 5 * kSegmentWidth + kSeparatorWidth, 0},
                  {0, 5 * kSegmentWidth + 2 * kSeparatorWidth, 0}}},
                8};
    }
}

}  // namespace

void LedRingEncoder::canvasSizeFor(LedRingOutput output, int &width, int &height) {
    // Rozměr nezávisí na naturalSegmentOrder (obě varianty RingPreview mají
    // stejný výstupní rozměr) — hodnota false je tu jen formální.
    const Layout layout = layoutFor(output, /*naturalSegmentOrder=*/false);
    width = layout.outputWidth;
    height = layout.outputHeight;
}

std::string LedRingEncoder::fileNameSuffixFor(LedRingOutput output) {
    switch (output) {
    case LedRingOutput::Final: return "";
    case LedRingOutput::RingPreview: return "_nahled_prstenec";
    case LedRingOutput::SeamDetail: return "_nahled_spoj";
    case LedRingOutput::SeamLoop: return "_nahled_spoj_smycka";
    }
    return "";
}

std::string LedRingEncoder::encode(const std::string &sourcePath,
                                   const LedRingSettings &settings,
                                   const std::string &outputPath,
                                   ProgressCallback progress,
                                   PauseCallback waitIfPaused) {
    FFmpegWrapper ffmpeg;
    try {
        ffmpeg.openFile(sourcePath);
    } catch (const std::exception &e) {
        return std::string("Nepodařilo se otevřít zdrojové video: ") + e.what();
    }

    const VideoMetadata meta = ffmpeg.getMetadata(false);
    if (meta.width != kSourceWidth || meta.height != kSourceHeight) {
        return "Zdrojové video nemá rozlišení 1920×1080 (FullHD) — obsah pro "
               "LED prstenec z něj nelze sestavit.";
    }
    if (meta.durationMs <= 0) {
        return "Nepodařilo se zjistit délku zdrojového videa — soubor je "
               "pravděpodobně poškozený nebo nedokončený.";
    }

    FrameDecoder decoder(ffmpeg);
    try {
        decoder.init();
    } catch (const std::exception &e) {
        return std::string("Video se nepodařilo dekódovat: ") + e.what();
    }

    const Layout layout = layoutFor(settings.output, settings.naturalSegmentOrder);
    const int effectiveFps = VideoEncoderCommon::resolveEffectiveFps(meta.fps, 0);

    VideoEncoderCommon::EncoderSetup setup;
    std::string error = VideoEncoderCommon::setupEncoderContext(
        outputPath, settings.useH265, layout.outputWidth, layout.outputHeight,
        effectiveFps, settings.bitrateBps, setup);
    if (!error.empty()) {
        return error;
    }
    error = VideoEncoderCommon::openAndWriteHeader(setup, outputPath);
    if (!error.empty()) {
        VideoEncoderCommon::teardown(setup);
        VideoEncoderCommon::cleanupOnError(outputPath, error);
        return error;
    }

    AVCodecContext *codecCtx = setup.codecCtx;
    AVStream *stream = setup.stream;
    AVPacket *pkt = av_packet_alloc();

    auto drainPackets = [&]() -> bool {
        while (true) {
            int recvRet = avcodec_receive_packet(codecCtx, pkt);
            if (recvRet == AVERROR(EAGAIN) || recvRet == AVERROR_EOF) {
                break;
            }
            if (recvRet < 0) {
                error = "Chyba při enkódování: " + avErr(recvRet);
                return false;
            }
            av_packet_rescale_ts(pkt, codecCtx->time_base, stream->time_base);
            pkt->duration = av_rescale_q(1, codecCtx->time_base, stream->time_base);
            pkt->stream_index = stream->index;
            int writeRet = av_interleaved_write_frame(setup.fmtCtx, pkt);
            if (writeRet < 0) {
                error = "Chyba při zápisu videa (možná nedostupné cílové úložiště): " + avErr(writeRet);
                av_packet_unref(pkt);
                return false;
            }
            av_packet_unref(pkt);
        }
        return true;
    };

    // Všechny buffery se alokují JEDNOU a recyklují přes
    // av_frame_make_writable() — stejný důvod jako u ostatních encoderů
    // (bez toho by na každý snímek padla nová multimegabajtová alokace).
    FrameConverter converter;
    AVFrame *decoded = av_frame_alloc();
    // Normalizace zdroje na YUV420P: HW dekodér nemusí vracet YUV420P a
    // ruční kopírování rovin jiný formát nezvládne.
    AVFrame *source = av_frame_alloc();
    AVFrame *staging = av_frame_alloc();
    // Zmenšované náhledy potřebují druhý buffer (staging v nativní
    // velikosti → výstupní); u ostatních se rovnou enkóduje staging.
    const bool needsScaling =
        layout.stagingWidth != layout.outputWidth || layout.stagingHeight != layout.outputHeight;
    AVFrame *scaled = needsScaling ? av_frame_alloc() : nullptr;

    bool ok = (pkt && decoded && source && staging && (!needsScaling || scaled));
    auto initFrame = [](AVFrame *frame, int w, int h) -> bool {
        frame->format = AV_PIX_FMT_YUV420P;
        frame->width = w;
        frame->height = h;
        return av_frame_get_buffer(frame, 32) >= 0;
    };
    if (ok) {
        ok = initFrame(source, kSourceWidth, kSourceHeight) &&
             initFrame(staging, layout.stagingWidth, layout.stagingHeight) &&
             (!needsScaling || initFrame(scaled, layout.outputWidth, layout.outputHeight));
    }
    if (!ok) {
        error = "Nepodařilo se alokovat frame.";
    }

    // Stejné zaokrouhlení jako ve VideoToH26xEncoder — useknutí by
    // systematicky vyrábělo o snímek méně a verify() by validní výstup
    // odmítlo jako poškozený.
    const int64_t expectedOutputFrames = std::max<int64_t>(
        1, static_cast<int64_t>(std::llround(static_cast<double>(meta.durationMs) * effectiveFps / 1000.0)));

    // Nearest-frame převzorkování na výstupní rastr — stejný current/
    // lookahead vzor jako VideoToH26xEncoder. Fps se sice zachovává, ale
    // zdrojové pts nemusí ležet přesně na mřížce (VFR zdroj).
    AVFrame *lookahead = av_frame_alloc();
    if (ok && !lookahead) {
        error = "Nepodařilo se alokovat frame.";
        ok = false;
    }
    bool haveCurrent = ok && decoder.decodeNextFrame(decoded);
    if (ok && !haveCurrent) {
        error = "Zdrojové video neobsahuje žádné snímky.";
        ok = false;
    }
    int64_t currentPtsMs = 0;
    if (haveCurrent) {
        const int64_t ms = ffmpeg.ptsToMs(decoded->pts);
        currentPtsMs = ms >= 0 ? ms : 0;
    }
    bool haveLookahead = false;
    int64_t lookaheadPtsMs = 0;

    bool cancelled = false;
    for (int64_t outIdx = 0; ok && outIdx < expectedOutputFrames; ++outIdx) {
        if (waitIfPaused) waitIfPaused();
        if (progress && !progress(static_cast<int>(outIdx * 100 / expectedOutputFrames))) {
            cancelled = true;
            break;
        }

        const double outputTimeMs = outIdx * 1000.0 / effectiveFps;
        while (true) {
            if (!haveLookahead) {
                haveLookahead = decoder.decodeNextFrame(lookahead);
                if (haveLookahead) {
                    const int64_t ms = ffmpeg.ptsToMs(lookahead->pts);
                    if (ms >= 0) lookaheadPtsMs = ms;
                }
            }
            if (!haveLookahead) {
                if (decoder.hadError()) {
                    error = "Čtení nebo dekódování zdrojového videa selhalo: " + decoder.lastError();
                    ok = false;
                }
                break;  // zdroj došel — zbylé sloty dokreslí poslední snímek
            }
            if (std::abs(static_cast<double>(lookaheadPtsMs) - outputTimeMs) <
                std::abs(static_cast<double>(currentPtsMs) - outputTimeMs)) {
                std::swap(decoded, lookahead);
                currentPtsMs = lookaheadPtsMs;
                haveLookahead = false;
            } else {
                break;
            }
        }
        if (!ok) break;

        if (av_frame_make_writable(source) < 0 ||
            !converter.scaleToYuv420pInto(decoded, source)) {
            error = "Nepodařilo se zpracovat snímek.";
            ok = false;
            break;
        }
        if (av_frame_make_writable(staging) < 0) {
            error = "Nepodařilo se připravit snímek.";
            ok = false;
            break;
        }

        // Černé pozadí ZNOVU při každém snímku, ne jen jednou:
        // make_writable() může vrátit nový (nedefinovaný) buffer, pokud
        // encoder ještě drží referenci na ten předchozí (B-frame reordering).
        if (layout.clearToBlack &&
            !VideoEncoderCommon::fillBlackYuv420p(staging, 0, 0,
                                                   layout.stagingWidth, layout.stagingHeight)) {
            error = "Nepodařilo se sestavit plátno.";
            ok = false;
            break;
        }

        for (int i = 0; i < layout.placementCount; ++i) {
            const Placement &p = layout.placements[static_cast<size_t>(i)];
            const bool placed =
                p.segmentIndex < 0
                    ? VideoEncoderCommon::fillYuv420p(staging, p.dstX, p.dstY,
                                                       kSeparatorWidth, kSegmentHeight,
                                                       kYellowY, kYellowU, kYellowV)
                    : VideoEncoderCommon::blitYuv420pRegion(
                          source, kSourceSegments[p.segmentIndex].x,
                          kSourceSegments[p.segmentIndex].y, kSegmentWidth, kSegmentHeight,
                          staging, p.dstX, p.dstY);
            if (!placed) {
                error = "Nepodařilo se sestavit plátno.";
                ok = false;
                break;
            }
        }
        if (!ok) {
            break;
        }

        AVFrame *toEncode = staging;
        if (needsScaling) {
            if (av_frame_make_writable(scaled) < 0 ||
                !converter.scaleToYuv420pInto(staging, scaled)) {
                error = "Nepodařilo se zmenšit náhled.";
                ok = false;
                break;
            }
            toEncode = scaled;
        }

        toEncode->pts = outIdx;
        int sendRet = avcodec_send_frame(codecCtx, toEncode);
        if (sendRet < 0) {
            error = "Chyba při odeslání snímku do encoderu: " + avErr(sendRet);
            ok = false;
            break;
        }
        ok = drainPackets();
    }

    if (cancelled) {
        error = "Zrušeno uživatelem.";
        ok = false;
    }
    if (ok) {
        avcodec_send_frame(codecCtx, nullptr);  // flush
        ok = drainPackets();
    }
    if (ok) {
        av_write_trailer(setup.fmtCtx);
    }

    if (decoded) av_frame_free(&decoded);
    if (lookahead) av_frame_free(&lookahead);
    if (source) av_frame_free(&source);
    if (staging) av_frame_free(&staging);
    if (scaled) av_frame_free(&scaled);
    if (pkt) av_packet_free(&pkt);
    VideoEncoderCommon::teardown(setup);
    VideoEncoderCommon::cleanupOnError(outputPath, error);

    return error;
}

std::string LedRingEncoder::verify(const std::string &path,
                                   const LedRingSettings &settings,
                                   int64_t expectedDurationMs,
                                   int effectiveFps) {
    const Layout layout = layoutFor(settings.output, settings.naturalSegmentOrder);

    VideoEncoderCommon::OutputVerifySpec spec;
    spec.expectedCodec = settings.useH265 ? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264;
    spec.expectedWidth = layout.outputWidth;
    spec.expectedHeight = layout.outputHeight;
    spec.sizeMismatchMessage = "Soubor nemá očekávané rozlišení.";

    // Stejné zaokrouhlení jako v encode() — jinak by validní výstup neprošel.
    spec.expectedFrames = std::max<int64_t>(
        1, static_cast<int64_t>(std::llround(static_cast<double>(expectedDurationMs) * effectiveFps / 1000.0)));

    // Délka se ověřuje proti tomu, co encoder záměrně vyrobil (snímky/fps),
    // ne proti syrové délce zdroje — ta na mřížku snímků nesedí a validní
    // výstup by se falešně hlásil jako poškozený.
    if (expectedDurationMs > 0) {
        const double expectedSeconds = static_cast<double>(spec.expectedFrames) / effectiveFps;
        spec.minDurationSeconds = expectedSeconds;
        spec.maxDurationSeconds = expectedSeconds;
        spec.durationMismatchMessage =
            "Délka videa neodpovídá zdroji — soubor je pravděpodobně poškozený.";
    }
    return VideoEncoderCommon::verifyOutput(path, spec);
}
