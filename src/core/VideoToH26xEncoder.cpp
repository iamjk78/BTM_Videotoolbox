#include "VideoToH26xEncoder.hpp"
#include "VideoEncoderCommon.hpp"
#include "FFmpegWrapper.hpp"
#include "FrameDecoder.hpp"
#include "VideoMetadata.hpp"
#include "PathIO.hpp"

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
#include <libavutil/opt.h>
}

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>

using VideoEncoderCommon::avErr;

using VideoEncoderCommon::rotateYuv420pInto;

namespace {

// Cesta pro dočasný stats soubor 2-pass ABR (viz VideoToH26xSettings::
// twoPassAbr) — stejný vzor jako ImageToVideoEncoder::makeStatsPath():
// systémový temp adresář s čistě ASCII názvem, protože x264/x265 si tenhle
// soubor otevírají vlastním interním fopen() mimo FFmpeg avio.
std::string makeStatsPath() {
    return PathIO::makeTempFilePath("btm_videotoh26x_", ".pass1.log");
}

}  // namespace

int VideoToH26xEncoder::resolveEffectiveFps(double sourceFps, int targetFps) {
    return VideoEncoderCommon::resolveEffectiveFps(sourceFps, targetFps);
}

int64_t VideoToH26xEncoder::outputDurationMs(const VideoToH26xSettings &settings,
                                             int64_t sourceDurationMs) {
    if (settings.targetDurationMs <= 0) {
        return sourceDurationMs;
    }
    return settings.stretchToTarget ? settings.targetDurationMs
                                    : std::min<int64_t>(settings.targetDurationMs, sourceDurationMs);
}

