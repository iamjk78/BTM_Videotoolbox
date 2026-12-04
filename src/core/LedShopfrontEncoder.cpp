#include "LedShopfrontEncoder.hpp"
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
#include <memory>
#include <vector>

using VideoEncoderCommon::avErr;

namespace {

// Rozměry částí plátna (px). Levá a pravá část jsou výřezy od levého
// horního rohu svých zdrojů, střední je horní pruh ze středního zdroje.
constexpr int kLeftWidth = 1248;
constexpr int kRightWidth = 1872;
constexpr int kCenterWidth = 3744;
constexpr int kCanvasHeight = 1872;
constexpr int kCanvasWidth = kLeftWidth + kCenterWidth + kRightWidth;  // 6864

// Otvor vstupu: horní hrana na řádku 312, rohy tvoří kruhové oblouky
// o poloměru 175 px (podle nastavení LED obrazovky), které plynule
// navazují na horní hranu (tečna vodorovně) i na svislé hrany otvoru
// (tečna svisle). Střed obou oblouků leží o poloměr pod horní hranou.
// Vizualizace je jen náhled ke kontrole vzhledu, ne soubor pro přehrávač —
// nejrychlejší preset místo "veryslow" (ostatní nástroje) zkracuje kódování,
// hlavně v H.265 a u plného plátna, za cenu o něco větších souborů.
constexpr const char *kPreset = "ultrafast";

constexpr int kHeaderHeight = 312;
constexpr int kRadius = 175;
constexpr int kArcCenterY = kHeaderHeight + kRadius;  // 487

// Šířka/výška rohových záplat — nejmenší sudá čísla pokrývající oblouk
// (chroma má poloviční rozlišení, takže musí být sudá).
constexpr int kPatchWidth = 176;
constexpr int kLeftPatchHeight = 488;
constexpr int kRightPatchHeight = kCanvasHeight;

// Alfa maska záplaty: Y v plném rozlišení, U/V poloviční (průměr 2×2).
// 255 = obsah zdroje, 0 = černá (otvor vstupu).
struct Mask {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> luma;
    std::vector<uint8_t> chroma;
};

uint8_t alphaFromSignedDistance(double sd) {
    // Vyhlazení okraje: lineární přechod přes 1 px kolem hrany.
    return static_cast<uint8_t>(std::lround(std::clamp(sd + 0.5, 0.0, 1.0) * 255.0));
}

// Vzdálenost bodu od hrany otvoru (kladná = obsah, záporná = otvor) pro
// levý roh, který leží ve střední části — střed oblouku (kRadius, kArcCenterY),
// levá hrana otvoru je okraj záplaty.
double leftCornerDistance(double x, double y) {
    if (y >= kArcCenterY) return -1.0;
    if (x >= kRadius) return kHeaderHeight - y;
    return std::hypot(x - kRadius, y - kArcCenterY) - kRadius;
}

// Pravý roh otvoru v pravé části — střed oblouku (0, kArcCenterY), svislá
// hrana otvoru na x = kRadius.
double rightCornerDistance(double x, double y) {
    if (y >= kArcCenterY) return x - kRadius;
    return std::hypot(x, y - kArcCenterY) - kRadius;
}

Mask buildMask(int width, int height, double (*distance)(double, double)) {
    Mask m;
    m.width = width;
    m.height = height;
    m.luma.resize(static_cast<size_t>(width) * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            m.luma[static_cast<size_t>(y) * width + x] =
                alphaFromSignedDistance(distance(x + 0.5, y + 0.5));
        }
    }
    const int cw = width / 2, ch = height / 2;
    m.chroma.resize(static_cast<size_t>(cw) * ch);
    for (int y = 0; y < ch; ++y) {
        for (int x = 0; x < cw; ++x) {
            const size_t i = static_cast<size_t>(2 * y) * width + 2 * x;
            const int sum = m.luma[i] + m.luma[i + 1] + m.luma[i + width] + m.luma[i + width + 1];
            m.chroma[static_cast<size_t>(y) * cw + x] = static_cast<uint8_t>((sum + 2) / 4);
        }
    }
    return m;
}

