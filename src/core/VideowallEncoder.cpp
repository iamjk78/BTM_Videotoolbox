#include "VideowallEncoder.hpp"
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
#include <cmath>
#include <cstdio>
#include <memory>

using VideoEncoderCommon::avErr;

namespace {

constexpr int kCanvasWidth = 3840;
constexpr int kCanvasHeight = 2160;
constexpr int kFps = 30;
constexpr int kQuadrantWidth = 1920;
constexpr int kQuadrantHeight = 1080;

struct QuadrantOffset { int x, y; };
constexpr QuadrantOffset kOffsets[4] = {
    {0, 0}, {kQuadrantWidth, 0}, {0, kQuadrantHeight}, {kQuadrantWidth, kQuadrantHeight},
};

// Dekódovací stav jedné OBSAZENÉ pozice — vlastní FFmpegWrapper/
// FrameDecoder/FrameConverter (ne sdílené mezi pozicemi, viz plán: různé
// zdroje mohou mít různý pixel formát dekodéru, sdílený SwsContext cache
// by se zbytečně přepočítával při každém přepnutí pozice). Nearest-frame
// resampling na společný 30fps časový rastr — stejný current/lookahead
// vzor jako VideoToH26xEncoder, jen zvlášť pro každou pozici.
struct QuadrantState {
    FFmpegWrapper ffmpeg;
    std::unique_ptr<FrameDecoder> decoder;
    FrameConverter converter;
    AVFrame *current = nullptr;
    AVFrame *lookahead = nullptr;
    AVFrame *staging = nullptr;  // 1920×1080 YUV420P, recyklovaný přes make_writable
    bool haveLookahead = false;
    int64_t currentPtsMs = 0;
    int64_t lookaheadPtsMs = 0;

    ~QuadrantState() {
        if (current) av_frame_free(&current);
        if (lookahead) av_frame_free(&lookahead);
        if (staging) av_frame_free(&staging);
    }
};

}  // namespace

