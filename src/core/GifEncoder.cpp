#include "GifEncoder.hpp"
#include "VideoEncoderCommon.hpp"
#include "FFmpegWrapper.hpp"
#include "FrameDecoder.hpp"
#include "FrameConverter.hpp"
#include "VideoMetadata.hpp"

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
#include <libavutil/opt.h>
}

#include <algorithm>
#include <cmath>
#include <cstdio>

using VideoEncoderCommon::avErr;
using VideoEncoderCommon::rotateYuv420pInto;

namespace {

// GIF potřebuje úplně jiný muxer/kodek/pixel formát než MP4/H.264/H.265
// (VideoEncoderCommon::setupEncoderContext), proto vlastní, o dost
// jednodušší setup jen pro tenhle jeden encoder — žádný profil/level,
// žádné +faststart, žádná kontrola rate-control voleb (GIF encoder
// bitrate/CRF nezná).
std::string setupGifEncoder(const std::string &outputPath, int width, int height,
                            int fps, VideoEncoderCommon::EncoderSetup &out) {
    AVFormatContext *fmtCtx = nullptr;
    avformat_alloc_output_context2(&fmtCtx, nullptr, "gif", outputPath.c_str());
    if (!fmtCtx) {
        return "Nepodařilo se vytvořit GIF kontejner.";
    }

    const AVCodec *codec = avcodec_find_encoder(AV_CODEC_ID_GIF);
    if (!codec) {
        avformat_free_context(fmtCtx);
        return "GIF encoder není v této sestavě FFmpeg dostupný.";
    }

    AVStream *stream = avformat_new_stream(fmtCtx, nullptr);
    if (!stream) {
        avformat_free_context(fmtCtx);
        return "Nepodařilo se vytvořit video stream.";
    }

    AVCodecContext *codecCtx = avcodec_alloc_context3(codec);
    if (!codecCtx) {
        avformat_free_context(fmtCtx);
        return "Nepodařilo se alokovat kodek.";
    }

    codecCtx->width = width;
    codecCtx->height = height;
    codecCtx->time_base = AVRational{1, fps};
    codecCtx->framerate = AVRational{fps, 1};
    codecCtx->pix_fmt = AV_PIX_FMT_RGB8;

    // 1:1 replika `-gifflags transdiff` z MP4_to_gif.py — diffing mezi
    // snímky (jen změněné pixely) místo přepisu celého snímku pokaždé.
    if (av_opt_set(codecCtx->priv_data, "gifflags", "+transdiff", 0) < 0) {
        avcodec_free_context(&codecCtx);
        avformat_free_context(fmtCtx);
        return "Nalezený GIF encoder nepodporuje nastavení gifflags.";
    }

    int ret = avcodec_open2(codecCtx, codec, nullptr);
    if (ret < 0) {
        avcodec_free_context(&codecCtx);
        avformat_free_context(fmtCtx);
        return "Nepodařilo se otevřít GIF encoder: " + avErr(ret);
    }

    avcodec_parameters_from_context(stream->codecpar, codecCtx);
    stream->time_base = codecCtx->time_base;

    out.fmtCtx = fmtCtx;
    out.codecCtx = codecCtx;
    out.stream = stream;
    return {};
}

}  // namespace

void GifEncoder::computeTargetSize(int sourceWidth, int sourceHeight,
                                   const GifSettings &settings,
                                   int &outWidth, int &outHeight) {
    // ±90° prohodí W/H zdroje ještě před výpočtem cílové velikosti — stejný
    // vzor jako VideoToH26xEncoder (swapDims/rotatedSrcW/rotatedSrcH).
    const bool swapDims = (settings.rotationDegrees == 90 || settings.rotationDegrees == -90);
    const int rotatedSrcW = swapDims ? sourceHeight : sourceWidth;
    const int rotatedSrcH = swapDims ? sourceWidth : sourceHeight;

    if (settings.maxHeight > 0 && settings.width > 0 && rotatedSrcW > 0 && rotatedSrcH > 0) {
        // Rámeček: menší ze dvou škál, poměr stran zůstává.
        const double scale = std::min(static_cast<double>(settings.width) / rotatedSrcW,
                                      static_cast<double>(settings.maxHeight) / rotatedSrcH);
        outWidth = std::max(1, static_cast<int>(std::lround(rotatedSrcW * scale)));
        outHeight = std::max(1, static_cast<int>(std::lround(rotatedSrcH * scale)));
        return;
    }

    outWidth = settings.width > 0 ? settings.width : rotatedSrcW;
    outHeight = (rotatedSrcW > 0)
        ? std::max(1, static_cast<int>(std::lround(
              static_cast<double>(outWidth) * rotatedSrcH / rotatedSrcW)))
        : 1;
    outWidth = std::max(1, outWidth);
}