// Přimíchá záplatu zdroje do plátna: pixel = černá + (zdroj − černá) · alfa.
// Plátno je před tím celé černé, takže stačí přepsat; souřadnice sudé.
void blendMaskedPatch(const AVFrame *src, int srcX, int srcY, AVFrame *dst, int dstX, int dstY,
                      const Mask &mask) {
    for (int y = 0; y < mask.height; ++y) {
        const uint8_t *s = src->data[0] + static_cast<ptrdiff_t>(srcY + y) * src->linesize[0] + srcX;
        uint8_t *d = dst->data[0] + static_cast<ptrdiff_t>(dstY + y) * dst->linesize[0] + dstX;
        const uint8_t *a = &mask.luma[static_cast<size_t>(y) * mask.width];
        for (int x = 0; x < mask.width; ++x) {
            d[x] = static_cast<uint8_t>(16 + ((s[x] - 16) * a[x] + 127) / 255);
        }
    }
    const int cw = mask.width / 2, ch = mask.height / 2;
    for (int plane = 1; plane <= 2; ++plane) {
        for (int y = 0; y < ch; ++y) {
            const uint8_t *s = src->data[plane] +
                static_cast<ptrdiff_t>(srcY / 2 + y) * src->linesize[plane] + srcX / 2;
            uint8_t *d = dst->data[plane] +
                static_cast<ptrdiff_t>(dstY / 2 + y) * dst->linesize[plane] + dstX / 2;
            const uint8_t *a = &mask.chroma[static_cast<size_t>(y) * cw];
            for (int x = 0; x < cw; ++x) {
                d[x] = static_cast<uint8_t>(128 + ((s[x] - 128) * a[x] + (s[x] >= 128 ? 127 : -127)) / 255);
            }
        }
    }
}

// Jeden zdroj během kódování: buď dekódované video (nejbližší snímek
// k danému času, po konci zůstává poslední), nebo statický obrázek.
// Výsledkem je vždy YUV420P snímek v plném rozlišení zdroje.
class Track {
public:
    ~Track() {
        av_frame_free(&m_current);
        av_frame_free(&m_lookahead);
        av_frame_free(&m_yuv);
    }

    // Prázdný string = OK.
    std::string init(const LedShopfrontSource &source) {
        m_yuv = av_frame_alloc();
        if (!m_yuv) return "Nepodařilo se alokovat frame.";
        m_yuv->format = AV_PIX_FMT_YUV420P;
        m_yuv->width = LedShopfrontEncoder::kSourceWidth;
        m_yuv->height = LedShopfrontEncoder::kSourceHeight;
        if (av_frame_get_buffer(m_yuv, 32) < 0) return "Nepodařilo se alokovat frame.";

        if (source.isEmpty()) {
            m_empty = true;
            return {};
        }
        if (source.isProvider()) {
            m_provider = source.provider;
            return {};
        }
        if (source.isImage()) {
            if (source.image.width != LedShopfrontEncoder::kSourceWidth ||
                source.image.height != LedShopfrontEncoder::kSourceHeight) {
                return "Obrázek nemá rozlišení 3840×2160 px.";
            }
            AVFrame *rgba = av_frame_alloc();
            if (!rgba) return "Nepodařilo se alokovat frame.";
            rgba->format = AV_PIX_FMT_RGBA;
            rgba->width = source.image.width;
            rgba->height = source.image.height;
            // Nevlastní data — jen ukazuje do pixelů obrázku po dobu převodu.
            rgba->data[0] = const_cast<uint8_t *>(source.image.pixels.data());
            rgba->linesize[0] = source.image.width * 4;
            const bool ok = m_converter.scaleToYuv420pInto(rgba, m_yuv);
            av_frame_free(&rgba);
            if (!ok) return "Nepodařilo se převést obrázek.";
            m_static = true;
            return {};
        }

        try {
            m_ffmpeg.openFile(source.videoPath);
        } catch (const std::exception &e) {
            return std::string("Nepodařilo se otevřít zdrojové video: ") + e.what();
        }
        try {
            m_decoder = std::make_unique<FrameDecoder>(m_ffmpeg);
            m_decoder->init();
        } catch (const std::exception &e) {
            return std::string("Video se nepodařilo dekódovat: ") + e.what();
        }
        m_current = av_frame_alloc();
        m_lookahead = av_frame_alloc();
        if (!m_current || !m_lookahead) return "Nepodařilo se alokovat frame.";
        if (!m_decoder->decodeNextFrame(m_current)) return "Zdrojové video neobsahuje žádné snímky.";
        m_currentPtsMs = std::max<int64_t>(0, m_ffmpeg.ptsToMs(m_current->pts));
        return {};
    }

