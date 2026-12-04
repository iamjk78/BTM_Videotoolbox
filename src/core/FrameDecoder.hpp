#pragma once

#include "FFmpegWrapper.hpp"
#include "HWAccelDetector.hpp"
#include <memory>
#include <string>

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
}

class FrameDecoder {
public:
    explicit FrameDecoder(FFmpegWrapper &ffmpeg);
    ~FrameDecoder();

    FrameDecoder(const FrameDecoder &) = delete;
    FrameDecoder &operator=(const FrameDecoder &) = delete;

    // useHardware=true zkusí HW dekódování; při selhání spadne na SW.
    void init(bool useHardware = true);

    // Vrátí další frame. Pokud běží HW dekódování, frame je automaticky
    // přenesen do systémové paměti (transfer), takže výstup je vždy
    // v CPU-čitelném pixel formátu použitelném pro swscale/comparison.
    bool decodeNextFrame(AVFrame *outFrame);

    // Nastaví se, když decodeNextFrame() skončil skutečnou chybou (I/O chyba při
    // čtení, chyba dekodéru), ne čistým koncem souboru. Poškozené jednotlivé
    // packety se přeskakují a chybou nejsou. Nuluje flush().
    bool hadError() const { return m_hadError; }
    const std::string &lastError() const { return m_lastError; }

    void flush();  // vyprázdní interní buffery kodeku (po seeku)

    bool isHardwareAccelerated() const { return m_hwDeviceCtx != nullptr; }
    std::string activeAcceleration() const;  // "videotoolbox", "cuda", nebo "software"

private:
    void initCodec(bool useHardware);
    bool setupHardware(const AVCodec *codec);

    // get_format callback — vybírá HW pixel formát, pokud je nabídnut.
    static AVPixelFormat getHwFormat(AVCodecContext *ctx, const AVPixelFormat *formats);

    FFmpegWrapper &m_ffmpeg;
    AVCodecContext *m_codecCtx = nullptr;
    const AVCodec *m_codec = nullptr;

    AVBufferRef *m_hwDeviceCtx = nullptr;
    AVHWDeviceType m_hwType = AV_HWDEVICE_TYPE_NONE;
    AVPixelFormat m_hwPixFmt = AV_PIX_FMT_NONE;  // čteno v getHwFormat přes ctx->opaque

    // Prázdný packet už byl odeslán (konec souboru) — dekodér se jen
    // dobírá doprázdna a další data mu poslat nelze. Resetuje flush().
    bool m_flushSent = false;

    bool m_hadError = false;
    // Po sobě jdoucí selhání av_hwframe_transfer_data; nuluje úspěch a flush().
    int m_transferFailures = 0;
    static constexpr int kMaxTransferFailures = 30;
    std::string m_lastError;
};
