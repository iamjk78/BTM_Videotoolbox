#include "VideoMergeEncoder.hpp"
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
using VideoEncoderCommon::rotateYuv420pInto;

std::string VideoMergeEncoder::encode(const std::vector<std::string> &sourcePaths,
                                      const VideoMergeSettings &settings,
                                      const std::string &outputPath,
                                      ProgressCallback progress,
                                      PauseCallback waitIfPaused) {
    if (sourcePaths.size() < 2) {
        return "Ke spojení jsou potřeba aspoň 2 videa.";
    }
    // Zachování zvuku zatím není implementováno (Fáze F) — core nemá
    // spoléhat na to, že UI tuhle kombinaci nikdy nepošle.
    if (settings.keepAudio) {
        return "Zachování zvuku při spojování videí zatím není implementováno.";
    }

    // Referenční metadata — první zdroj určuje rozměr i fps pro celý
    // výstup, stejně jako u UI validace (VideoMergePage), která zaručuje
    // shodné rozlišení všech zdrojů ještě před spuštěním.
    VideoMetadata firstMeta;
    {
        FFmpegWrapper ffmpeg;
        try {
            ffmpeg.openFile(sourcePaths.front());
        } catch (const std::exception &e) {
            return std::string("Nepodařilo se otevřít zdrojové video: ") + e.what();
        }
        firstMeta = ffmpeg.getMetadata(false);
    }
    if (firstMeta.width <= 0 || firstMeta.height <= 0) {
        return "Neplatné zdrojové video.";
    }

    // Cílový rozměr PO otočení (co uživatel vybral/vidí v UI) — 0/0 =
    // beze změny, tj. rozměr prvního videa po otočení (±90° prohodí W/H).
    const bool swapDims = (settings.rotationDegrees == 90 || settings.rotationDegrees == -90);
    const int rotatedSrcW = swapDims ? firstMeta.height : firstMeta.width;
    const int rotatedSrcH = swapDims ? firstMeta.width : firstMeta.height;

    int dstW = settings.targetWidth > 0 ? settings.targetWidth : rotatedSrcW;
    int dstH = settings.targetHeight > 0 ? settings.targetHeight : rotatedSrcH;
    dstW -= dstW % 2;
    dstH -= dstH % 2;
    if (dstW <= 0 || dstH <= 0) {
        return "Neplatný cílový rozměr videa.";
    }

    // Scale se dělá PŘED rotací, na rozměr odpovídající zdrojové (ne ještě
    // otočené) orientaci — viz stejný komentář ve VideoToH26xEncoder.
    const int preRotW = swapDims ? dstH : dstW;
    const int preRotH = swapDims ? dstW : dstH;

    const int effectiveFps = VideoEncoderCommon::resolveEffectiveFps(firstMeta.fps, settings.targetFps);

    // Průchod přes všechny zdroje jen kvůli metadatům (levné — jen demux
    // hlaviček, žádné dekódování), PŘED vytvořením encoderu/výstupního
    // souboru: obranná kontrola rozlišení (UI tomu má zabránit dřív, ale
    // re-encode nesmí tiše pokračovat, kdyby se soubor na disku mezitím
    // změnil) a počet výstupních snímků na zdroj — součet po zdrojích, ne
    // z celkové délky najednou, ať odpovídá přesně tomu, co se v hlavní
    // smyčce níž skutečně vyrobí. Validace musí proběhnout PŘED
    // setupEncoderContext/openAndWriteHeader — jinak by chyba při
    // druhém/třetím zdroji nechala na disku torzo souboru a unikly by
    // fmtCtx/codecCtx (early return by obešel teardown/cleanupOnError).
    int64_t totalExpectedFrames = 0;
    std::vector<int64_t> perSourceExpectedFrames;
    perSourceExpectedFrames.reserve(sourcePaths.size());
    for (const std::string &path : sourcePaths) {
        FFmpegWrapper ffmpeg;
        try {
            ffmpeg.openFile(path);
        } catch (const std::exception &e) {
            return std::string("Nepodařilo se otevřít zdrojové video: ") + e.what();
        }
        const VideoMetadata meta = ffmpeg.getMetadata(false);
        if (meta.width != firstMeta.width || meta.height != firstMeta.height) {
            return "Zdrojová videa nemají shodné rozlišení — spojení nelze provést.";
        }
        if (meta.durationMs <= 0) {
            return "Nepodařilo se zjistit délku jednoho ze zdrojových videí — "
                   "soubor je pravděpodobně poškozený nebo nedokončený.";
        }
        const int64_t frames = std::max<int64_t>(1, std::llround(meta.durationMs * effectiveFps / 1000.0));
        perSourceExpectedFrames.push_back(frames);
        totalExpectedFrames += frames;
    }
    if (totalExpectedFrames <= 0) {
        totalExpectedFrames = 1;
    }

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

    // Výstupní buffery (přeškálovaný a případně otočený snímek) — alokují
    // se JEDNOU před celou vnější smyčkou přes zdroje (ne na zdroj), protože
    // cílový rozměr je napříč zdroji konstantní (rozlišení je ověřené jako
    // shodné výš). Recyklují se přes av_frame_make_writable() stejně jako
    // ve VideoToH26xEncoder — bez toho by se na každý výstupní snímek
    // alokoval nový AVFrame + pixel buffer.
    AVFrame *scaledFrame = av_frame_alloc();
    if (scaledFrame) {
        scaledFrame->format = AV_PIX_FMT_YUV420P;
        scaledFrame->width = preRotW;
        scaledFrame->height = preRotH;
        if (av_frame_get_buffer(scaledFrame, 32) < 0) {
            av_frame_free(&scaledFrame);
        }
    }
    AVFrame *rotatedFrame = nullptr;
    if (settings.rotationDegrees != 0) {
        rotatedFrame = av_frame_alloc();
        if (rotatedFrame) {
            rotatedFrame->format = AV_PIX_FMT_YUV420P;
            rotatedFrame->width = dstW;
            rotatedFrame->height = dstH;
            if (av_frame_get_buffer(rotatedFrame, 32) < 0) {
                av_frame_free(&rotatedFrame);
            }
        }
    }

    bool ok = (pkt && scaledFrame && (settings.rotationDegrees == 0 || rotatedFrame));
    if (!ok) {
        error = "Nepodařilo se alokovat frame.";
    }

    FrameConverter converter;
    AVFrame *current = ok ? av_frame_alloc() : nullptr;
    AVFrame *lookahead = ok ? av_frame_alloc() : nullptr;
    if (ok && (!current || !lookahead)) {
        error = "Nepodařilo se alokovat frame.";
        ok = false;
    }

    int64_t globalOutIdx = 0;
    bool cancelled = false;

    for (size_t srcIdx = 0; ok && srcIdx < sourcePaths.size(); ++srcIdx) {
        FFmpegWrapper ffmpeg;
        try {
            ffmpeg.openFile(sourcePaths[srcIdx]);
        } catch (const std::exception &e) {
            error = std::string("Nepodařilo se otevřít zdrojové video: ") + e.what();
            ok = false;
            break;
        }
        FrameDecoder decoder(ffmpeg);
        try {
            decoder.init();
        } catch (const std::exception &e) {
            error = std::string("Video se nepodařilo dekódovat: ") + e.what();
            ok = false;
            break;
        }

        // Nearest-frame převzorkování na cílový fps — nezávisle pro každý
        // zdroj (jeho vlastní časová osa začíná od 0), stejný current/
        // lookahead vzor jako VideoToH26xEncoder. Uvnitř jednoho zdroje se
        // buffery recyklují (o uvolnění se stará decodeNextFrame()), mezi
        // zdroji je ale čistíme explicitně — HW větev dekodéru existující
        // buffer přepisuje, takže by spoléhala na to, že mají všechny
        // zdroje shodné rozlišení. Jednou za zdroj, ne na snímek.
        av_frame_unref(current);
        av_frame_unref(lookahead);

        bool haveCurrent = decoder.decodeNextFrame(current);
        if (!haveCurrent) {
            error = "Zdrojové video neobsahuje žádné snímky.";
            ok = false;
            break;
        }
        int64_t currentPtsMs = ffmpeg.ptsToMs(current->pts);
        if (currentPtsMs < 0) currentPtsMs = 0;
        bool haveLookahead = false;
        int64_t lookaheadPtsMs = 0;

        const int64_t sourceExpectedFrames = perSourceExpectedFrames[srcIdx];

        for (int64_t i = 0; ok && i < sourceExpectedFrames; ++i, ++globalOutIdx) {
            if (waitIfPaused) waitIfPaused();
            if (progress && !progress(static_cast<int>(globalOutIdx * 100 / totalExpectedFrames))) {
                cancelled = true;
                break;
            }

            const double outputTimeMs = i * 1000.0 / effectiveFps;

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
                if (std::abs(static_cast<double>(lookaheadPtsMs) - outputTimeMs) <
                    std::abs(static_cast<double>(currentPtsMs) - outputTimeMs)) {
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
            AVFrame *toEncode = scaledFrame;
            if (settings.rotationDegrees != 0) {
                if (av_frame_make_writable(rotatedFrame) < 0) {
                    error = "Nepodařilo se otočit snímek.";
                    ok = false;
                    break;
                }
                rotateYuv420pInto(scaledFrame, settings.rotationDegrees, rotatedFrame);
                toEncode = rotatedFrame;
            }

            toEncode->pts = globalOutIdx;
            int sendRet = avcodec_send_frame(codecCtx, toEncode);
            if (sendRet < 0) {
                error = "Chyba při odeslání snímku do encoderu: " + avErr(sendRet);
                ok = false;
                break;
            }
            ok = drainPackets();
        }

        if (cancelled) {
            break;
        }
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

    if (current) av_frame_free(&current);
    if (lookahead) av_frame_free(&lookahead);
    if (scaledFrame) av_frame_free(&scaledFrame);
    if (rotatedFrame) av_frame_free(&rotatedFrame);
    if (pkt) av_packet_free(&pkt);
    VideoEncoderCommon::teardown(setup);
    VideoEncoderCommon::cleanupOnError(outputPath, error);

    return error;
}

std::string VideoMergeEncoder::verify(const std::string &path,
                                      const VideoMergeSettings &settings,
                                      const std::vector<std::string> &sourcePaths,
                                      int effectiveFps) {
    // Stejný součet po zdrojích jako v encode() — musí dát přesně stejné
    // číslo, jinak by zaokrouhlení po segmentech neshodovalo se souhrnným
    // vzorcem z jedné celkové délky.
    int64_t expectedFrames = 0;
    for (const std::string &srcPath : sourcePaths) {
        FFmpegWrapper ffmpeg;
        try {
            ffmpeg.openFile(srcPath);
        } catch (const std::exception &e) {
            return std::string("Nepodařilo se znovu otevřít zdrojové video pro ověření: ") + e.what();
        }
        const VideoMetadata meta = ffmpeg.getMetadata(false);
        expectedFrames += std::max<int64_t>(1, std::llround(meta.durationMs * effectiveFps / 1000.0));
    }
    if (expectedFrames <= 0) {
        expectedFrames = 1;
    }

    VideoEncoderCommon::OutputVerifySpec spec;
    spec.expectedCodec = settings.useH265 ? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264;
    spec.expectedFrames = expectedFrames;
    // Délka proti tomu, co encoder záměrně vyrobil (součet snímků / fps).
    const double expectedSeconds = static_cast<double>(expectedFrames) / effectiveFps;
    spec.minDurationSeconds = expectedSeconds;
    spec.maxDurationSeconds = expectedSeconds;
    spec.durationMismatchMessage =
        "Délka videa neodpovídá součtu délek zdrojů — soubor je pravděpodobně poškozený.";
    return VideoEncoderCommon::verifyOutput(path, spec);
}