    // Připraví YUV snímek odpovídající času `timeMs`; vrací ho přes
    // `frame` (nullptr = prázdný zdroj, nic se nekreslí).
    bool frameAt(double timeMs, const AVFrame *&frame) {
        if (m_empty) {
            frame = nullptr;
            return true;
        }
        if (m_provider) {
            return m_provider->frameAt(timeMs, frame, m_lastError);
        }
        if (m_static) {
            frame = m_yuv;
            return true;
        }
        // Nejbližší snímek k času — stejný vzor jako u ostatních encoderů.
        bool changed = !m_converted;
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
        if (changed) {
            if (av_frame_make_writable(m_yuv) < 0 ||
                !m_converter.scaleToYuv420pInto(m_current, m_yuv)) {
                return false;
            }
            m_converted = true;
        }
        frame = m_yuv;
        return true;
    }

    const std::string &lastError() const { return m_lastError; }

    double fps() const {
        return m_ffmpeg.isFileOpen() ? m_ffmpeg.getMetadata(false).fps : 0.0;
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
    bool m_empty = false;
    bool m_static = false;
    std::shared_ptr<LedShopfrontFrameProvider> m_provider;
    std::string m_lastError;
};

}  // namespace

void LedShopfrontEncoder::outputSizeFor(const LedShopfrontSettings &settings, bool scaled,
                                         int &width, int &height) {
    if (!scaled) {
        width = kCanvasWidth;
        height = kCanvasHeight;
        return;
    }
    width = settings.outputWidth;
    height = static_cast<int>(std::lround(static_cast<double>(kCanvasHeight) * width / kCanvasWidth / 2.0)) * 2;
}

LedShopfrontEncoder::Plan LedShopfrontEncoder::planFor(const LedShopfrontSources &sources,
                                                        const LedShopfrontSettings &settings,
                                                        std::string &error) {
    Plan plan;
    bool anyContent = false;
    bool anyVideo = false;
    double maxFps = 0.0;
    int64_t maxDurationMs = 0;
    for (const LedShopfrontSource &source : sources) {
        if (source.isEmpty()) continue;
        anyContent = true;
        if (source.isProvider()) {
            // Scénář: 30 fps, délka podle scénáře.
            anyVideo = true;
            maxFps = std::max(maxFps, 30.0);
            maxDurationMs = std::max(maxDurationMs, source.provider->durationMs());
            continue;
        }
        if (!source.isVideo()) continue;
        anyVideo = true;
        FFmpegWrapper ffmpeg;
        try {
            ffmpeg.openFile(source.videoPath);
        } catch (const std::exception &e) {
            error = std::string("Nepodařilo se otevřít zdrojové video: ") + e.what();
            return plan;
        }
        const VideoMetadata meta = ffmpeg.getMetadata(false);
        if (meta.width != kSourceWidth || meta.height != kSourceHeight) {
            error = "Zdrojové video nemá rozlišení 3840×2160 px.";
            return plan;
        }
        if (meta.durationMs <= 0) {
            error = "Nepodařilo se zjistit délku zdrojového videa — soubor je "
                    "pravděpodobně poškozený nebo nedokončený.";
            return plan;
        }
        maxFps = std::max(maxFps, meta.fps);
        maxDurationMs = std::max(maxDurationMs, meta.durationMs);
    }
    if (!anyContent) {
        error = "Nejsou vložené žádné zdroje.";
        return plan;
    }
    plan.fps = anyVideo ? VideoEncoderCommon::resolveEffectiveFps(maxFps, 0) : 30;
    plan.durationMs = anyVideo ? maxDurationMs
                               : static_cast<int64_t>(settings.imageDurationSeconds) * 1000;
    plan.frames = std::max<int64_t>(
        1, static_cast<int64_t>(std::llround(static_cast<double>(plan.durationMs) * plan.fps / 1000.0)));
    return plan;
}

