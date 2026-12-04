#include "FrameConverter.hpp"
#include <cmath>
#include <chrono>
#include <cstdio>

extern "C" {
#include <libavutil/imgutils.h>
}

FrameConverter::~FrameConverter() {
    if (m_swsCtx) {
        sws_freeContext(m_swsCtx);
    }
    if (m_yuvSwsCtx) {
        sws_freeContext(m_yuvSwsCtx);
    }
    if (m_rgb8SwsCtx) {
        sws_freeContext(m_rgb8SwsCtx);
    }
}

FrameConverter::RgbaImage FrameConverter::toRgba(const AVFrame *frame) {
    if (!frame || frame->width <= 0 || frame->height <= 0) {
        return {};
    }
    return convert(frame, frame->width, frame->height);
}

void FrameConverter::toRgbaInto(const AVFrame *frame, RgbaImage &out) {
    if (!frame || frame->width <= 0 || frame->height <= 0) {
        out = {};
        return;
    }
    convertInto(frame, frame->width, frame->height, out);
}

FrameConverter::RgbaImage FrameConverter::convert(const AVFrame *frame, int dstW, int dstH) {
    RgbaImage out;
    convertInto(frame, dstW, dstH, out);
    return out;
}

void FrameConverter::convertInto(const AVFrame *frame, int dstW, int dstH, RgbaImage &out) {
    const int srcW = frame->width;
    const int srcH = frame->height;
    const int srcFmt = frame->format;

    // Cachovaný SwsContext přepočítáme jen při změně parametrů.
    if (!m_swsCtx || srcW != m_cachedSrcW || srcH != m_cachedSrcH ||
        srcFmt != m_cachedSrcFmt || dstW != m_cachedDstW || dstH != m_cachedDstH) {
        if (m_swsCtx) {
            sws_freeContext(m_swsCtx);
        }
        m_swsCtx = sws_getContext(
            srcW, srcH, (AVPixelFormat)srcFmt,
            dstW, dstH, AV_PIX_FMT_RGBA,
            SWS_BILINEAR, nullptr, nullptr, nullptr);

        m_cachedSrcW = srcW;
        m_cachedSrcH = srcH;
        m_cachedSrcFmt = srcFmt;
        m_cachedDstW = dstW;
        m_cachedDstH = dstH;
    }

    if (!m_swsCtx) {
        out = {};
        return;
    }

    // resize() nealokuje znovu, pokud už má buffer dost místa (běžný
    // případ při přehrávání — všechny snímky mají stejné rozlišení).
    // Alokace ~8 MB pole na každý snímek je řádově dražší než samotný
    // převod (naměřeno 68 ms vs 0,7 ms u FullHD), proto se recykluje.
    const size_t needed = static_cast<size_t>(dstW) * dstH * 4;
    if (out.pixels.size() != needed) {
        out.pixels.resize(needed);
    }
    out.width = dstW;
    out.height = dstH;

    uint8_t *dstData[4] = { out.pixels.data(), nullptr, nullptr, nullptr };
    int dstLinesize[4] = { dstW * 4, 0, 0, 0 };

    sws_scale(m_swsCtx,
              frame->data, frame->linesize, 0, srcH,
              dstData, dstLinesize);
}

bool FrameConverter::scaleToYuv420pInto(const AVFrame *frame, AVFrame *dst) {
    if (!frame || !dst || dst->width <= 0 || dst->height <= 0) {
        return false;
    }
    const int srcW = frame->width;
    const int srcH = frame->height;
    const int srcFmt = frame->format;
    const int dstW = dst->width;
    const int dstH = dst->height;

    if (!m_yuvSwsCtx || srcW != m_yuvCachedSrcW || srcH != m_yuvCachedSrcH ||
        srcFmt != m_yuvCachedSrcFmt || dstW != m_yuvCachedDstW || dstH != m_yuvCachedDstH) {
        if (m_yuvSwsCtx) {
            sws_freeContext(m_yuvSwsCtx);
        }
        m_yuvSwsCtx = sws_getContext(
            srcW, srcH, (AVPixelFormat)srcFmt,
            dstW, dstH, AV_PIX_FMT_YUV420P,
            SWS_LANCZOS, nullptr, nullptr, nullptr);

        m_yuvCachedSrcW = srcW;
        m_yuvCachedSrcH = srcH;
        m_yuvCachedSrcFmt = srcFmt;
        m_yuvCachedDstW = dstW;
        m_yuvCachedDstH = dstH;
    }

    if (!m_yuvSwsCtx) {
        return false;
    }

    sws_scale(m_yuvSwsCtx, frame->data, frame->linesize, 0, srcH, dst->data, dst->linesize);
    return true;
}

bool FrameConverter::scaleToRgb8Into(const AVFrame *frame, AVFrame *dst) {
    if (!frame || !dst || dst->width <= 0 || dst->height <= 0) {
        return false;
    }
    const int srcW = frame->width;
    const int srcH = frame->height;
    const int srcFmt = frame->format;
    const int dstW = dst->width;
    const int dstH = dst->height;

    if (!m_rgb8SwsCtx || srcW != m_rgb8CachedSrcW || srcH != m_rgb8CachedSrcH ||
        srcFmt != m_rgb8CachedSrcFmt || dstW != m_rgb8CachedDstW || dstH != m_rgb8CachedDstH) {
        if (m_rgb8SwsCtx) {
            sws_freeContext(m_rgb8SwsCtx);
        }
        m_rgb8SwsCtx = sws_getContext(
            srcW, srcH, (AVPixelFormat)srcFmt,
            dstW, dstH, AV_PIX_FMT_RGB8,
            SWS_LANCZOS, nullptr, nullptr, nullptr);

        m_rgb8CachedSrcW = srcW;
        m_rgb8CachedSrcH = srcH;
        m_rgb8CachedSrcFmt = srcFmt;
        m_rgb8CachedDstW = dstW;
        m_rgb8CachedDstH = dstH;
    }

    if (!m_rgb8SwsCtx) {
        return false;
    }

    sws_scale(m_rgb8SwsCtx, frame->data, frame->linesize, 0, srcH, dst->data, dst->linesize);
    return true;
}

void FrameConverter::highlightWith(RgbaImage &left, const RgbaImage &right,
                                   uint8_t r, uint8_t g, uint8_t b, int diffThreshold) {
    if (!left.isValid() || !right.isValid() ||
        left.width != right.width || left.height != right.height) {
        return;
    }

    const int thresholdSq = diffThreshold * diffThreshold;
    for (size_t i = 0; i < left.pixels.size(); i += 4) {
        uint8_t *pL = &left.pixels[i];
        const uint8_t *pR = &right.pixels[i];

        // Euklidovská squared vzdálenost v RGB (vyhneme se sqrt)
        int dr = static_cast<int>(pL[0]) - static_cast<int>(pR[0]);
        int dg = static_cast<int>(pL[1]) - static_cast<int>(pR[1]);
        int db = static_cast<int>(pL[2]) - static_cast<int>(pR[2]);

        int distSq = dr * dr + dg * dg + db * db;

        if (distSq > thresholdSq) {
            pL[0] = r;
            pL[1] = g;
            pL[2] = b;
            pL[3] = 255;
        }
    }
}

void FrameConverter::highlightDifferences(RgbaImage &left, const RgbaImage &right, int diffThreshold) {
    highlightWith(left, right, 255, 0, 0, diffThreshold);  // čistě červená
}

void FrameConverter::highlightDifferencesGray(RgbaImage &left, const RgbaImage &right, int diffThreshold) {
    highlightWith(left, right, 64, 64, 64, diffThreshold);  // tmavě šedá
}
