#include "TrimExtendEncoder.hpp"
#include "VideoEncoderCommon.hpp"
#include "FFmpegWrapper.hpp"
#include "FrameDecoder.hpp"
#include "VideoMetadata.hpp"

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
}

#include <algorithm>
#include <cmath>
#include <cstdio>

using VideoEncoderCommon::avErr;

int TrimExtendEncoder::resolveEffectiveFps(double sourceFps, int targetFps) {
    return VideoEncoderCommon::resolveEffectiveFps(sourceFps, targetFps);
}

std::string TrimExtendEncoder::encode(const std::string &sourcePath,
                                      const TrimExtendSettings &settings,
                                      const std::string &outputPath,
                                      ProgressCallback progress,
                                      PauseCallback waitIfPaused) {
    // Pozn.: PlatformThreadGuard (autorelease pool na macOS, viz
    // VideoOpenWorker) je app-vrstva — volající (TrimExtendWorker::run(),
    // src/app/) ho obaluje kolem tohohle volání, core na app vrstvě
    // záměrně nezávisí.
    FFmpegWrapper ffmpeg;
    try {
        ffmpeg.openFile(sourcePath);
    } catch (const std::exception &e) {
        return std::string("Nepodařilo se otevřít zdrojové video: ") + e.what();
    }

    const VideoMetadata meta = ffmpeg.getMetadata(false);
    if (meta.width <= 0 || meta.height <= 0) {
        return "Neplatné zdrojové video.";
    }
    // Bez známé délky nelze spočítat poměr zdroj/cíl (viz scale níž) —
    // explicitní chyba je lepší než tichý špatný výsledek.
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

    // Beze změny rozlišení — výstup má vždy rozměr zdroje (musí být sudý,
    // H.264/yuv420p to vyžaduje; liché zdrojové rozlišení je ale v praxi
    // neslýchané).
    int dstW = meta.width - meta.width % 2;
    int dstH = meta.height - meta.height % 2;
    if (dstW <= 0 || dstH <= 0) {
        return "Neplatný rozměr zdrojového videa.";
    }

    const int effectiveFps = resolveEffectiveFps(meta.fps, settings.targetFps);

    VideoEncoderCommon::EncoderSetup setup;
    std::string error = VideoEncoderCommon::setupEncoderContext(
        outputPath, settings.useH265, dstW, dstH, effectiveFps, settings.bitrateBps, setup);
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

    // Nearest-frame převzorkování — stejný current/lookahead vzor jako
    // VideoToH26xEncoder. Buffery se jen znovu a znovu přepisují (žádná
    // alokace na snímek).
    FrameConverter converter;
    AVFrame *frameA = av_frame_alloc();
    AVFrame *frameB = av_frame_alloc();
    AVFrame *current = frameA;
    AVFrame *lookahead = frameB;

    AVFrame *scaledFrame = av_frame_alloc();
    if (scaledFrame) {
        scaledFrame->format = AV_PIX_FMT_YUV420P;
        scaledFrame->width = dstW;
        scaledFrame->height = dstH;
        if (av_frame_get_buffer(scaledFrame, 32) < 0) {
            av_frame_free(&scaledFrame);
        }
    }

    bool ok = (frameA && frameB && pkt && scaledFrame);
    if (!ok) {
        error = "Nepodařilo se alokovat frame.";
    }

    bool haveCurrent = ok && decoder.decodeNextFrame(current);
    if (ok && !haveCurrent) {
        error = "Zdrojové video neobsahuje žádné snímky.";
        ok = false;
    }
    int64_t currentPtsMs = haveCurrent ? ffmpeg.ptsToMs(current->pts) : 0;
    bool haveLookahead = false;
    int64_t lookaheadPtsMs = 0;

    // Jádro celé funkce: cílová délka je VŽDY settings.targetDurationMs,
    // bez ohledu na délku zdroje. Zdroj kratší než cíl (ratio < 1.0) se
    // vždy rovnoměrně zpomalí — to shortenMode nijak neovlivňuje, uplatní
    // se jen ve směru zkrácení (ratio > 1.0): Cut ořízne konec (scale
    // zůstane na 1.0, tj. 1:1 vzorkování prvních targetDurationMs),
    // SpeedUp naopak scale nechá na plném poměru (ratio), takže se
    // rovnoměrně zrychlí celý zdroj, aby se vešel do cílové délky.
    const double ratio = static_cast<double>(meta.durationMs) /
                          static_cast<double>(settings.targetDurationMs);
    double scale = ratio;
    if (ratio > 1.0 && settings.shortenMode == TrimExtendSettings::ShortenMode::Cut) {
        scale = 1.0;
    }
    const int64_t expectedOutputFrames = std::max<int64_t>(
        1, settings.targetDurationMs * effectiveFps / 1000);

    bool cancelled = false;
    for (int64_t outIdx = 0; ok && outIdx < expectedOutputFrames; ++outIdx) {
        if (waitIfPaused) waitIfPaused();
        if (progress && !progress(static_cast<int>(outIdx * 100 / expectedOutputFrames))) {
            cancelled = true;
            break;
        }

        const double outputTimeMs = outIdx * 1000.0 / effectiveFps;
        const double sourceTimeMs = outputTimeMs * scale;

        while (true) {
            if (!haveLookahead) {
                haveLookahead = decoder.decodeNextFrame(lookahead);
                if (haveLookahead) {
                    lookaheadPtsMs = ffmpeg.ptsToMs(lookahead->pts);
                }
            }
            if (!haveLookahead) {
                if (decoder.hadError()) {
                    error = "Čtení nebo dekódování zdrojového videa selhalo: " + decoder.lastError();
                    ok = false;
                }
                break;  // zdroj došel — zbylé sloty dokreslí poslední "current"
            }
            if (std::abs(static_cast<double>(lookaheadPtsMs) - sourceTimeMs) <
                std::abs(static_cast<double>(currentPtsMs) - sourceTimeMs)) {
                std::swap(current, lookahead);
                currentPtsMs = lookaheadPtsMs;
                haveLookahead = false;
            } else {
                break;
            }
        }
        if (!ok) break;

        if (av_frame_make_writable(scaledFrame) < 0 ||
            !converter.scaleToYuv420pInto(current, scaledFrame)) {
            error = "Nepodařilo se přeškálovat snímek.";
            ok = false;
            break;
        }

        scaledFrame->pts = outIdx;
        int sendRet = avcodec_send_frame(codecCtx, scaledFrame);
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

    if (frameA) av_frame_free(&frameA);
    if (frameB) av_frame_free(&frameB);
    if (scaledFrame) av_frame_free(&scaledFrame);
    if (pkt) av_packet_free(&pkt);
    VideoEncoderCommon::teardown(setup);
    VideoEncoderCommon::cleanupOnError(outputPath, error);

    return error;
}

std::string TrimExtendEncoder::verify(const std::string &path,
                                      const TrimExtendSettings &settings,
                                      int effectiveFps) {
    VideoEncoderCommon::OutputVerifySpec spec;
    spec.expectedCodec = settings.useH265 ? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264;
    // Stejný vzorec jako v encode() (expectedOutputFrames) — cílová délka
    // je z roletky (celé sekundy), takže useknutí i zaokrouhlení dají
    // totéž a délka výstupu sedí na cílovou délku přesně.
    spec.expectedFrames = std::max<int64_t>(
        1, settings.targetDurationMs * effectiveFps / 1000);
    const double expectedSeconds =
        static_cast<double>(spec.expectedFrames) / effectiveFps;
    spec.minDurationSeconds = expectedSeconds;
    spec.maxDurationSeconds = expectedSeconds;
    spec.durationMismatchMessage =
        "Délka videa neodpovídá očekávané cílové délce — soubor je pravděpodobně poškozený.";
    return VideoEncoderCommon::verifyOutput(path, spec);
}