namespace {

// Jeden otevřený výstupní soubor během kódování.
struct OpenOutput {
    std::string path;
    bool scaled = true;
    int width = 0;
    int height = 0;
    VideoEncoderCommon::EncoderSetup setup;
    AVFrame *frame = nullptr;  // zmenšený snímek; u plného plátna nepoužitý
    bool headerWritten = false;
};

}  // namespace

std::string LedShopfrontEncoder::encode(const LedShopfrontSources &sources,
                                         const LedShopfrontSettings &settings,
                                         const std::vector<LedShopfrontOutput> &outputs,
                                         ProgressCallback progress,
                                         PauseCallback waitIfPaused) {
    if (outputs.empty()) return "Není vybraný žádný výstup.";

    std::string error;
    const Plan plan = planFor(sources, settings, error);
    if (!error.empty()) return error;

    std::array<Track, 3> tracks;
    for (size_t i = 0; i < tracks.size(); ++i) {
        error = tracks[i].init(sources[i]);
        if (!error.empty()) return error;
    }

    std::vector<OpenOutput> open(outputs.size());
    AVPacket *pkt = av_packet_alloc();
    FrameConverter scaler;
    AVFrame *canvas = av_frame_alloc();
    bool ok = pkt && canvas;

    auto initFrame = [](AVFrame *frame, int w, int h) -> bool {
        frame->format = AV_PIX_FMT_YUV420P;
        frame->width = w;
        frame->height = h;
        return av_frame_get_buffer(frame, 32) >= 0;
    };
    if (ok) ok = initFrame(canvas, kCanvasWidth, kCanvasHeight);
    if (!ok) error = "Nepodařilo se alokovat frame.";

    for (size_t i = 0; ok && i < outputs.size(); ++i) {
        OpenOutput &o = open[i];
        o.path = outputs[i].path;
        o.scaled = outputs[i].scaled;
        outputSizeFor(settings, o.scaled, o.width, o.height);
        error = VideoEncoderCommon::setupEncoderContext(o.path, settings.useH265, o.width, o.height,
                                                        plan.fps, settings.bitrateBps, o.setup,
                                                        nullptr, true, kPreset, settings.encoderThreads);
        if (!error.empty()) { ok = false; break; }
        error = VideoEncoderCommon::openAndWriteHeader(o.setup, o.path);
        if (!error.empty()) { ok = false; break; }
        o.headerWritten = true;
        if (o.scaled) {
            o.frame = av_frame_alloc();
            if (!o.frame || !initFrame(o.frame, o.width, o.height)) {
                error = "Nepodařilo se alokovat frame.";
                ok = false;
            }
        }
    }

    auto drainPackets = [&](OpenOutput &o) -> bool {
        while (true) {
            const int recvRet = avcodec_receive_packet(o.setup.codecCtx, pkt);
            if (recvRet == AVERROR(EAGAIN) || recvRet == AVERROR_EOF) break;
            if (recvRet < 0) {
                error = "Chyba při enkódování: " + avErr(recvRet);
                return false;
            }
            av_packet_rescale_ts(pkt, o.setup.codecCtx->time_base, o.setup.stream->time_base);
            pkt->duration = av_rescale_q(1, o.setup.codecCtx->time_base, o.setup.stream->time_base);
            pkt->stream_index = o.setup.stream->index;
            const int writeRet = av_interleaved_write_frame(o.setup.fmtCtx, pkt);
            av_packet_unref(pkt);
            if (writeRet < 0) {
                error = "Chyba při zápisu videa (možná nedostupné cílové úložiště): " + avErr(writeRet);
                return false;
            }
        }
        return true;
    };

    // Masky oblouků: spočítají se jednou, ne pro každý snímek.
    const Mask leftMask = buildMask(kPatchWidth, kLeftPatchHeight, leftCornerDistance);
    const Mask rightMask = buildMask(kPatchWidth, kRightPatchHeight, rightCornerDistance);

    constexpr int kRightX = kLeftWidth + kCenterWidth;
    bool cancelled = false;
    for (int64_t i = 0; ok && i < plan.frames; ++i) {
        if (waitIfPaused) waitIfPaused();
        if (progress && !progress(static_cast<int>(i * 100 / plan.frames))) {
            cancelled = true;
            break;
        }

        const double timeMs = i * 1000.0 / plan.fps;
        const AVFrame *left = nullptr, *right = nullptr, *center = nullptr;
        if (!tracks[kLeftInput].frameAt(timeMs, left) ||
            !tracks[kRightInput].frameAt(timeMs, right) ||
            !tracks[kCenterInput].frameAt(timeMs, center)) {
            error = "Nepodařilo se zpracovat snímek.";
            for (const Track &t : tracks) {
                if (!t.lastError().empty()) { error = t.lastError(); break; }
            }
            ok = false;
            break;
        }

        // Černé plátno znovu při každém snímku (make_writable může vrátit
        // nový nedefinovaný buffer, pokud encoder drží referenci na předchozí).
        if (av_frame_make_writable(canvas) < 0 ||
            !VideoEncoderCommon::fillBlackYuv420p(canvas, 0, 0, kCanvasWidth, kCanvasHeight)) {
            error = "Nepodařilo se sestavit plátno.";
            ok = false;
            break;
        }

        bool placed = true;
        if (left) {
            placed = placed && VideoEncoderCommon::blitYuv420pRegion(
                left, 0, 0, kLeftWidth, kCanvasHeight, canvas, 0, 0);
        }
        if (center) {
            placed = placed && VideoEncoderCommon::blitYuv420pRegion(
                center, kPatchWidth, 0, kCenterWidth - kPatchWidth, kHeaderHeight,
                canvas, kLeftWidth + kPatchWidth, 0);
            blendMaskedPatch(center, 0, 0, canvas, kLeftWidth, 0, leftMask);
        }
        if (right) {
            placed = placed && VideoEncoderCommon::blitYuv420pRegion(
                right, kPatchWidth, 0, kRightWidth - kPatchWidth, kCanvasHeight,
                canvas, kRightX + kPatchWidth, 0);
            blendMaskedPatch(right, 0, 0, canvas, kRightX, 0, rightMask);
        }
        if (!placed) {
            error = "Nepodařilo se sestavit plátno.";
            ok = false;
            break;
        }

        for (OpenOutput &o : open) {
            AVFrame *toEncode = canvas;
            if (o.scaled) {
                if (av_frame_make_writable(o.frame) < 0 ||
                    !scaler.scaleToYuv420pInto(canvas, o.frame)) {
                    error = "Nepodařilo se zmenšit vizualizaci.";
                    ok = false;
                    break;
                }
                toEncode = o.frame;
            }
            toEncode->pts = i;
            const int sendRet = avcodec_send_frame(o.setup.codecCtx, toEncode);
            if (sendRet < 0) {
                error = "Chyba při odeslání snímku do encoderu: " + avErr(sendRet);
                ok = false;
                break;
            }
            ok = drainPackets(o);
            if (!ok) break;
        }
    }

    if (cancelled) {
        error = "Zrušeno uživatelem.";
        ok = false;
    }
    for (OpenOutput &o : open) {
        if (!ok || !o.headerWritten) continue;
        avcodec_send_frame(o.setup.codecCtx, nullptr);
        ok = drainPackets(o);
        if (ok) av_write_trailer(o.setup.fmtCtx);
    }

    if (canvas) av_frame_free(&canvas);
    if (pkt) av_packet_free(&pkt);
    for (OpenOutput &o : open) {
        if (o.frame) av_frame_free(&o.frame);
        VideoEncoderCommon::teardown(o.setup);
        VideoEncoderCommon::cleanupOnError(o.path, error);
    }
    return error;
}

std::string LedShopfrontEncoder::verify(const LedShopfrontOutput &output,
                                         const LedShopfrontSettings &settings, const Plan &plan) {
    int outW = 0, outH = 0;
    outputSizeFor(settings, output.scaled, outW, outH);

    VideoEncoderCommon::OutputVerifySpec spec;
    spec.expectedCodec = settings.useH265 ? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264;
    spec.expectedWidth = outW;
    spec.expectedHeight = outH;
    spec.sizeMismatchMessage = "Soubor nemá očekávané rozlišení.";
    spec.expectedFrames = plan.frames;
    const double expectedSeconds = static_cast<double>(plan.frames) / plan.fps;
    spec.minDurationSeconds = expectedSeconds;
    spec.maxDurationSeconds = expectedSeconds;
    spec.durationMismatchMessage = "Délka videa neodpovídá zdroji — soubor je pravděpodobně poškozený.";
    return VideoEncoderCommon::verifyOutput(output.path, spec);
}
