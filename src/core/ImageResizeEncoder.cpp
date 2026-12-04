#include "ImageResizeEncoder.hpp"
#include "ThumbnailGenerator.hpp"
#include "VideoEncoderCommon.hpp"
#include "PathIO.hpp"

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

#include <algorithm>

using VideoEncoderCommon::avErr;

namespace {
// Otočí RGBA obrázek o násobek 90° (Left = proti směru hodinových ručiček).
FrameConverter::RgbaImage rotateRgba(const FrameConverter::RgbaImage &src, ImageRotation rotation) {
    if (rotation == ImageRotation::None) return src;
    const int w = src.width, h = src.height;
    const bool swap = rotation != ImageRotation::Rotate180;
    FrameConverter::RgbaImage dst;
    dst.width = swap ? h : w;
    dst.height = swap ? w : h;
    dst.pixels.resize(src.pixels.size());
    const auto *in = reinterpret_cast<const uint32_t *>(src.pixels.data());
    auto *out = reinterpret_cast<uint32_t *>(dst.pixels.data());
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int dx, dy;
            switch (rotation) {
            case ImageRotation::Left:  dx = y;         dy = w - 1 - x; break;
            case ImageRotation::Right: dx = h - 1 - y; dy = x;         break;
            default:                   dx = w - 1 - x; dy = h - 1 - y; break;
            }
            out[static_cast<size_t>(dy) * dst.width + dx] = in[static_cast<size_t>(y) * w + x];
        }
    }
    return dst;
}
}  // namespace

void ImageResizeEncoder::computeTargetSize(int sourceWidth, int sourceHeight,
                                           const ImageResizeSettings &settings,
                                           int &outWidth, int &outHeight) {
    // Přesná replika JPG_picture_size_reduce.py — NE obecné "vejde se do
    // boxu" (min ze dvou škál): u obrázků na šířku s poměrem stran mezi 1
    // a targetWidth/targetHeight vznikne výška VĚTŠÍ než targetHeight
    // (např. 4:3 fotka do boxu 351×200 vyjde 351×264) — to je zamýšlené
    // chování skriptu, ne bug, musí se zachovat 1:1.
    if (settings.rotation == ImageRotation::Left || settings.rotation == ImageRotation::Right) {
        std::swap(sourceWidth, sourceHeight);  // po otočení o 90° se rozměry zdroje prohodí
    }
    const double aspectRatio = static_cast<double>(sourceWidth) / sourceHeight;
    if (aspectRatio > 1.0) {
        outWidth = settings.targetWidth;
        outHeight = static_cast<int>(settings.targetWidth / aspectRatio);
    } else {
        outHeight = settings.targetHeight;
        outWidth = static_cast<int>(settings.targetHeight * aspectRatio);
    }
    outWidth = std::max(1, outWidth);
    outHeight = std::max(1, outHeight);
}

std::string ImageResizeEncoder::encode(const FrameConverter::RgbaImage &originalImage,
                                       const ImageResizeSettings &settings,
                                       const std::string &outputPath) {
    if (!originalImage.isValid()) {
        return "Neplatný zdrojový obrázek.";
    }

    int dstW = 0, dstH = 0;
    computeTargetSize(originalImage.width, originalImage.height, settings, dstW, dstH);
    // Otočení se dělá před zmenšením (zmenšuje se už otočený obrázek).
    const FrameConverter::RgbaImage sourceImage = rotateRgba(originalImage, settings.rotation);

    // Jednorázové škálování statického obrázku — na rozdíl od
    // FrameConverter (recykluje SwsContext pro opakované volání ve
    // smyčce přes video snímky) tu stačí lokální, nekešovaný kontext.
    SwsContext *sws = sws_getContext(
        sourceImage.width, sourceImage.height, AV_PIX_FMT_RGBA,
        dstW, dstH, AV_PIX_FMT_RGBA,
        SWS_LANCZOS, nullptr, nullptr, nullptr);
    if (!sws) {
        return "Nepodařilo se vytvořit kontext pro zmenšení obrázku.";
    }

    FrameConverter::RgbaImage resized;
    resized.width = dstW;
    resized.height = dstH;
    resized.pixels.resize(static_cast<size_t>(dstW) * dstH * 4);

    const uint8_t *srcData[4] = {sourceImage.pixels.data(), nullptr, nullptr, nullptr};
    int srcLinesize[4] = {sourceImage.width * 4, 0, 0, 0};
    uint8_t *dstData[4] = {resized.pixels.data(), nullptr, nullptr, nullptr};
    int dstLinesize[4] = {dstW * 4, 0, 0, 0};

    sws_scale(sws, srcData, srcLinesize, 0, sourceImage.height, dstData, dstLinesize);
    sws_freeContext(sws);

    // Zápis do JPEG — znovupoužije ThumbnailGenerator::encodeJpeg()
    // (RGBA → YUVJ420P → mjpeg encoder), stejná výchozí kvalita jako PIL
    // bez explicitního parametru (75). Alfa kanál se při převodu na
    // YUVJ420P přirozeně zahodí — stejný efekt jako PIL convert('RGB').
    const std::vector<uint8_t> jpeg = ThumbnailGenerator::encodeJpeg(resized, /*quality=*/75);
    if (jpeg.empty()) {
        return "Nepodařilo se zakódovat JPEG.";
    }

    // Přes PathIO (avio), ne std::ofstream — ten by na Windows u cesty
    // s diakritikou soubor vůbec neotevřel (viz PathIO.hpp).
    if (!PathIO::writeFile(outputPath, jpeg.data(), jpeg.size())) {
        PathIO::removeFile(outputPath);  // ať po sobě nezůstane torzo
        return "Nepodařilo se zapsat výstupní soubor (možná nedostupné cílové úložiště).";
    }

    return {};
}

std::string ImageResizeEncoder::verify(const std::string &path, int expectedWidth, int expectedHeight) {
    AVFormatContext *fmtCtx = nullptr;
    int ret = VideoEncoderCommon::openLocalInput(&fmtCtx, path);
    if (ret < 0) {
        return "Nepodařilo se otevřít vytvořený soubor: " + avErr(ret);
    }

    ret = avformat_find_stream_info(fmtCtx, nullptr);
    if (ret < 0) {
        avformat_close_input(&fmtCtx);
        return "Soubor je poškozený (chybí informace o streamu): " + avErr(ret);
    }

    int videoStreamIndex = -1;
    for (unsigned i = 0; i < fmtCtx->nb_streams; ++i) {
        if (fmtCtx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            videoStreamIndex = static_cast<int>(i);
            break;
        }
    }
    if (videoStreamIndex < 0) {
        avformat_close_input(&fmtCtx);
        return "Soubor neobsahuje obrazová data.";
    }

    const AVCodecParameters *par = fmtCtx->streams[videoStreamIndex]->codecpar;
    if (par->codec_id != AV_CODEC_ID_MJPEG) {
        avformat_close_input(&fmtCtx);
        return "Soubor neobsahuje očekávaný JPEG kodek.";
    }
    if (par->width != expectedWidth || par->height != expectedHeight) {
        avformat_close_input(&fmtCtx);
        return "Obrázek nemá přesně očekávané rozměry.";
    }

    avformat_close_input(&fmtCtx);
    return {};
}
