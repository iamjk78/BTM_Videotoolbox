#include "ComplexVideoEncoder.hpp"
#include "FFmpegWrapper.hpp"
#include "FrameConverter.hpp"
#include "FrameDecoder.hpp"
#include "PathIO.hpp"
#include "VideoEncoderCommon.hpp"
#include "VideoMetadata.hpp"

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/frame.h>
#include <libavutil/opt.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}

#include <algorithm>
#include <cmath>
#include <memory>

using VideoEncoderCommon::avErr;

namespace {

constexpr int kAudioRate = 48000;

// Zdroj snímků (video nebo statický obrázek) v nativním rozlišení, vždy jako
// YUV420P; u videa vrací snímek nejbližší danému času, po konci souboru zůstane
// poslední.
class SourceTrack {
public:
    ~SourceTrack() {
        av_frame_free(&m_current);
        av_frame_free(&m_lookahead);
        av_frame_free(&m_yuv);
    }

    std::string open(const std::string &path, bool isStill, const ComplexSettings &settings) {
        m_still = isStill;
        m_yuv = av_frame_alloc();
        if (!m_yuv) return "Nepodařilo se alokovat frame.";
        if (isStill) {
            // Obrázek: načte ho aplikace (Qt) do RGBA a převede se jednou na YUV420P.
            FrameConverter::RgbaImage image;
            if (!settings.loadStill || !settings.loadStill(path, image) || !image.isValid()) {
                return "Nepodařilo se načíst obrázek: " + path;
            }
            m_yuv->format = AV_PIX_FMT_YUV420P;
            m_yuv->width = image.width;
            m_yuv->height = image.height;
            if (av_frame_get_buffer(m_yuv, 32) < 0) return "Nepodařilo se alokovat frame.";
            AVFrame *rgba = av_frame_alloc();
            if (!rgba) return "Nepodařilo se alokovat frame.";
            rgba->format = AV_PIX_FMT_RGBA;
            rgba->width = image.width;
            rgba->height = image.height;
            rgba->data[0] = image.pixels.data();
            rgba->linesize[0] = image.width * 4;  // nevlastní data, jen po dobu převodu
            const bool ok = m_converter.scaleToYuv420pInto(rgba, m_yuv);
            av_frame_free(&rgba);
            if (!ok) return "Nepodařilo se převést obrázek.";
            m_converted = true;
            return {};
        }
        try {
            m_ffmpeg.openFile(path);
        } catch (const std::exception &e) {
            return std::string("Nepodařilo se otevřít soubor: ") + e.what();
        }
        try {
            m_decoder = std::make_unique<FrameDecoder>(m_ffmpeg);
            m_decoder->init();
        } catch (const std::exception &e) {
            return std::string("Soubor se nepodařilo dekódovat: ") + e.what();
        }
        m_current = av_frame_alloc();
        m_lookahead = av_frame_alloc();
        if (!m_current || !m_lookahead) return "Nepodařilo se alokovat frame.";
        if (!m_decoder->decodeNextFrame(m_current)) return "Soubor neobsahuje žádné snímky.";
        m_currentPtsMs = std::max<int64_t>(0, m_ffmpeg.ptsToMs(m_current->pts));
        m_yuv->format = AV_PIX_FMT_YUV420P;
        m_yuv->width = m_current->width;
        m_yuv->height = m_current->height;
        if (av_frame_get_buffer(m_yuv, 32) < 0) return "Nepodařilo se alokovat frame.";
        return {};
    }

    const std::string &lastError() const { return m_lastError; }
    int width() const { return m_yuv ? m_yuv->width : 0; }
    int height() const { return m_yuv ? m_yuv->height : 0; }

