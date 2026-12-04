#include "VideoHoverPreview.hpp"
#include "PlatformThreadGuard.hpp"
#include "../core/FFmpegWrapper.hpp"
#include "../core/FrameDecoder.hpp"

extern "C" {
#include <libavutil/frame.h>
#include <libswscale/swscale.h>
}

#include <QElapsedTimer>
#include <algorithm>

VideoHoverPreview::VideoHoverPreview(const QString &path, QSize frameSize, QObject *parent)
    : QThread(parent), m_path(path), m_size(frameSize)
{
}

void VideoHoverPreview::run() {
    // HW dekódování na macOS volá Cocoa/VideoToolbox — vlákno potřebuje autorelease pool.
    PlatformThreadGuard threadGuard;

    AVFrame *frame = nullptr;
    SwsContext *sws = nullptr;
    try {
        FFmpegWrapper ffmpeg;
        ffmpeg.openFile(m_path.toStdString());
        FrameDecoder decoder(ffmpeg);
        decoder.init();
        frame = av_frame_alloc();
        if (!frame) return;

        QElapsedTimer clock;
        clock.start();
        int64_t firstPtsMs = -1;

        while (!m_stop && decoder.decodeNextFrame(frame)) {
            const int64_t ptsMs = ffmpeg.ptsToMs(frame->pts);
            if (ptsMs >= 0) {
                if (firstPtsMs < 0) firstPtsMs = ptsMs;
                // Přehrávání v reálném čase — čekání po malých krocích, ať stop() zabere hned.
                while (!m_stop && clock.elapsed() < ptsMs - firstPtsMs) {
                    msleep(std::min<qint64>(5, ptsMs - firstPtsMs - clock.elapsed()));
                }
                if (m_stop) break;
            }

            sws = sws_getCachedContext(sws, frame->width, frame->height,
                                       static_cast<AVPixelFormat>(frame->format),
                                       m_size.width(), m_size.height(), AV_PIX_FMT_RGBA,
                                       SWS_BILINEAR, nullptr, nullptr, nullptr);
            if (!sws) break;

            QImage image(m_size, QImage::Format_RGBA8888);
            uint8_t *dst[4] = {image.bits(), nullptr, nullptr, nullptr};
            int dstStride[4] = {static_cast<int>(image.bytesPerLine()), 0, 0, 0};
            sws_scale(sws, frame->data, frame->linesize, 0, frame->height, dst, dstStride);
            emit frameReady(image);
        }
    } catch (const std::exception &) {
        // Náhled je jen doplněk — chyba dekódování ho tiše ukončí.
    }
    if (sws) sws_freeContext(sws);
    if (frame) av_frame_free(&frame);
}
