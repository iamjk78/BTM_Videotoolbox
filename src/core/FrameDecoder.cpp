#include "FrameDecoder.hpp"

FrameDecoder::FrameDecoder(FFmpegWrapper &ffmpeg)
    : m_ffmpeg(ffmpeg)
{
}

FrameDecoder::~FrameDecoder() {
    if (m_codecCtx) {
        avcodec_free_context(&m_codecCtx);
    }
    if (m_hwDeviceCtx) {
        av_buffer_unref(&m_hwDeviceCtx);
    }
}

void FrameDecoder::init(bool useHardware) {
    initCodec(useHardware);
}

AVPixelFormat FrameDecoder::getHwFormat(AVCodecContext *ctx, const AVPixelFormat *formats) {
    auto *self = static_cast<FrameDecoder *>(ctx->opaque);
    for (const AVPixelFormat *p = formats; *p != AV_PIX_FMT_NONE; ++p) {
        if (*p == self->m_hwPixFmt) {
            return *p;  // preferujeme HW formát
        }
    }
    // HW formát nenabídnut → fallback na první (SW) formát.
    return formats[0];
}

bool FrameDecoder::setupHardware(const AVCodec *codec) {
    m_hwType = HWAccelDetector::bestTypeForCodec(codec);
    if (m_hwType == AV_HWDEVICE_TYPE_NONE) {
        return false;
    }

    m_hwPixFmt = HWAccelDetector::hwPixelFormat(codec, m_hwType);
    if (m_hwPixFmt == AV_PIX_FMT_NONE) {
        m_hwType = AV_HWDEVICE_TYPE_NONE;
        return false;
    }

    if (av_hwdevice_ctx_create(&m_hwDeviceCtx, m_hwType, nullptr, nullptr, 0) < 0) {
        m_hwType = AV_HWDEVICE_TYPE_NONE;
        m_hwPixFmt = AV_PIX_FMT_NONE;
        return false;
    }

    m_codecCtx->hw_device_ctx = av_buffer_ref(m_hwDeviceCtx);
    m_codecCtx->opaque = this;
    m_codecCtx->get_format = getHwFormat;
    return true;
}

void FrameDecoder::initCodec(bool useHardware) {
    if (!m_ffmpeg.isFileOpen()) {
        throw FFmpegException("FFmpeg file not open");
    }

    AVStream *stream = m_ffmpeg.getVideoStream();
    if (!stream) {
        throw FFmpegException("No video stream");
    }

    m_codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!m_codec) {
        throw FFmpegException("Decoder not found");
    }

    m_codecCtx = avcodec_alloc_context3(m_codec);
    if (!m_codecCtx) {
        throw FFmpegException("Failed to allocate codec context");
    }

    avcodec_parameters_to_context(m_codecCtx, stream->codecpar);

    // Pokus o HW akceleraci (best-effort; při selhání SW).
    if (useHardware) {
        setupHardware(m_codec);  // nastaví hw_device_ctx / get_format, nebo nechá SW
    }

    if (avcodec_open2(m_codecCtx, m_codec, nullptr) < 0) {
        // HW inicializace mohla selhat až tady — zkusíme čistý SW retry.
        if (m_hwDeviceCtx) {
            av_buffer_unref(&m_hwDeviceCtx);
            m_hwType = AV_HWDEVICE_TYPE_NONE;
            m_hwPixFmt = AV_PIX_FMT_NONE;

            avcodec_free_context(&m_codecCtx);
            m_codecCtx = avcodec_alloc_context3(m_codec);
            if (!m_codecCtx) {
                throw FFmpegException("Failed to allocate codec context (SW fallback)");
            }
            avcodec_parameters_to_context(m_codecCtx, stream->codecpar);

            if (avcodec_open2(m_codecCtx, m_codec, nullptr) < 0) {
                throw FFmpegException("Failed to open codec (SW fallback)");
            }
        } else {
            throw FFmpegException("Failed to open codec");
        }
    }
}