    // false při chybě převodu.
    bool frameAt(double timeMs, const AVFrame *&frame) {
        bool changed = !m_converted;
        if (!m_still) {
            while (true) {
                if (!m_haveLookahead && !m_ended) {
                    m_haveLookahead = m_decoder->decodeNextFrame(m_lookahead);
                    if (m_haveLookahead) {
                        const int64_t ms = m_ffmpeg.ptsToMs(m_lookahead->pts);
                        if (ms >= 0) m_lookaheadPtsMs = ms;
                    } else {
                        m_ended = true;
                        if (m_decoder->hadError()) {
                            m_lastError = "Čtení nebo dekódování zdrojového videa selhalo: " + m_decoder->lastError();
                            return false;
                        }
                    }
                }
                if (!m_haveLookahead) break;
                if (std::abs(m_lookaheadPtsMs - timeMs) < std::abs(m_currentPtsMs - timeMs)) {
                    std::swap(m_current, m_lookahead);
                    m_currentPtsMs = m_lookaheadPtsMs;
                    m_haveLookahead = false;
                    changed = true;
                } else {
                    break;
                }
            }
        }
        if (changed) {
            if (av_frame_make_writable(m_yuv) < 0 || !m_converter.scaleToYuv420pInto(m_current, m_yuv)) {
                return false;
            }
            m_converted = true;
        }
        frame = m_yuv;
        return true;
    }

private:
    FFmpegWrapper m_ffmpeg;
    std::unique_ptr<FrameDecoder> m_decoder;
    FrameConverter m_converter;
    AVFrame *m_current = nullptr;
    AVFrame *m_lookahead = nullptr;
    AVFrame *m_yuv = nullptr;
    int64_t m_currentPtsMs = 0;
    int64_t m_lookaheadPtsMs = 0;
    bool m_haveLookahead = false;
    bool m_ended = false;
    bool m_converted = false;
    bool m_still = false;
    std::string m_lastError;
};

bool nearSize(int actual, int expected) { return std::abs(actual - expected) <= 2; }

// Namíchá zvuk souboru do stereo PCM časové osy (48 kHz, floaty) od pozice
// `offsetSamples`, nejvýš `maxSamples` vzorků. Soubor bez zvuku se tiše přeskočí.
void mixAudioFile(const std::string &path, int64_t offsetSamples, int64_t maxSamples, std::vector<float> &pcm) {
    AVFormatContext *fmt = nullptr;
    if (VideoEncoderCommon::openLocalInput(&fmt, path) < 0) return;
    if (avformat_find_stream_info(fmt, nullptr) < 0) { avformat_close_input(&fmt); return; }
    const int idx = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (idx < 0) { avformat_close_input(&fmt); return; }
    AVStream *stream = fmt->streams[idx];
    const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);
    AVCodecContext *ctx = codec ? avcodec_alloc_context3(codec) : nullptr;
    if (!ctx || avcodec_parameters_to_context(ctx, stream->codecpar) < 0 || avcodec_open2(ctx, codec, nullptr) < 0) {
        avcodec_free_context(&ctx);
        avformat_close_input(&fmt);
        return;
    }

    AVChannelLayout stereo;
    av_channel_layout_default(&stereo, 2);
    SwrContext *swr = nullptr;
    swr_alloc_set_opts2(&swr, &stereo, AV_SAMPLE_FMT_FLT, kAudioRate, &ctx->ch_layout, ctx->sample_fmt,
                        ctx->sample_rate, 0, nullptr);
    if (!swr || swr_init(swr) < 0) {
        swr_free(&swr);
        avcodec_free_context(&ctx);
        avformat_close_input(&fmt);
        return;
    }

    AVPacket *pkt = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    std::vector<float> converted;
    int64_t written = 0;  // vzorků už namíchaných ze zdroje

    auto mixOut = [&](int64_t samples) {
        for (int64_t i = 0; i < samples && written < maxSamples; ++i, ++written) {
            const int64_t pos = offsetSamples + written;
            if (pos * 2 + 1 >= static_cast<int64_t>(pcm.size())) { written = maxSamples; break; }
            pcm[static_cast<size_t>(2 * pos)] += converted[static_cast<size_t>(2 * i)];
            pcm[static_cast<size_t>(2 * pos + 1)] += converted[static_cast<size_t>(2 * i + 1)];
        }
    };
    auto convertFrame = [&](const AVFrame *in) {
        const int outMax = swr_get_out_samples(swr, in ? in->nb_samples : 0);
        converted.assign(static_cast<size_t>(std::max(outMax, 1)) * 2, 0.0f);
        uint8_t *outPtr[1] = {reinterpret_cast<uint8_t *>(converted.data())};
        const int n = swr_convert(swr, outPtr, outMax, in ? const_cast<const uint8_t **>(in->extended_data) : nullptr,
                                  in ? in->nb_samples : 0);
        if (n > 0) mixOut(n);
    };

    while (written < maxSamples && av_read_frame(fmt, pkt) >= 0) {
        if (pkt->stream_index == idx && avcodec_send_packet(ctx, pkt) >= 0) {
            while (written < maxSamples && avcodec_receive_frame(ctx, frame) >= 0) {
                convertFrame(frame);
            }
        }
        av_packet_unref(pkt);
    }
    if (written < maxSamples) convertFrame(nullptr);  // zbytek z resampleru

