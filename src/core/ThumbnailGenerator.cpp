#include "ThumbnailGenerator.hpp"
#include <algorithm>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
}

namespace {

// Zmenší libovolný AVFrame na YUVJ420P (formát, který mjpeg encoder očekává).
AVFrame *scaleToYuvj(const AVFrame *src, int dstW, int dstH) {
    AVFrame *dst = av_frame_alloc();
    if (!dst) return nullptr;

    dst->format = AV_PIX_FMT_YUVJ420P;
    dst->width = dstW;
    dst->height = dstH;
    if (av_frame_get_buffer(dst, 32) < 0) {
        av_frame_free(&dst);
        return nullptr;
    }

    SwsContext *sws = sws_getContext(
        src->width, src->height, (AVPixelFormat)src->format,
        dstW, dstH, AV_PIX_FMT_YUVJ420P,
        SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!sws) {
        av_frame_free(&dst);
        return nullptr;
    }

    sws_scale(sws, src->data, src->linesize, 0, src->height,
              dst->data, dst->linesize);
    sws_freeContext(sws);
    return dst;
}

// Zakóduje YUVJ420P frame do JPEG bytů přes mjpeg encoder.
std::vector<uint8_t> encodeYuvjToJpeg(AVFrame *yuvj, int quality) {
    std::vector<uint8_t> out;

    const AVCodec *enc = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
    if (!enc) return out;

    AVCodecContext *c = avcodec_alloc_context3(enc);
    if (!c) return out;

    c->pix_fmt = AV_PIX_FMT_YUVJ420P;
    c->width = yuvj->width;
    c->height = yuvj->height;
    c->time_base = AVRational{1, 25};

    // quality 0-100 → qscale 2 (nejlepší) … 31 (nejhorší)
    int qscale = 2 + static_cast<int>((100 - std::clamp(quality, 0, 100)) / 100.0 * 29);
    c->flags |= AV_CODEC_FLAG_QSCALE;
    c->global_quality = FF_QP2LAMBDA * qscale;

    if (avcodec_open2(c, enc, nullptr) < 0) {
        avcodec_free_context(&c);
        return out;
    }

    yuvj->quality = c->global_quality;

    // Pošli frame a hned flush (nullptr) — signalizuje konec streamu encoderu.
    if (avcodec_send_frame(c, yuvj) < 0) {
        avcodec_free_context(&c);
        return out;
    }
    if (avcodec_send_frame(c, nullptr) < 0) {
        avcodec_free_context(&c);
        return out;
    }

    AVPacket *pkt = av_packet_alloc();
    if (!pkt) {
        avcodec_free_context(&c);
        return out;
    }
    while (avcodec_receive_packet(c, pkt) == 0) {
        out.insert(out.end(), pkt->data, pkt->data + pkt->size);
        av_packet_unref(pkt);
    }

    av_packet_free(&pkt);
    avcodec_free_context(&c);
    return out;
}

}  // namespace

std::vector<uint8_t> ThumbnailGenerator::encodeJpeg(const FrameConverter::RgbaImage &img,
                                                     int quality) {
    if (!img.isValid()) {
        return {};
    }

    // Zabalíme RGBA data do AVFrame.
    AVFrame *src = av_frame_alloc();
    if (!src) return {};

    src->format = AV_PIX_FMT_RGBA;
    src->width = img.width;
    src->height = img.height;
    av_image_fill_arrays(src->data, src->linesize,
                         img.pixels.data(), AV_PIX_FMT_RGBA,
                         img.width, img.height, 1);

    AVFrame *yuvj = scaleToYuvj(src, img.width, img.height);
    av_frame_free(&src);  // jen wrapper, nevlastní pixel buffer

    if (!yuvj) {
        return {};
    }

    std::vector<uint8_t> jpeg = encodeYuvjToJpeg(yuvj, quality);
    av_frame_free(&yuvj);
    return jpeg;
}