bool FrameDecoder::decodeNextFrame(AVFrame *outFrame) {
    if (!m_codecCtx) {
        return false;
    }

    AVPacket *packet = av_packet_alloc();
    if (!packet) return false;

    AVFrame *decoded = av_frame_alloc();  // frame z dekodéru (může být HW)
    if (!decoded) {
        av_packet_free(&packet);
        return false;
    }

    bool frameReady = false;
    int64_t bestEffortPts = AV_NOPTS_VALUE;
    while (true) {
        // Nejdřív vybrat, co má dekodér už hotové, teprve pak dodávat další
        // data. Packety a snímky totiž nejdou 1:1 — jeden packet může dát
        // víc snímků a naopak (přeskládání B-snímků). Dřívější párování
        // „pošli packet → vyzvedni jeden snímek" kvůli tomu zahazovalo
        // packety, které dekodér zrovna nepřijal (EAGAIN).
        const int ret = avcodec_receive_frame(m_codecCtx, decoded);

        if (ret == 0) {
            bestEffortPts = decoded->best_effort_timestamp;  // move_ref níž dekódovaný frame vyprázdní
            // HW frame → přenos do systémové paměti.
            if (m_hwPixFmt != AV_PIX_FMT_NONE && decoded->format == m_hwPixFmt) {
                // Recyklovaný outFrame si drží buffery původní velikosti/formátu;
                // přenos ale alokuje jen do čistého framu (hwcontext.h), takže
                // při změně rozlišení uprostřed streamu by přenos selhal nebo
                // by outFrame tvrdil nové rozměry nad starými buffery.
                // Ve stálém stavu (stejná velikost i formát) se nic neuvolňuje.
                if (outFrame->buf[0] && decoded->hw_frames_ctx) {
                    const auto *framesCtx =
                        reinterpret_cast<const AVHWFramesContext *>(decoded->hw_frames_ctx->data);
                    if (outFrame->width != decoded->width || outFrame->height != decoded->height
                        || outFrame->format != framesCtx->sw_format) {
                        av_frame_unref(outFrame);
                    }
                }
                if (av_hwframe_transfer_data(outFrame, decoded, 0) < 0) {
                    av_frame_unref(decoded);
                    // Jeden vadný snímek přeskočíme, ale série selhání nesmí
                    // vypadat jako čistý konec videa.
                    if (++m_transferFailures >= kMaxTransferFailures) {
                        m_hadError = true;
                        m_lastError = "chyba dekodéru: opakovaně selhal přenos snímku z HW dekodéru";
                        break;
                    }
                    continue;
                }
                m_transferFailures = 0;
                // Zkopírujeme metadata (pts, rozměry se doplní z transferu).
                outFrame->pts = decoded->pts;
                outFrame->width = decoded->width;
                outFrame->height = decoded->height;
            } else {
                // SW frame — přesuneme přímo. av_frame_move_ref() ale dst
                // NEuvolňuje, jen ho přepíše (viz warning v libavutil/frame.h),
                // takže bez tohohle unrefu by se předchozí obsah outFrame
                // ztratil i s referencí na buffer dekodéru — tedy únik ~3 MB
                // na každý snímek. Volající si frame recyklují (vzor
                // current/lookahead + swap v encoderech), takže sem po prvním
                // snímku vždy přijde už použitý frame.
                // Pozor: unref patří jen sem, ne na začátek funkce — HW větev
                // výš naopak existující buffer v outFrame záměrně recykluje
                // (jinak by av_hwframe_transfer_data alokoval na každý snímek).
                av_frame_unref(outFrame);
                av_frame_move_ref(outFrame, decoded);
            }
            // Zdroje bez pts u snímků (AVI, elementární streamy) — dekodér pak umí
            // čas odhadnout (best_effort_timestamp), jinak by ptsToMs() vracelo
            // pro všechny snímky -1 a výstup by byl pořád první snímek.
            if (outFrame->pts == AV_NOPTS_VALUE) outFrame->pts = bestEffortPts;
            frameReady = true;
            break;
        }

        if (ret != AVERROR(EAGAIN)) {
            // AVERROR_EOF = dekodér doprázdna; cokoli jiného je skutečná chyba.
            if (ret != AVERROR_EOF) {
                char buf[AV_ERROR_MAX_STRING_SIZE] = {};
                av_strerror(ret, buf, sizeof(buf));
                m_hadError = true;
                m_lastError = std::string("chyba dekodéru: ") + buf;
            }
            break;
        }

        // Dekodér chce další data.
        if (m_flushSent) {
            break;  // flush už proběhl, další snímky nepřijdou
        }

        if (m_ffmpeg.readNextPacket(packet)) {
            if (packet->stream_index == m_ffmpeg.getVideoStreamIndex()) {
                avcodec_send_packet(m_codecCtx, packet);
            }
            av_packet_unref(packet);
        } else {
            const int readErr = m_ffmpeg.lastReadError();
            if (readErr != AVERROR_EOF && readErr < 0) {
                // I/O chyba se nesmí tvářit jako konec souboru, jinak by volající
                // zbytek výstupu doplnil zamrzlým snímkem a vydal to za úspěch.
                char buf[AV_ERROR_MAX_STRING_SIZE] = {};
                av_strerror(readErr, buf, sizeof(buf));
                m_hadError = true;
                m_lastError = std::string("chyba čtení souboru: ") + buf;
                break;
            }
            // Konec souboru — prázdný packet vyžene snímky, které dekodér
            // ještě drží kvůli přeskládání B-snímků. Bez něj se konec
            // každého videa tiše usekl (zamrzlý snímek na švu při spojování,
            // zamrzlá čtvrtina na konci videowallu).
            avcodec_send_packet(m_codecCtx, nullptr);
            m_flushSent = true;
        }
    }

    av_frame_free(&decoded);
    av_packet_free(&packet);
    return frameReady;
}

void FrameDecoder::flush() {
    if (m_codecCtx) {
        avcodec_flush_buffers(m_codecCtx);
        // Po seeku se zase čte od nové pozice, takže dekodér není u konce.
        m_flushSent = false;
        m_hadError = false;
        m_lastError.clear();
        m_transferFailures = 0;
    }
}

std::string FrameDecoder::activeAcceleration() const {
    if (m_hwType != AV_HWDEVICE_TYPE_NONE) {
        return HWAccelDetector::typeName(m_hwType);
    }
    return "software";
}