    av_frame_free(&frame);
    av_packet_free(&pkt);
    swr_free(&swr);
    av_channel_layout_uninit(&stereo);
    avcodec_free_context(&ctx);
    avformat_close_input(&fmt);
}

}  // namespace

struct ScenarioRenderer::Impl {
    std::vector<ComplexBlock> blocks;
    ComplexSettings settings;
    std::vector<int64_t> blockStart;
    int64_t totalMs = 0;

    FrameConverter scaler;
    AVFrame *canvas = nullptr;
    AVFrame *rotated = nullptr;
    AVFrame *spotScaled = nullptr;
    bool initialized = false;

    int currentBlock = -1;
    std::unique_ptr<SourceTrack> bgTrack;
    int activeSpot = -1;
    std::unique_ptr<SourceTrack> spotTrack;

    ~Impl() {
        av_frame_free(&canvas);
        av_frame_free(&rotated);
        av_frame_free(&spotScaled);
    }
};

ScenarioRenderer::ScenarioRenderer(std::vector<ComplexBlock> blocks, ComplexSettings settings)
    : m(std::make_unique<Impl>())
{
    m->blocks = std::move(blocks);
    m->settings = std::move(settings);
    int64_t pos = 0;
    for (const ComplexBlock &b : m->blocks) {
        m->blockStart.push_back(pos);
        pos += b.background.durationMs;
    }
    m->totalMs = pos;
}

ScenarioRenderer::~ScenarioRenderer() = default;

int64_t ScenarioRenderer::totalMs() const { return m->totalMs; }

bool ScenarioRenderer::frameAt(double timeMs, const AVFrame *&frameOut, std::string &error) {
    Impl &r = *m;
    auto initFrame = [](AVFrame *f, int w, int h) -> bool {
        f->format = AV_PIX_FMT_YUV420P;
        f->width = w;
        f->height = h;
        return av_frame_get_buffer(f, 32) >= 0;
    };
    if (!r.initialized) {
        r.canvas = av_frame_alloc();
        r.rotated = av_frame_alloc();
        r.spotScaled = av_frame_alloc();
        if (!r.canvas || !r.rotated || !r.spotScaled || !initFrame(r.canvas, ComplexVideoEncoder::kWidth, ComplexVideoEncoder::kHeight) ||
            (r.settings.spotRect.enabled &&
             !initFrame(r.spotScaled, r.settings.spotRect.width, r.settings.spotRect.height))) {
            error = "Nepodařilo se alokovat frame.";
            return false;
        }
        r.initialized = true;
    }
    if (r.blocks.empty()) { error = "Scénář je prázdný."; return false; }

    // Blok, do kterého čas patří (po konci scénáře zůstane poslední blok).
    int block = r.currentBlock < 0 ? 0 : r.currentBlock;
    if (timeMs < r.blockStart[static_cast<size_t>(block)]) block = 0;
    while (block + 1 < static_cast<int>(r.blocks.size()) && timeMs >= r.blockStart[static_cast<size_t>(block + 1)]) ++block;
    const ComplexBlock &b = r.blocks[static_cast<size_t>(block)];
    const double localMs = timeMs - r.blockStart[static_cast<size_t>(block)];

    if (block != r.currentBlock) {
        r.currentBlock = block;
        r.activeSpot = -1;
        r.spotTrack.reset();
        r.bgTrack = std::make_unique<SourceTrack>();
        error = r.bgTrack->open(b.background.path, !b.background.isVideo, r.settings);
        if (!error.empty()) return false;
        if (r.bgTrack->width() != ComplexVideoEncoder::kWidth || r.bgTrack->height() != ComplexVideoEncoder::kHeight) {
            error = "Pozadí nemá rozlišení 3840×2160 px.";
            return false;
        }
    }

    const AVFrame *bg = nullptr;
    if (!r.bgTrack->frameAt(localMs, bg)) {
        error = r.bgTrack->lastError().empty() ? "Nepodařilo se zpracovat snímek pozadí." : r.bgTrack->lastError();
        return false;
    }
    if (av_frame_make_writable(r.canvas) < 0 || !VideoEncoderCommon::blitYuv420pInto(bg, r.canvas, 0, 0)) {
        error = "Nepodařilo se sestavit snímek.";
        return false;
    }

    // Spot, který se v tomhle čase přehrává (Spoty jdou za sebou od začátku bloku).
    if (r.settings.spotRect.enabled) {
        int found = -1;
        int64_t spotStart = 0;
        for (size_t j = 0; j < b.spots.size(); ++j) {
            if (localMs >= spotStart && localMs < spotStart + b.spots[j].durationMs) {
                found = static_cast<int>(j);
                break;
            }
            spotStart += b.spots[j].durationMs;
        }
        if (found != r.activeSpot) {
            r.activeSpot = found;
            r.spotTrack.reset();
            if (found >= 0) {
                r.spotTrack = std::make_unique<SourceTrack>();
                error = r.spotTrack->open(b.spots[static_cast<size_t>(found)].path,
                                          !b.spots[static_cast<size_t>(found)].isVideo, r.settings);
                if (!error.empty()) return false;
            }
        }
        if (r.spotTrack) {
            const AVFrame *spot = nullptr;
            if (!r.spotTrack->frameAt(localMs - spotStart, spot)) {
                error = r.spotTrack->lastError().empty() ? "Nepodařilo se zpracovat snímek Spotu." : r.spotTrack->lastError();
                return false;
            }
            const AVFrame *toScale = spot;
            // Spot 1920×1080 se otočí o 90° po směru hodinových ručiček.
            if (nearSize(spot->width, 1920) && nearSize(spot->height, 1080)) {
                if (r.rotated->width != spot->height || r.rotated->height != spot->width) {
                    av_frame_unref(r.rotated);
                    if (!initFrame(r.rotated, spot->height, spot->width)) {
                        error = "Nepodařilo se alokovat frame.";
                        return false;
                    }
                }
                if (av_frame_make_writable(r.rotated) < 0) { error = "Nepodařilo se otočit Spot."; return false; }
                VideoEncoderCommon::rotateYuv420pInto(spot, 90, r.rotated);
                toScale = r.rotated;
            }
            if (av_frame_make_writable(r.spotScaled) < 0 || !r.scaler.scaleToYuv420pInto(toScale, r.spotScaled) ||
                !VideoEncoderCommon::blitYuv420pInto(r.spotScaled, r.canvas, r.settings.spotRect.x, r.settings.spotRect.y)) {
                error = "Nepodařilo se vložit Spot do snímku.";
                return false;
            }
        }
    }
    frameOut = r.canvas;
    return true;
}

