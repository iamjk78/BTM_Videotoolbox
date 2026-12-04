#include "MediaProbe.hpp"
#include <memory>
#include "VideoPlayerWidget.hpp"
#include "../core/FFmpegWrapper.hpp"
#include "../core/FrameConverter.hpp"
#include "../core/FrameDecoder.hpp"
#include "../core/VideoMetadata.hpp"
#include <QFileInfo>
#include <QImageReader>
#include <cmath>

QString formatSeconds(qint64 ms) {
    const double seconds = ms / 1000.0;
    return (std::abs(seconds - std::round(seconds)) < 0.05)
        ? QString::number(static_cast<int>(std::lround(seconds)))
        : QString::number(seconds, 'f', 1).replace('.', ',');
}

namespace {
MediaInfo probeImage(const QString &path, QString &error) {
    MediaInfo info;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    if (image.isNull()) {
        error = reader.errorString();
        return info;
    }
    info.thumbnail = image.scaled(kProbeThumbBox, kProbeThumbBox, Qt::KeepAspectRatio,
                                  Qt::SmoothTransformation);
    info.summary = QString("%1\n%2×%3, obrázek")
        .arg(QFileInfo(path).fileName()).arg(image.width()).arg(image.height());
    info.width = image.width();
    info.height = image.height();
    info.durationMs = kImageDurationMs;
    info.isVideo = false;
    return info;
}

MediaInfo probeVideo(const QString &path, QString &error) {
    MediaInfo info;
    try {
        FFmpegWrapper ffmpeg;
        ffmpeg.openFile(path.toStdString());
        const VideoMetadata meta = ffmpeg.getMetadata(false);

        // První snímek na náhled — softwarové dekódování, ať se nezakládá HW
        // kontext (a nepotřebuje autorelease pool) kvůli jediné miniatuře.
        FrameDecoder decoder(ffmpeg);
        decoder.init(false);
        // unique_ptr — výjimka z dekódování/převodu by jinak frame nechala uniknout
        auto frameDeleter = [](AVFrame *f) { av_frame_free(&f); };
        std::unique_ptr<AVFrame, decltype(frameDeleter)> frame(av_frame_alloc(), frameDeleter);
        FrameConverter converter;
        if (frame && decoder.decodeNextFrame(frame.get())) {
            const FrameConverter::RgbaImage rgba = converter.toRgba(frame.get());
            if (rgba.isValid()) {
                const QImage image(rgba.pixels.data(), rgba.width, rgba.height, rgba.width * 4,
                                   QImage::Format_RGBA8888);
                info.thumbnail = image.scaled(kProbeThumbBox, kProbeThumbBox, Qt::KeepAspectRatio,
                                              Qt::SmoothTransformation);
            }
        }

        info.summary = QString("%1\n%2×%3, %4 s")
            .arg(QFileInfo(path).fileName()).arg(meta.width).arg(meta.height)
            .arg(formatSeconds(meta.durationMs));
        info.width = meta.width;
        info.height = meta.height;
        info.durationMs = meta.durationMs;
        info.isVideo = true;
    } catch (const std::exception &e) {
        error = e.what();
    }
    return info;
}
}

MediaInfo probeMedia(const QString &path, QString &error) {
    return VideoPlayerWidget::isVideoFile(path) ? probeVideo(path, error) : probeImage(path, error);
}