std::string GifEncoder::encode(const std::string &sourcePath,
                               const GifSettings &settings,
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
    if (meta.width <= 0 || meta.height <= 0) {
        return "Neplatné zdrojové video.";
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

    int dstW = 0, dstH = 0;
    computeTargetSize(meta.width, meta.height, settings, dstW, dstH);
    if (dstW <= 0 || dstH <= 0) {
        return "Neplatný cílový rozměr GIFu.";
    }

    const int fps = settings.fps > 0 ? settings.fps : 10;

    VideoEncoderCommon::EncoderSetup setup;
    std::string error = setupGifEncoder(outputPath, dstW, dstH, fps, setup);
    if (!error.empty()) {
        return error;
    }

    // GIF nemá +faststart ani jiné mux volby, které by potřebovaly
    // AVDictionary — avio_open + write_header stačí přímo tady, není
    // důvod sdílet openAndWriteHeader() (ta natvrdo nastavuje movflags).
    if (!(setup.fmtCtx->oformat->flags & AVFMT_NOFILE)) {
        int ret = avio_open(&setup.fmtCtx->pb, outputPath.c_str(), AVIO_FLAG_WRITE);
        if (ret < 0) {
            VideoEncoderCommon::teardown(setup);
            error = "Nepodařilo se otevřít výstupní soubor: " + avErr(ret);
            VideoEncoderCommon::cleanupOnError(outputPath, error);
            return error;
        }
    }
    int headerRet = avformat_write_header(setup.fmtCtx, nullptr);
    if (headerRet < 0) {
        VideoEncoderCommon::teardown(setup);
        error = "Nepodařilo se zapsat hlavičku GIFu: " + avErr(headerRet);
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
                error = "Chyba při zápisu GIFu (možná nedostupné cílové úložiště): " + avErr(writeRet);
                av_packet_unref(pkt);
                return false;
            }
            av_packet_unref(pkt);
        }
        return true;
    };

    // Stejný current/lookahead nearest-frame vzor jako VideoToH26xEncoder
    // (jen bez cílové délky 10 s — vzorkuje se celá délka zdroje). Otočení
    // (pokud je) se dělá stejně jako tam: scale nejdřív na rozměr
    // odpovídající PŮVODNÍ (ne ještě otočené) orientaci zdroje, teprve pak
    // ruční rotace roviny YUV420P, a až nakonec převod na RGB8 pro GIF
    // encoder (ten už žádnou další změnu rozměru nedělá — srcW/H ==
    // dstW/H, jde jen o změnu pixel formátu).
    const bool swapDims = (settings.rotationDegrees == 90 || settings.rotationDegrees == -90);
    const int preRotW = swapDims ? dstH : dstW;
    const int preRotH = swapDims ? dstW : dstH;

    FrameConverter converter;
    AVFrame *frameA = av_frame_alloc();
    AVFrame *frameB = av_frame_alloc();
    AVFrame *current = frameA;
    AVFrame *lookahead = frameB;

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
    AVFrame *rgbFrame = av_frame_alloc();
    if (rgbFrame) {
        rgbFrame->format = AV_PIX_FMT_RGB8;
        rgbFrame->width = dstW;
        rgbFrame->height = dstH;
        if (av_frame_get_buffer(rgbFrame, 32) < 0) {
            av_frame_free(&rgbFrame);
        }
    }

    bool ok = (frameA && frameB && pkt && scaledFrame && rgbFrame &&
               (settings.rotationDegrees == 0 || rotatedFrame));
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

    const int64_t expectedOutputFrames = std::max<int64_t>(
        1, static_cast<int64_t>(meta.durationMs) * fps / 1000);

    bool cancelled = false;
    for (int64_t outIdx = 0; ok && outIdx < expectedOutputFrames; ++outIdx) {
        if (waitIfPaused) waitIfPaused();
        if (progress && !progress(static_cast<int>(outIdx * 100 / expectedOutputFrames))) {
            cancelled = true;
            break;
        }

        const double outputTimeMs = outIdx * 1000.0 / fps;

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
                break;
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

        AVFrame *toConvert = scaledFrame;
        if (settings.rotationDegrees != 0) {
            if (av_frame_make_writable(rotatedFrame) < 0) {
                error = "Nepodařilo se otočit snímek.";
                ok = false;
                break;
            }
            rotateYuv420pInto(scaledFrame, settings.rotationDegrees, rotatedFrame);
            toConvert = rotatedFrame;
        }

        if (av_frame_make_writable(rgbFrame) < 0 ||
            !converter.scaleToRgb8Into(toConvert, rgbFrame)) {
            error = "Nepodařilo se převést snímek na cílový formát.";
            ok = false;
            break;
        }

        rgbFrame->pts = outIdx;
        int sendRet = avcodec_send_frame(codecCtx, rgbFrame);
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
    if (rotatedFrame) av_frame_free(&rotatedFrame);
    if (rgbFrame) av_frame_free(&rgbFrame);
    if (pkt) av_packet_free(&pkt);
    VideoEncoderCommon::teardown(setup);
    VideoEncoderCommon::cleanupOnError(outputPath, error);

    return error;
}

std::string GifEncoder::verify(const std::string &path,
                               const GifSettings &settings,
                               int64_t expectedDurationMs,
                               int expectedWidth,
                               int expectedHeight) {
    VideoEncoderCommon::OutputVerifySpec spec;
    spec.expectedCodec = AV_CODEC_ID_GIF;
    spec.codecMismatchMessage = "Soubor neobsahuje očekávaný GIF kodek.";
    spec.expectedWidth = expectedWidth;
    spec.expectedHeight = expectedHeight;
    // ±1 px na výšku — dopočet výšky ze zachování poměru stran může vyjít
    // liše a encoder ho zarovnává.
    spec.heightTolerance = 1;
    spec.sizeMismatchMessage = "GIF nemá očekávané rozměry.";

    // Stejný vzorec jako v encode() (expectedOutputFrames) — musí dát
    // stejný výsledek, jinak by validní výstup neprošel ověřením. Délka
    // kontejneru se u GIF nekontroluje (demuxer ji odvozuje z delay
    // jednotlivých snímků, počet packetů ji pokrývá spolehlivěji).
    const int fps = settings.fps > 0 ? settings.fps : 10;
    spec.expectedFrames = std::max<int64_t>(1, expectedDurationMs * fps / 1000);
    spec.frameCountMismatchMessage =
        "GIF neobsahuje přesně očekávaný počet snímků — je pravděpodobně useknutý/poškozený.";
    return VideoEncoderCommon::verifyOutput(path, spec);
}