int64_t ComplexVideoEncoder::totalDurationMs(const std::vector<ComplexBlock> &blocks) {
    int64_t total = 0;
    for (const ComplexBlock &b : blocks) total += b.background.durationMs;
    return total;
}

std::string ComplexVideoEncoder::encode(const std::vector<ComplexBlock> &blocks, const ComplexSettings &settings,
                                         const std::string &outputPath, ProgressCallback progress,
                                         PauseCallback waitIfPaused) {
    if (blocks.empty()) return "Scénář je prázdný.";
    const int64_t totalMs = totalDurationMs(blocks);
    if (totalMs <= 0) return "Scénář má nulovou délku.";
    const int64_t totalFrames = std::max<int64_t>(
        1, static_cast<int64_t>(std::llround(static_cast<double>(totalMs) * kFps / 1000.0)));

    std::string error;
    VideoEncoderCommon::EncoderSetup setup;
    error = VideoEncoderCommon::setupEncoderContext(outputPath, settings.useH265, kWidth, kHeight, kFps,
                                                    settings.bitrateBps, setup, nullptr, true, "veryslow",
                                                    settings.encoderThreads);
    if (!error.empty()) return error;
    error = VideoEncoderCommon::openAndWriteHeader(setup, outputPath);
    if (!error.empty()) {
        VideoEncoderCommon::teardown(setup);
        VideoEncoderCommon::cleanupOnError(outputPath, error);
        return error;
    }

    AVCodecContext *codecCtx = setup.codecCtx;
    AVStream *stream = setup.stream;
    AVPacket *pkt = av_packet_alloc();
    bool ok = pkt != nullptr;
    if (!ok) error = "Nepodařilo se alokovat frame.";

    auto drainPackets = [&]() -> bool {
        while (true) {
            const int recvRet = avcodec_receive_packet(codecCtx, pkt);
            if (recvRet == AVERROR(EAGAIN) || recvRet == AVERROR_EOF) break;
            if (recvRet < 0) { error = "Chyba při enkódování: " + avErr(recvRet); return false; }
            av_packet_rescale_ts(pkt, codecCtx->time_base, stream->time_base);
            pkt->duration = av_rescale_q(1, codecCtx->time_base, stream->time_base);
            pkt->stream_index = stream->index;
            const int writeRet = av_interleaved_write_frame(setup.fmtCtx, pkt);
            av_packet_unref(pkt);
            if (writeRet < 0) {
                error = "Chyba při zápisu videa (možná nedostupné cílové úložiště): " + avErr(writeRet);
                return false;
            }
        }
        return true;
    };

    // Začátky bloků v milisekundách (pro zvuk níž).
    std::vector<int64_t> blockStart;
    {
        int64_t pos = 0;
        for (const ComplexBlock &b : blocks) { blockStart.push_back(pos); pos += b.background.durationMs; }
    }

    ScenarioRenderer renderer(blocks, settings);
    bool cancelled = false;
    for (int64_t i = 0; ok && i < totalFrames; ++i) {
        if (waitIfPaused) waitIfPaused();
        if (progress && !progress(static_cast<int>(i * 100 / totalFrames))) { cancelled = true; break; }

        const AVFrame *frame = nullptr;
        if (!renderer.frameAt(i * 1000.0 / kFps, frame, error)) { ok = false; break; }
        // Snímek patří rendereru; pts se nastavuje na kopii reference přes const_cast
        // (renderer ho při dalším volání přepíše až po make_writable, encoder drží svoji referenci).
        AVFrame *toEncode = const_cast<AVFrame *>(frame);
        toEncode->pts = i;
        const int sendRet = avcodec_send_frame(codecCtx, toEncode);
        if (sendRet < 0) { error = "Chyba při odeslání snímku do encoderu: " + avErr(sendRet); ok = false; break; }
        ok = drainPackets();
    }

    if (cancelled) { error = "Zrušeno uživatelem."; ok = false; }
    if (ok) {
        avcodec_send_frame(codecCtx, nullptr);
        ok = drainPackets();
    }
    if (ok) av_write_trailer(setup.fmtCtx);

    if (pkt) av_packet_free(&pkt);
    VideoEncoderCommon::teardown(setup);
    VideoEncoderCommon::cleanupOnError(outputPath, error);
    if (!error.empty()) return error;

    // Zvuk: zvuk Pozadí, nebo zvuk Spotů, namíchaný do stereo časové osy a domuxovaný.
    if (settings.audioMode != 0) {
        const int64_t totalSamples = totalMs * kAudioRate / 1000;
        std::vector<float> pcm(static_cast<size_t>(totalSamples) * 2, 0.0f);
        for (size_t bi = 0; bi < blocks.size(); ++bi) {
            const ComplexBlock &b = blocks[bi];
            const int64_t blockSamples = blockStart[bi] * kAudioRate / 1000;
            if (settings.audioMode == 1) {
                mixAudioFile(b.background.path, blockSamples, b.background.durationMs * kAudioRate / 1000, pcm);
            } else {
                int64_t spotStart = 0;
                for (const ComplexItem &spot : b.spots) {
                    mixAudioFile(spot.path, blockSamples + spotStart * kAudioRate / 1000,
                                 spot.durationMs * kAudioRate / 1000, pcm);
                    spotStart += spot.durationMs;
                }
            }
        }
        error = VideoEncoderCommon::addPcmAudioTrack(outputPath, pcm, kAudioRate);
        if (!error.empty()) PathIO::removeFile(outputPath);
    }
    return error;
}

std::string ComplexVideoEncoder::verify(const std::string &path, const std::vector<ComplexBlock> &blocks,
                                         const ComplexSettings &settings) {
    const int64_t totalMs = totalDurationMs(blocks);
    VideoEncoderCommon::OutputVerifySpec spec;
    spec.expectedCodec = settings.useH265 ? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264;
    spec.expectedWidth = kWidth;
    spec.expectedHeight = kHeight;
    spec.sizeMismatchMessage = "Soubor nemá očekávané rozlišení 3840×2160.";
    spec.expectedFrames = std::max<int64_t>(
        1, static_cast<int64_t>(std::llround(static_cast<double>(totalMs) * kFps / 1000.0)));
    const double expectedSeconds = static_cast<double>(spec.expectedFrames) / kFps;
    // Se zvukovou stopou může být kontejner o zlomek sekundy delší než video.
    spec.minDurationSeconds = expectedSeconds;
    spec.maxDurationSeconds = expectedSeconds + (settings.audioMode != 0 ? 0.1 : 0.0);
    spec.durationMismatchMessage = "Délka videa neodpovídá scénáři — soubor je pravděpodobně poškozený.";
    return VideoEncoderCommon::verifyOutput(path, spec);
}