std::string VideoToH26xEncoder::encode(const std::string &sourcePath,
                                       const VideoToH26xSettings &settings,
                                       const std::string &outputPath,
                                       ProgressCallback progress,
                                       PauseCallback waitIfPaused) {
    // Pozn.: PlatformThreadGuard (autorelease pool na macOS, viz
    // VideoOpenWorker) je app-vrstva (Objective-C++) — volající
    // (VideoToH26xWorker::run(), src/app/) ho obaluje kolem tohohle
    // volání, core na app vrstvě záměrně nezávisí.
    //
    // Tahle instance slouží jen ke čtení metadat a (případně) zdrojové audio
    // stopy — samotné dekódování obrazu běží v runPass() níž ve VLASTNÍ,
    // nezávislé instanci, protože 2-pass ABR (settings.twoPassAbr) potřebuje
    // zdroj dekódovat dvakrát od začátku (1. průchod sbírá statistiky,
    // 2. průchod zapisuje), ne donekonečna přetáčet jeden handle.
    FFmpegWrapper ffmpegProbe;
    try {
        ffmpegProbe.openFile(sourcePath);
    } catch (const std::exception &e) {
        return std::string("Nepodařilo se otevřít zdrojové video: ") + e.what();
    }

    const VideoMetadata meta = ffmpegProbe.getMetadata(false);
    if (meta.width <= 0 || meta.height <= 0) {
        return "Neplatné zdrojové video.";
    }
    // Bez známé délky nelze spočítat, kolik snímků se má vyrobit — dřív by
    // se tiše vytvořilo jednosnímkové video. Explicitní chyba je lepší než
    // useknutý výstup; u nepoškozených MP4/MOV/MKV je délka vždy uvedená.
    if (meta.durationMs <= 0) {
        return "Nepodařilo se zjistit délku zdrojového videa — soubor je "
               "pravděpodobně poškozený nebo nedokončený.";
    }

    // Cílový rozměr PO otočení (co uživatel vybral/vidí v UI) — 0/0 =
    // beze změny, tj. zdrojový rozměr po otočení (±90° prohodí W/H).
    const bool swapDims = (settings.rotationDegrees == 90 || settings.rotationDegrees == -90);
    const int rotatedSrcW = swapDims ? meta.height : meta.width;
    const int rotatedSrcH = swapDims ? meta.width : meta.height;

    int dstW = settings.targetWidth > 0 ? settings.targetWidth : rotatedSrcW;
    int dstH = settings.targetHeight > 0 ? settings.targetHeight : rotatedSrcH;
    dstW -= dstW % 2;
    dstH -= dstH % 2;
    if (dstW <= 0 || dstH <= 0) {
        return "Neplatný cílový rozměr videa.";
    }

    // Scale se dělá PŘED rotací, na rozměr odpovídající zdrojové (ne ještě
    // otočené) orientaci — sjednotí libovolný zdrojový pixel formát (HW
    // dekodér nemusí vracet YUV420P) na YUV420P přes scaleToYuv420p(),
    // teprve pak je bezpečné dělat ruční rotaci rovin.
    const int preRotW = swapDims ? dstH : dstW;
    const int preRotH = swapDims ? dstW : dstH;

    const int effectiveFps = resolveEffectiveFps(meta.fps, settings.targetFps);

    // Zaokrouhlit na nejbližší celé číslo, ne useknout — meta.durationMs je
    // sám o sobě už zaokrouhlený/uříznutý ze skutečné (necelé) délky zdroje
    // (viz FFmpegWrapper::getMetadata), takže useknutí by tu chybu ještě
    // znásobilo a systematicky vyrábělo o snímek méně, než kolik jich zdroj
    // skutečně má — verify() níž pak takový (validní) výstup odmítne jako
    // poškozený, protože jeho délka nesedí na 1 ms přesně se zdrojem.
    const int64_t outputDurationMs = VideoToH26xEncoder::outputDurationMs(settings, meta.durationMs);
    const int64_t expectedOutputFrames = std::max<int64_t>(
        1, static_cast<int64_t>(std::llround(static_cast<double>(outputDurationMs) * effectiveFps / 1000.0)));

    // Poměr čas zdroje / čas výstupu: 1 = beze změny rychlosti, >1 zrychlení
    // (zdroj je delší než cíl), <1 zpomalení.
    const double sourceTimePerOutputTime =
        (settings.stretchToTarget && settings.targetDurationMs > 0)
            ? static_cast<double>(meta.durationMs) / settings.targetDurationMs
            : 1.0;

    // Jeden běh dekódovacím+přeškálovacím+enkódovacím pipeline od začátku
    // zdroje do konce — sdílený jediným i 2-pass ABR průchodem (ten jen
    // volá tuhle lambdu dvakrát, pokaždé s čerstvě otevřeným zdrojem).
    // fmtCtxOrNull == nullptr → packety se po enkódování zahazují (1.
    // průchod 2-pass ABR jen sbírá rate-control statistiky, nic nezapisuje).
    auto runPass = [&](AVCodecContext *codecCtx, AVFormatContext *fmtCtxOrNull,
                       AVStream *streamOrNull, int progressBase, int progressSpan,
                       std::string &err) -> bool {
        FFmpegWrapper ffmpeg;
        try {
            ffmpeg.openFile(sourcePath);
        } catch (const std::exception &e) {
            err = std::string("Nepodařilo se otevřít zdrojové video: ") + e.what();
            return false;
        }
        FrameDecoder decoder(ffmpeg);
        try {
            decoder.init();
        } catch (const std::exception &e) {
            err = std::string("Video se nepodařilo dekódovat: ") + e.what();
            return false;
        }

        AVPacket *pkt = av_packet_alloc();

        auto drainPackets = [&]() -> bool {
            while (true) {
                int recvRet = avcodec_receive_packet(codecCtx, pkt);
                if (recvRet == AVERROR(EAGAIN) || recvRet == AVERROR_EOF) {
                    break;
                }
                if (recvRet < 0) {
                    err = "Chyba při enkódování: " + avErr(recvRet);
                    return false;
                }
                if (fmtCtxOrNull) {
                    av_packet_rescale_ts(pkt, codecCtx->time_base, streamOrNull->time_base);
                    pkt->duration = av_rescale_q(1, codecCtx->time_base, streamOrNull->time_base);
                    pkt->stream_index = streamOrNull->index;
                    int writeRet = av_interleaved_write_frame(fmtCtxOrNull, pkt);
                    if (writeRet < 0) {
                        err = "Chyba při zápisu videa (možná nedostupné cílové úložiště): " + avErr(writeRet);
                        av_packet_unref(pkt);
                        return false;
                    }
                }
                av_packet_unref(pkt);
            }
            return true;
        };

        // Nearest-frame převzorkování na cílový fps — zvládá beze změny (fps ≈
        // zdrojový), zpomalení (fps < zdrojový, snímky se zahazují) i zrychlení
        // (fps > zdrojový, snímky se duplikují), bez plné temporální interpolace.
        // "current" je vždy nejbližší zatím dekódovaný zdrojový snímek danému
        // výstupnímu slotu; "lookahead" se dekóduje dopředu a prohodí s
        // "current", jakmile je časově blíž — oba buffery se jen znovu a znovu
        // přepisují (žádná alokace na snímek).
        FrameConverter converter;
        AVFrame *frameA = av_frame_alloc();
        AVFrame *frameB = av_frame_alloc();
        AVFrame *current = frameA;
        AVFrame *lookahead = frameB;

        // Výstupní buffery (přeškálovaný a případně otočený snímek) se alokují
        // JEDNOU před smyčkou a pak jen recyklují přes av_frame_make_writable()
        // — ta je bezpečná i s encoderovým B-frame reorderingem (pokud encoder
        // pořád drží referenci na starší snímek, make_writable transparentně
        // klonuje; jinak buffer jen přepíše). Bez toho by se na každý výstupní
        // snímek alokoval nový AVFrame + ~3-12 MB pixel buffer (stejná třída
        // bugu jako u přehrávání/porovnání — viz FrameConverter::toRgbaInto()).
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

        bool ok = (frameA && frameB && pkt && scaledFrame &&
                   (settings.rotationDegrees == 0 || rotatedFrame));
        if (!ok) {
            err = "Nepodařilo se alokovat frame.";
        }

        bool haveCurrent = ok && decoder.decodeNextFrame(current);
        if (ok && !haveCurrent) {
            err = "Zdrojové video neobsahuje žádné snímky.";
            ok = false;
        }
        int64_t currentPtsMs = haveCurrent ? ffmpeg.ptsToMs(current->pts) : 0;
        bool haveLookahead = false;
        int64_t lookaheadPtsMs = 0;

        bool cancelled = false;
        for (int64_t outIdx = 0; ok && outIdx < expectedOutputFrames; ++outIdx) {
            if (waitIfPaused) waitIfPaused();
            if (progress) {
                const int percent = static_cast<int>(outIdx * 100 / expectedOutputFrames);
                if (!progress(progressBase + percent * progressSpan / 100)) {
                    cancelled = true;
                    break;
                }
            }

            const double outputTimeMs = outIdx * 1000.0 / effectiveFps * sourceTimePerOutputTime;

            while (true) {
                if (!haveLookahead) {
                    haveLookahead = decoder.decodeNextFrame(lookahead);
                    if (haveLookahead) {
                        lookaheadPtsMs = ffmpeg.ptsToMs(lookahead->pts);
                    }
                }
                if (!haveLookahead) {
                    if (decoder.hadError()) {
                        err = "Čtení nebo dekódování zdrojového videa selhalo: " + decoder.lastError();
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
                err = "Nepodařilo se přeškálovat snímek.";
                ok = false;
                break;
            }
            AVFrame *toEncode = scaledFrame;
            if (settings.rotationDegrees != 0) {
                if (av_frame_make_writable(rotatedFrame) < 0) {
                    err = "Nepodařilo se otočit snímek.";
                    ok = false;
                    break;
                }
                rotateYuv420pInto(scaledFrame, settings.rotationDegrees, rotatedFrame);
                toEncode = rotatedFrame;
            }

            toEncode->pts = outIdx;
            int sendRet = avcodec_send_frame(codecCtx, toEncode);
            if (sendRet < 0) {
                err = "Chyba při odeslání snímku do encoderu: " + avErr(sendRet);
                ok = false;
                break;
            }
            ok = drainPackets();
        }

        if (cancelled) {
            err = "Zrušeno uživatelem.";
            ok = false;
        }

        if (ok) {
            avcodec_send_frame(codecCtx, nullptr);  // flush
            ok = drainPackets();
        }

        if (frameA) av_frame_free(&frameA);
        if (frameB) av_frame_free(&frameB);
        if (scaledFrame) av_frame_free(&scaledFrame);
        if (rotatedFrame) av_frame_free(&rotatedFrame);
        if (pkt) av_packet_free(&pkt);

        return ok;
    };

    // Dokončí zadaný (už otevřený/avcodec_open2'nutý) encoder setup: audio
    // passthrough, hlavička, video (přes runPass), zvuková stopa, trailer,
    // teardown — stejný závěr pro jediný průchod (CRF) i 2. průchod 2-pass
    // ABR, liší se jen ve vstupním `setup` a v rozsahu postupu.
    auto finishWithSetup = [&](VideoEncoderCommon::EncoderSetup &setup,
                               int progressBase, int progressSpan) -> std::string {
        std::string err;

        // Volitelný audio passthrough (stream copy, beze změny kodeku/kvality)
        // — audio stream musí existovat PŘED avformat_write_header(), muxer
        // hlavičku zapisuje pro všechny streamy najednou.
        AVStream *audioOutStream = nullptr;
        if (settings.keepAudio && settings.targetDurationMs == 0) {
            if (AVStream *audioSrcStream = ffmpegProbe.getAudioStream()) {
                audioOutStream = avformat_new_stream(setup.fmtCtx, nullptr);
                if (!audioOutStream) {
                    VideoEncoderCommon::teardown(setup);
                    return "Nepodařilo se vytvořit audio stream.";
                }
                avcodec_parameters_copy(audioOutStream->codecpar, audioSrcStream->codecpar);
                audioOutStream->codecpar->codec_tag = 0;  // ať muxer zvolí tag sám podle cílového kontejneru
                audioOutStream->time_base = audioSrcStream->time_base;
            }
        }

        err = VideoEncoderCommon::openAndWriteHeader(setup, outputPath);
        if (!err.empty()) {
            VideoEncoderCommon::teardown(setup);
            VideoEncoderCommon::cleanupOnError(outputPath, err);
            return err;
        }

        bool ok = runPass(setup.codecCtx, setup.fmtCtx, setup.stream, progressBase, progressSpan, err);

        // Audio passthrough (stream copy) — až PO dokončení video stopy, ale
        // před trailerem. Nezávislé druhé otevření zdroje: hlavní dekodér
        // výš už soubor přečetl sekvenčně od začátku do konce a audio pakety
        // cestou zahodil (FrameDecoder čte jen video stream), takže je nejde
        // "získat zpět" ze stejného souborového handle.
        if (ok && audioOutStream) {
            FFmpegWrapper audioSource;
            try {
                audioSource.openFile(sourcePath);
                const int audioSrcIdx = audioSource.getAudioStreamIndex();
                AVStream *audioSrcStream = audioSource.getAudioStream();
                if (audioSrcIdx >= 0 && audioSrcStream) {
                    // Výstupní video je nulové (FFmpegWrapper::ptsToMs odečítá
                    // start_time video streamu, výstupní pts = index snímku),
                    // zvuk se musí posunout o stejný offset — jinak u zdrojů
                    // s nenulovým start_time (.ts/.m2ts/AVCHD) zvuk o ten
                    // offset zaostává a kontejner je delší než video.
                    int64_t audioOffset = 0;
                    if (const AVStream *videoSrcStream = audioSource.getVideoStream();
                        videoSrcStream && videoSrcStream->start_time != AV_NOPTS_VALUE) {
                        audioOffset = av_rescale_q(videoSrcStream->start_time, videoSrcStream->time_base,
                                                   audioSrcStream->time_base);
                    }
                    AVPacket *audioPkt = av_packet_alloc();
                    while (audioPkt && audioSource.readNextPacket(audioPkt)) {
                        if (audioPkt->stream_index == audioSrcIdx) {
                            if (audioPkt->pts != AV_NOPTS_VALUE) audioPkt->pts -= audioOffset;
                            if (audioPkt->dts != AV_NOPTS_VALUE) audioPkt->dts -= audioOffset;
                            // Zahodí se zvuk před začátkem videa. Výjimkou je jen AAC priming
                            // paket (nese skip_samples, typicky pts=-1024) — ten zůstává,
                            // mov/mp4 muxer jeho záporný začátek zapíše přes edit list
                            // (stejně jako `ffmpeg -c copy`). Běžný zvuk se zápornými časy
                            // by se spoléhal na edit list, který některé přehrávače ignorují.
                            const int64_t ref = audioPkt->pts != AV_NOPTS_VALUE ? audioPkt->pts : audioPkt->dts;
                            const int64_t end = ref == AV_NOPTS_VALUE
                                                    ? 0
                                                    : ref + (audioPkt->duration > 0 ? audioPkt->duration : 1);
                            const bool priming = av_packet_get_side_data(audioPkt, AV_PKT_DATA_SKIP_SAMPLES, nullptr) != nullptr;
                            if (ref != AV_NOPTS_VALUE && (end < 0 || (ref < 0 && !priming))) {
                                av_packet_unref(audioPkt);
                                continue;
                            }
                            av_packet_rescale_ts(audioPkt, audioSrcStream->time_base, audioOutStream->time_base);
                            audioPkt->stream_index = audioOutStream->index;
                            if (av_interleaved_write_frame(setup.fmtCtx, audioPkt) < 0) {
                                av_packet_unref(audioPkt);
                                break;  // chyba zápisu zvuku nemá shodit celé (jinak hotové) video
                            }
                        }
                        av_packet_unref(audioPkt);
                    }
                    av_packet_free(&audioPkt);
                }
            } catch (const std::exception &) {
                // Zdroj se pro zvuk nepodařilo znovu otevřít — video zůstává
                // v pořádku, jen bez zvukové stopy.
            }
        }

        if (ok) {
            av_write_trailer(setup.fmtCtx);
        }

        VideoEncoderCommon::teardown(setup);
        VideoEncoderCommon::cleanupOnError(outputPath, err);
        return err;
    };

    if (settings.twoPassAbr) {
        // U opakovaného/téměř opakovaného obsahu (Obrázek na video) hraje
        // CRF na Raspberry Pi/omxplayer jen z části — viz komentář u
        // VideoToH26xSettings::twoPassAbr. Stejný 2-pass princip jako
        // ImageToVideoEncoder::encode() (H.265), jen zdroj je tu skutečné
        // video (MPEG-2 mezikrok), ne jeden snímek v paměti — proto 1.
        // průchod níž znovu dekóduje celý zdroj přes runPass() se
        // zahazováním packetů, až 2. průchod je skutečný zápis.
        const AVCodec *codec =
            avcodec_find_encoder_by_name(settings.useH265 ? "libx265" : "libx264");
        if (!codec) {
            return settings.useH265
                       ? "H.265 encoder (libx265) není v této sestavě FFmpeg dostupný."
                       : "H.264 encoder (libx264) není v této sestavě FFmpeg dostupný.";
        }

        const std::string statsPath = makeStatsPath();
        auto cleanupStats = [&]() {
            VideoEncoderCommon::removeTwoPassStats(statsPath);
        };

        AVCodecContext *pass1 = avcodec_alloc_context3(codec);
        if (!pass1) {
            cleanupStats();
            return "Nepodařilo se alokovat kodek (1. průchod).";
        }
        pass1->width = dstW;
        pass1->height = dstH;
        pass1->time_base = AVRational{1, effectiveFps};
        pass1->framerate = AVRational{effectiveFps, 1};
        pass1->pix_fmt = AV_PIX_FMT_YUV420P;
        pass1->bit_rate = settings.bitrateBps;
        // Rate control, profil/level, GOP i omezení B-snímků MUSÍ být shodné
        // s 2. průchodem (setupEncoderContext volaný níž) — jinak by
        // statistiky z 1. průchodu odpovídaly jinému rozvržení bitů, než
        // jaké 2. průchod skutečně zapíše. Hodnoty maxrate/bufsize stejné
        // jako dnešní CRF (bitrate / 2× bitrate), ne fixní pár pro H.265 —
        // viz komentář u setupEncoderContext().
        pass1->rc_max_rate = settings.bitrateBps;
        pass1->rc_buffer_size = static_cast<int64_t>(settings.bitrateBps) * 2;
        pass1->gop_size = effectiveFps;  // 1 sekunda — stejně jako shortGop u 2. průchodu
        pass1->max_b_frames = 2;
        if (settings.useH265) {
            pass1->profile = AV_PROFILE_HEVC_MAIN;
            pass1->level = VideoEncoderCommon::computeHevcLevel(dstW, dstH, effectiveFps);
        } else {
            pass1->profile = AV_PROFILE_H264_HIGH;
            pass1->level = VideoEncoderCommon::computeH264Level(dstW, dstH, effectiveFps);
        }
        // Jedno vlákno kvůli REPRODUKOVATELNOSTI — viz ImageToVideoEncoder::
        // encode() pro detailní vysvětlení, proč je to tu nutné, ne jen
        // doporučené (ovlivňuje, jestli video na Raspberry dohraje do konce).
        pass1->thread_count = 1;
        pass1->flags |= AV_CODEC_FLAG_PASS1;
        av_opt_set(pass1->priv_data, "preset", "veryslow", 0);
        const std::string statsError =
            VideoEncoderCommon::applyTwoPassStats(pass1, settings.useH265, statsPath);
        if (!statsError.empty()) {
            avcodec_free_context(&pass1);
            cleanupStats();
            return statsError;
        }
        if (settings.useH265) {
            av_opt_set(pass1->priv_data, "x265-params", "b-pyramid=0", 0);
        } else {
            av_opt_set(pass1->priv_data, "b-pyramid", "none", 0);
        }
        if (avcodec_open2(pass1, codec, nullptr) < 0) {
            avcodec_free_context(&pass1);
            cleanupStats();
            return "Nepodařilo se otevřít encoder pro první průchod (2-pass).";
        }

        std::string error;
        const bool pass1Ok = runPass(pass1, nullptr, nullptr, 0, 50, error);
        avcodec_free_context(&pass1);
        if (!pass1Ok) {
            // outputPath se v 1. průchodu ještě neotevřel — nemazat ho.
            cleanupStats();
            return error;
        }

        VideoEncoderCommon::EncoderSetup setup;
        error = VideoEncoderCommon::setupEncoderContext(
            outputPath, settings.useH265, dstW, dstH, effectiveFps, settings.bitrateBps, setup,
            &statsPath, /*shortGop=*/true, "veryslow", /*threadCount=*/0,
            /*limitBFrames=*/true, /*abrMaxRateBps=*/settings.bitrateBps,
            /*abrBufferSizeBps=*/static_cast<int64_t>(settings.bitrateBps) * 2);
        if (!error.empty()) {
            cleanupStats();
            return error;
        }

        error = finishWithSetup(setup, 50, 50);
        cleanupStats();
        return error;
    }

    // --- Jediný průchod (CRF) — beze změny proti dřívějšímu chování.
    VideoEncoderCommon::EncoderSetup setup;
    std::string error = VideoEncoderCommon::setupEncoderContext(
        outputPath, settings.useH265, dstW, dstH, effectiveFps, settings.bitrateBps, setup);
    if (!error.empty()) {
        return error;
    }
    return finishWithSetup(setup, 0, 100);
}

std::string VideoToH26xEncoder::verify(const std::string &path,
                                       const VideoToH26xSettings &settings,
                                       int64_t expectedDurationMs,
                                       int effectiveFps) {
    VideoEncoderCommon::OutputVerifySpec spec;
    spec.expectedCodec = settings.useH265 ? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264;

    // Stejné zaokrouhlení jako v encode() (expectedOutputFrames) — musí dát
    // stejný výsledek, jinak by validní výstup neprošel ověřením.
    spec.expectedFrames = std::max<int64_t>(
        1, static_cast<int64_t>(std::llround(static_cast<double>(expectedDurationMs) * effectiveFps / 1000.0)));

    // Délka se ověřuje proti tomu, co encoder záměrně vyrobil (počet snímků
    // / fps), NE proti syrové délce zdroje — ta je libovolné číslo (typicky
    // ji natahuje zvuková stopa) a na mřížku snímků nesedí, takže by se tu
    // validní výstup falešně hlásil jako poškozený (odchylka až půl snímkové
    // periody, u 25 fps 20 ms). Se zachovaným zvukem smí být kontejner delší
    // než video stopa — až po délku zdroje (audio se kopíruje celé).
    if (expectedDurationMs > 0) {
        const double videoSeconds = static_cast<double>(spec.expectedFrames) / effectiveFps;
        spec.minDurationSeconds = videoSeconds;
        spec.maxDurationSeconds = std::max(videoSeconds, expectedDurationMs / 1000.0);
        spec.durationMismatchMessage =
            "Délka videa neodpovídá zdroji — soubor je pravděpodobně poškozený.";
    }
    return VideoEncoderCommon::verifyOutput(path, spec);
}