std::string VideowallEncoder::encode(const std::array<std::string, 4> &sourcePaths,
                                     const VideowallSettings &settings,
                                     int64_t targetDurationMs,
                                     const std::string &outputPath,
                                     ProgressCallback progress,
                                     PauseCallback waitIfPaused) {
    bool anyOccupied = false;
    for (const auto &path : sourcePaths) {
        if (!path.empty()) anyOccupied = true;
    }
    if (!anyOccupied) {
        return "Ke složení videowallu je potřeba aspoň jedno video.";
    }
    if (targetDurationMs <= 0) {
        return "Neplatná cílová délka výstupu.";
    }

    // Otevřít a validovat VŠECHNY obsazené pozice PŘED vytvořením
    // encoderu/výstupního souboru — chyba u kterékoli pozice tak nenechá
    // na disku torzo souboru (stejná třída chyby, jakou jsme museli
    // dodatečně opravit u VideoMergeEncoder).
    std::array<std::unique_ptr<QuadrantState>, 4> quadrants;
    for (int i = 0; i < 4; ++i) {
        if (sourcePaths[i].empty()) {
            continue;  // pozice zůstává černá
        }

        auto q = std::make_unique<QuadrantState>();
        try {
            q->ffmpeg.openFile(sourcePaths[i]);
        } catch (const std::exception &e) {
            return std::string("Nepodařilo se otevřít zdrojové video: ") + e.what();
        }

        const VideoMetadata meta = q->ffmpeg.getMetadata(false);
        if (meta.width != kQuadrantWidth || meta.height != kQuadrantHeight) {
            return "Zdrojové video nemá rozlišení 1920×1080 (FullHD) — videowall nelze sestavit.";
        }
        if (meta.durationMs <= 0) {
            return "Nepodařilo se zjistit délku jednoho ze zdrojových videí — "
                   "soubor je pravděpodobně poškozený nebo nedokončený.";
        }

        q->decoder = std::make_unique<FrameDecoder>(q->ffmpeg);
        try {
            q->decoder->init();
        } catch (const std::exception &e) {
            return std::string("Video se nepodařilo dekódovat: ") + e.what();
        }

        q->current = av_frame_alloc();
        q->lookahead = av_frame_alloc();
        q->staging = av_frame_alloc();
        if (!q->current || !q->lookahead || !q->staging) {
            return "Nepodařilo se alokovat frame.";
        }
        q->staging->format = AV_PIX_FMT_YUV420P;
        q->staging->width = kQuadrantWidth;
        q->staging->height = kQuadrantHeight;
        if (av_frame_get_buffer(q->staging, 32) < 0) {
            return "Nepodařilo se alokovat buffer pro snímek.";
        }

        if (!q->decoder->decodeNextFrame(q->current)) {
            return "Zdrojové video neobsahuje žádné snímky.";
        }
        const int64_t firstPtsMs = q->ffmpeg.ptsToMs(q->current->pts);
        q->currentPtsMs = firstPtsMs >= 0 ? firstPtsMs : 0;

        quadrants[static_cast<size_t>(i)] = std::move(q);
    }

    VideoEncoderCommon::EncoderSetup setup;
    std::string error = VideoEncoderCommon::setupEncoderContext(
        outputPath, settings.useH265, kCanvasWidth, kCanvasHeight, kFps, settings.bitrateBps, setup);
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

    // Plátno 4K — alokované JEDNOU, recyklované přes av_frame_make_writable()
    // stejně jako scaledFrame ve VideoToH26xEncoder/VideoMergeEncoder.
    AVFrame *canvas = av_frame_alloc();
    bool ok = (pkt && canvas);
    if (ok) {
        canvas->format = AV_PIX_FMT_YUV420P;
        canvas->width = kCanvasWidth;
        canvas->height = kCanvasHeight;
        if (av_frame_get_buffer(canvas, 32) < 0) {
            ok = false;
        }
    }
    if (!ok) {
        error = "Nepodařilo se alokovat frame.";
    }

    // Zaokrouhlit na nejbližší celé číslo, ne useknout — cílová délka
    // (nejkratší zdroj) je libovolný počet ms, useknutím by výstup přišel
    // o snímek a verify() by ho odmítlo (stejná chyba jako dřív
    // ve VideoToH26xEncoder).
    const int64_t targetOutputFrames = std::max<int64_t>(
        1, static_cast<int64_t>(std::llround(static_cast<double>(targetDurationMs) * kFps / 1000.0)));
    bool cancelled = false;

    for (int64_t outIdx = 0; ok && outIdx < targetOutputFrames; ++outIdx) {
        if (waitIfPaused) waitIfPaused();
        if (progress && !progress(static_cast<int>(outIdx * 100 / targetOutputFrames))) {
            cancelled = true;
            break;
        }

        if (av_frame_make_writable(canvas) < 0) {
            error = "Nepodařilo se připravit snímek.";
            ok = false;
            break;
        }

        const double outputTimeMs = outIdx * 1000.0 / kFps;

        for (int i = 0; ok && i < 4; ++i) {
            const QuadrantOffset &off = kOffsets[i];
            QuadrantState *q = quadrants[static_cast<size_t>(i)].get();

            if (!q) {
                // Neobsazená pozice — vyplnit černou ZNOVU, ne jen jednou:
                // make_writable() může vrátit nový (nedefinovaný) buffer,
                // pokud encoder ještě drží referenci na ten předchozí
                // (B-frame reordering).
                if (!VideoEncoderCommon::fillBlackYuv420p(canvas, off.x, off.y,
                                                          kQuadrantWidth, kQuadrantHeight)) {
                    error = "Nepodařilo se sestavit plátno videowallu.";
                    ok = false;
                    break;
                }
                continue;
            }

            while (true) {
                if (!q->haveLookahead) {
                    q->haveLookahead = q->decoder->decodeNextFrame(q->lookahead);
                    if (q->haveLookahead) {
                        const int64_t ms = q->ffmpeg.ptsToMs(q->lookahead->pts);
                        if (ms >= 0) q->lookaheadPtsMs = ms;
                    }
                }
                if (!q->haveLookahead) {
                    if (q->decoder->hadError()) {
                        error = "Čtení nebo dekódování zdrojového videa selhalo: " + q->decoder->lastError();
                        ok = false;
                    }
                    break;  // zdroj došel — zbylé sloty dokreslí poslední "current"
                }
                if (std::abs(static_cast<double>(q->lookaheadPtsMs) - outputTimeMs) <
                    std::abs(static_cast<double>(q->currentPtsMs) - outputTimeMs)) {
                    std::swap(q->current, q->lookahead);
                    q->currentPtsMs = q->lookaheadPtsMs;
                    q->haveLookahead = false;
                } else {
                    break;
                }
            }
            if (!ok) break;

            if (av_frame_make_writable(q->staging) < 0 ||
                !q->converter.scaleToYuv420pInto(q->current, q->staging)) {
                error = "Nepodařilo se zpracovat snímek.";
                ok = false;
                break;
            }
            if (!VideoEncoderCommon::blitYuv420pInto(q->staging, canvas, off.x, off.y)) {
                error = "Nepodařilo se sestavit plátno videowallu.";
                ok = false;
                break;
            }
        }
        if (!ok) {
            break;
        }

        canvas->pts = outIdx;
        int sendRet = avcodec_send_frame(codecCtx, canvas);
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

    if (canvas) av_frame_free(&canvas);
    if (pkt) av_packet_free(&pkt);
    VideoEncoderCommon::teardown(setup);
    VideoEncoderCommon::cleanupOnError(outputPath, error);

    return error;
}

std::string VideowallEncoder::verify(const std::string &path,
                                     const VideowallSettings &settings,
                                     int64_t expectedDurationMs) {
    VideoEncoderCommon::OutputVerifySpec spec;
    spec.expectedCodec = settings.useH265 ? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264;
    spec.expectedWidth = kCanvasWidth;
    spec.expectedHeight = kCanvasHeight;
    spec.sizeMismatchMessage = "Soubor nemá očekávané rozlišení 3840×2160.";

    // Stejné zaokrouhlení jako v encode() (targetOutputFrames) — musí dát
    // stejný výsledek, jinak by validní výstup neprošel ověřením.
    spec.expectedFrames = std::max<int64_t>(
        1, static_cast<int64_t>(std::llround(static_cast<double>(expectedDurationMs) * kFps / 1000.0)));

    // Délka se ověřuje proti tomu, co encoder záměrně vyrobil (počet snímků
    // / fps), NE proti syrové cílové délce v ms — ta je délka nejkratšího
    // zdroje (libovolné číslo) a na mřížku snímků nesedí, takže by se tu
    // validní výstup falešně hlásil jako poškozený.
    if (expectedDurationMs > 0) {
        const double expectedSeconds = static_cast<double>(spec.expectedFrames) / kFps;
        spec.minDurationSeconds = expectedSeconds;
        spec.maxDurationSeconds = expectedSeconds;
    }
    return VideoEncoderCommon::verifyOutput(path, spec);
}
