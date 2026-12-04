#include "VideoEncoderCommon.hpp"
#include "PathIO.hpp"

extern "C" {
#include <libavutil/opt.h>
}

#include <algorithm>
#include <vector>
#include <cmath>
#include <cstring>

namespace VideoEncoderCommon {

std::string avErr(int errnum) {
    char buf[AV_ERROR_MAX_STRING_SIZE] = {0};
    av_strerror(errnum, buf, sizeof(buf));
    return std::string(buf);
}

int computeH264Level(int width, int height, int fps) {
    const int macroblocks = ((width + 15) / 16) * ((height + 15) / 16);
    const int64_t mbps = static_cast<int64_t>(macroblocks) * std::max(1, fps);
    // maxMacroblocks = FrameSizeInMbs (strop na snímek), maxMbps = MaxMBPS
    // (strop na sekundu) — Level Limits, Annex A, Table A-1.
    static constexpr struct { int level; int maxMacroblocks; int64_t maxMbps; } kLevels[] = {
        {41, 8192, 245760}, {42, 8704, 522240}, {50, 22080, 589824},
        {51, 36864, 983040}, {52, 36864, 2073600},
    };
    for (const auto &entry : kLevels) {
        if (macroblocks <= entry.maxMacroblocks && mbps <= entry.maxMbps) {
            return entry.level;
        }
    }
    return 52;  // víc než 4K/60fps — nejvyšší běžně používaná úroveň
}

int computeHevcLevel(int width, int height, int fps) {
    const int64_t samples = static_cast<int64_t>(width) * height;
    const int64_t sampleRate = samples * std::max(1, fps);
    // maxLumaPs = MaxLumaPs (strop na snímek), maxLumaSr = MaxLumaSr
    // (strop na sekundu) — Level Limits, Annex A, Table A.6.
    static constexpr struct { int level; int64_t maxLumaPs; int64_t maxLumaSr; } kLevels[] = {
        {123, 2228224, 133693440}, {153, 8912896, 534773760}, {183, 35651584, 2139095040},
    };
    for (const auto &entry : kLevels) {
        if (samples <= entry.maxLumaPs && sampleRate <= entry.maxLumaSr) {
            return entry.level;
        }
    }
    return 183;
}

int resolveEffectiveFps(double sourceFps, int targetFps) {
    if (targetFps > 0) {
        return targetFps;
    }
    return std::max(1, static_cast<int>(std::round(sourceFps)));
}

int openLocalInput(AVFormatContext **fmtCtx, const std::string &path) {
    AVDictionary *opts = nullptr;
    av_dict_set(&opts, "protocol_whitelist", "file", 0);
    const int ret = avformat_open_input(fmtCtx, path.c_str(), nullptr, &opts);
    av_dict_free(&opts);
    return ret;
}

void fitToBox(int boxW, int boxH, int sourceW, int sourceH, bool requireEven,
              int &outW, int &outH) {
    outW = 0;
    outH = 0;
    if (boxW <= 0 || boxH <= 0 || sourceW <= 0 || sourceH <= 0) {
        return;
    }

    // Omezující rozměr přišpendlíme přesně na box (násobení double scale
    // by ho useklo o 1–2 px: 854x480 -> 1918x1078 místo 1920x1080).
    if (static_cast<int64_t>(boxW) * sourceH <= static_cast<int64_t>(boxH) * sourceW) {
        outW = boxW;
        outH = static_cast<int>(std::lround(static_cast<double>(sourceH) * boxW / sourceW));
    } else {
        outH = boxH;
        outW = static_cast<int>(std::lround(static_cast<double>(sourceW) * boxH / sourceH));
    }
    outW = std::min(outW, boxW);
    outH = std::min(outH, boxH);
    if (requireEven) {
        outW -= outW % 2;
        outH -= outH % 2;
    }
    outW = std::max(requireEven ? 2 : 1, outW);
    outH = std::max(requireEven ? 2 : 1, outH);
}

void rotateYuv420pInto(const AVFrame *src, int degrees, AVFrame *dst) {
    auto rotatePlane = [degrees](const uint8_t *srcPlane, int srcLinesize, int planeW, int planeH,
                                  uint8_t *dstPlane, int dstLinesize) {
        if (degrees == 180) {
            for (int y = 0; y < planeH; ++y) {
                const uint8_t *srcRow = srcPlane + static_cast<size_t>(y) * srcLinesize;
                uint8_t *dstRow = dstPlane + static_cast<size_t>(planeH - 1 - y) * dstLinesize;
                for (int x = 0; x < planeW; ++x) {
                    dstRow[planeW - 1 - x] = srcRow[x];
                }
            }
        } else if (degrees == 90) {  // doprava (clockwise)
            for (int y = 0; y < planeH; ++y) {
                const uint8_t *srcRow = srcPlane + static_cast<size_t>(y) * srcLinesize;
                for (int x = 0; x < planeW; ++x) {
                    dstPlane[static_cast<size_t>(x) * dstLinesize + (planeH - 1 - y)] = srcRow[x];
                }
            }
        } else {  // -90, doleva (counter-clockwise)
            for (int y = 0; y < planeH; ++y) {
                const uint8_t *srcRow = srcPlane + static_cast<size_t>(y) * srcLinesize;
                for (int x = 0; x < planeW; ++x) {
                    dstPlane[static_cast<size_t>(planeW - 1 - x) * dstLinesize + y] = srcRow[x];
                }
            }
        }
    };

    // Y (plná velikost)
    rotatePlane(src->data[0], src->linesize[0], src->width, src->height,
                dst->data[0], dst->linesize[0]);
    // U, V (poloviční rozlišení — yuv420p chroma subsampling)
    const int srcCW = (src->width + 1) / 2;
    const int srcCH = (src->height + 1) / 2;
    rotatePlane(src->data[1], src->linesize[1], srcCW, srcCH, dst->data[1], dst->linesize[1]);
    rotatePlane(src->data[2], src->linesize[2], srcCW, srcCH, dst->data[2], dst->linesize[2]);
}

namespace {

// Vejde se obdélník w×h na pozici [x, y] do YUV420P snímku `dst`? Kromě
// mezí hlídá i sudost — u chroma rovin se všechno dělí dvěma, takže lichá
// hodnota by ukazovala na jiný pixel, než volající zamýšlel.
bool fitsInYuv420p(const AVFrame *dst, int x, int y, int w, int h) {
    if (!dst || !dst->data[0] || !dst->data[1] || !dst->data[2]) {
        return false;
    }
    if (x < 0 || y < 0 || w <= 0 || h <= 0) {
        return false;
    }
    if ((x % 2) != 0 || (y % 2) != 0 || (w % 2) != 0 || (h % 2) != 0) {
        return false;
    }
    if (x + w > dst->width || y + h > dst->height) {
        return false;
    }
    // Linesize bývá kvůli zarovnání větší než šířka, ale menší být nesmí.
    if (dst->linesize[0] < x + w || dst->linesize[1] < (x + w) / 2 ||
        dst->linesize[2] < (x + w) / 2) {
        return false;
    }
    return true;
}

}  // namespace

bool blitYuv420pRegion(const AVFrame *src, int srcX, int srcY, int w, int h,
                       AVFrame *dst, int dstX, int dstY) {
    if (!src || !src->data[0] || !src->data[1] || !src->data[2]) {
        return false;
    }
    // Zdrojový výřez musí mít stejné meze/sudost jako cílový — u chroma
    // rovin se obojí dělí dvěma, takže lichý posun by četl jiný pixel.
    if (srcX < 0 || srcY < 0 || (srcX % 2) != 0 || (srcY % 2) != 0 ||
        srcX + w > src->width || srcY + h > src->height) {
        return false;
    }
    if (!fitsInYuv420p(dst, dstX, dstY, w, h)) {
        return false;
    }

    auto blitPlane = [](const uint8_t *srcPlane, int srcLinesize, int srcPlaneX, int srcPlaneY,
                         int planeW, int planeH,
                         uint8_t *dstPlane, int dstLinesize, int dstPlaneX, int dstPlaneY) {
        for (int y = 0; y < planeH; ++y) {
            const uint8_t *srcRow =
                srcPlane + static_cast<size_t>(srcPlaneY + y) * srcLinesize + srcPlaneX;
            uint8_t *dstRow =
                dstPlane + static_cast<size_t>(dstPlaneY + y) * dstLinesize + dstPlaneX;
            std::memcpy(dstRow, srcRow, static_cast<size_t>(planeW));
        }
    };

    // Y (plná velikost)
    blitPlane(src->data[0], src->linesize[0], srcX, srcY, w, h,
              dst->data[0], dst->linesize[0], dstX, dstY);
    // U, V (poloviční rozlišení — yuv420p chroma podvzorkování 2×2, proto
    // i posun na poloviční souřadnici — sudost zaručuje kontrola výš).
    blitPlane(src->data[1], src->linesize[1], srcX / 2, srcY / 2, w / 2, h / 2,
              dst->data[1], dst->linesize[1], dstX / 2, dstY / 2);
    blitPlane(src->data[2], src->linesize[2], srcX / 2, srcY / 2, w / 2, h / 2,
              dst->data[2], dst->linesize[2], dstX / 2, dstY / 2);
    return true;
}

bool blitYuv420pInto(const AVFrame *src, AVFrame *dst, int dstX, int dstY) {
    if (!src) {
        return false;
    }
    return blitYuv420pRegion(src, 0, 0, src->width, src->height, dst, dstX, dstY);
}

bool fillYuv420p(AVFrame *dst, int dstX, int dstY, int w, int h,
                 uint8_t valueY, uint8_t valueU, uint8_t valueV) {
    if (!fitsInYuv420p(dst, dstX, dstY, w, h)) {
        return false;
    }

    auto fillPlane = [](uint8_t *plane, int linesize, int planeX, int planeY,
                        int planeW, int planeH, uint8_t value) {
        for (int y = 0; y < planeH; ++y) {
            uint8_t *row = plane + static_cast<size_t>(planeY + y) * linesize + planeX;
            std::memset(row, value, static_cast<size_t>(planeW));
        }
    };

    fillPlane(dst->data[0], dst->linesize[0], dstX, dstY, w, h, valueY);
    fillPlane(dst->data[1], dst->linesize[1], dstX / 2, dstY / 2, w / 2, h / 2, valueU);
    fillPlane(dst->data[2], dst->linesize[2], dstX / 2, dstY / 2, w / 2, h / 2, valueV);
    return true;
}

bool fillBlackYuv420p(AVFrame *dst, int dstX, int dstY, int w, int h) {
    // Limited range: Y=16 je černá, U=V=128 neutrální chroma.
    return fillYuv420p(dst, dstX, dstY, w, h, 16, 128, 128);
}

std::string setupEncoderContext(const std::string &outputPath, bool useH265,
                                 int width, int height, int fps, int bitrateBps,
                                 EncoderSetup &out,
                                 const std::string *statsFilePath, bool shortGop,
                                 const char *preset,
                                 int threadCount,
                                 bool limitBFrames,
                                 int64_t abrMaxRateBps,
                                 int64_t abrBufferSizeBps) {
    AVFormatContext *fmtCtx = nullptr;
    avformat_alloc_output_context2(&fmtCtx, nullptr, "mp4", outputPath.c_str());
    if (!fmtCtx) {
        return "Nepodařilo se vytvořit MP4 kontejner.";
    }

    // Jménem, ne podle codec ID — avcodec_find_encoder(AV_CODEC_ID_H264)
    // vrátí PRVNÍ zaregistrovaný encoder pro daný codec, což nemusí být
    // libx264/libx265 (na Windows vcpkg buildu appka takhle dostala
    // h264_d3d12va, HW encoder bez podpory preset/CRF — viz release
    // v0.2.2). Appka vyžaduje konkrétně softwarový x264/x265 kvůli
    // deterministické kvalitě (preset veryslow, CRF), ne cokoliv, co FFmpeg
    // pro daný codec ID zrovna nabídne.
    const AVCodec *codec = avcodec_find_encoder_by_name(useH265 ? "libx265" : "libx264");
    if (!codec) {
        avformat_free_context(fmtCtx);
        return useH265 ? "H.265 encoder (libx265) není v této sestavě FFmpeg dostupný."
                        : "H.264 encoder (libx264) není v této sestavě FFmpeg dostupný.";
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
    codecCtx->pix_fmt = AV_PIX_FMT_YUV420P;
    if (statsFilePath) {
        // 2-průchodové ABR — bitrateBps je cílový průměr.
        codecCtx->bit_rate = bitrateBps;
        // VBV tu má JEDINÝ úkol: udržet velikost jednotlivého snímku pod
        // hranicí, kterou hardwarový dekodér Raspberry Pi ještě načte. Snímek
        // se nikdy nevejde nad velikost bufferu, takže strop dělá `rc_buffer_size`;
        // `rc_max_rate` je schválně vysoko, aby neomezoval nic dalšího.
        //
        // Výchozí velikosti (volající je může přepsat přes abrMaxRateBps/
        // abrBufferSizeBps — viz komentář u deklarace) jsou odměřené proti
        // reálným předlohám pro H.265 Obrázek na video. Bez jakéhokoli
        // stropu vyrobí enkodér snímky 1,3–1,5 MB a takové video se na Pi
        // nepřehraje vůbec — jen černá obrazovka. Naopak strop na průměrný
        // datový tok (dřív maxrate i bufsize = bitrateBps) škrtí i běžné velké
        // snímky, a bez nich zase Pi video nedohraje do konce (utne ho kolem
        // 8. sekundy z deseti) — na tom shořely dvě verze po sobě, protože ze
        // zdrojového obrázku se to předpovědět nedá. Buffer 1 MB obojímu
        // vyhoví: na deseti reálných předlohách vyšel největší snímek
        // 489–966 kB a všechny se přehrály celé a bez černé obrazovky.
        //
        // Referenční produkční nástroj (BTM_Videorobot) tu nemá VBV vůbec a
        // roky funguje — proti němu je tohle jen pojistka na ty největší snímky.
        codecCtx->rc_max_rate = abrMaxRateBps;
        codecCtx->rc_buffer_size = abrBufferSizeBps;
    } else {
        // CRF (konstantní kvalita) + maxrate/bufsize jako strop, ne ABR na pevný
        // průměr — viz komentář u volajícího, proč je tohle důležité hlavně pro
        // ImageToVideoEncoder (opakovaný statický snímek).
        codecCtx->rc_max_rate = bitrateBps;
        codecCtx->rc_buffer_size = bitrateBps * 2;
    }
    if (shortGop) {
        codecCtx->gop_size = fps;  // 1 sekunda — lepší kompatibilita se seekem/přehráváním na slabších zařízeních
    }
    // Preset "veryslow" má u x264/x265 defaultně 8 B-snímků s hierarchickou
    // (pyramidovou) referenční strukturou — desktopové/software dekodéry to
    // zvládnou bez problémů, ale jednodušší HW dekodéry (typicky signage
    // playery na Raspberry Pi) si s hlubokými řetězci B-snímků neporadí a
    // přehrávání se po pár GOPech rozpadne. 2 B-snímky jsou běžný bezpečný
    // strop (stejná hodnota jako doporučení Apple pro HLS) bez znatelné
    // ztráty kvality. Platí pro CRF vždy a pro 2-pass ABR jen když si to
    // volající vyžádá přes limitBFrames (viz komentář u deklarace) — H.265
    // Obrázek na video naopak nechává plné výchozí nastavení presetu.
    const bool restrictBFrames = !statsFilePath || limitBFrames;
    if (restrictBFrames) {
        codecCtx->max_b_frames = 2;
    }
    if (useH265) {
        codecCtx->profile = AV_PROFILE_HEVC_MAIN;
        codecCtx->level = computeHevcLevel(width, height, fps);
    } else {
        codecCtx->profile = AV_PROFILE_H264_HIGH;
        codecCtx->level = computeH264Level(width, height, fps);
    }

    if (fmtCtx->oformat->flags & AVFMT_GLOBALHEADER) {
        codecCtx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    if (threadCount > 0) {
        codecCtx->thread_count = threadCount;
    }

    // Když by avcodec_find_encoder() vrátil jiný encoder než libx264/libx265
    // (jiná sestava FFmpegu), tyhle volby by tiše propadly a video by se
    // zakódovalo v úplně jiné kvalitě, než uživatel zvolil — což je na
    // výstupu nepoznat. Radši to rovnou odmítneme.
    if (av_opt_set(codecCtx->priv_data, "preset", preset, 0) < 0 ||
        (!statsFilePath && av_opt_set(codecCtx->priv_data, "crf", "18", 0) < 0)) {
        avcodec_free_context(&codecCtx);
        avformat_free_context(fmtCtx);
        return std::string("Nalezený ") + (useH265 ? "H.265" : "H.264") +
               " encoder (" + codec->name + ") nepodporuje nastavení kvality "
               "(preset/CRF), které appka vyžaduje.";
    }

    if (statsFilePath) {
        // Druhý průchod 2-pass ABR — statistiky se čtou ze SKUTEČNÉHO souboru
        // na disku zapsaného v prvním průchodu (ne z paměti: x264/x265 si
        // k němu s MB-tree dohledávají ještě doplňkový ".mbtree" soubor,
        // který jinudy než reálným souborem spolehlivě nepředáte).
        // Jedno vlákno — viz komentář u 1. průchodu v ImageToVideoEncoder.
        // Obě fáze musí běžet deterministicky, jinak se výstup mezi
        // spuštěními liší a s ním i to, jestli video na Raspberry dohraje.
        codecCtx->thread_count = 1;
        codecCtx->flags |= AV_CODEC_FLAG_PASS2;
        const std::string statsError = applyTwoPassStats(codecCtx, useH265, *statsFilePath);
        if (!statsError.empty()) {
            avcodec_free_context(&codecCtx);
            avformat_free_context(fmtCtx);
            return statsError;
        }
    }

    if (restrictBFrames) {
        // S max_b_frames = 2 už pyramidová (hierarchická) struktura B-snímků
        // nemá skoro žádný prostor, ale x264/x265 by ji technicky pořád mohly
        // použít — vypnuto explicitně, ať jsou B-snímky vždy čistě lineární
        // (ještě o krok bezpečnější pro levné/starší HW dekodéry). Best-effort:
        // na rozdíl od preset/CRF výš nejde o nutnou podmínku správnosti, jen
        // doplňkové zpevnění, takže se neúspěch (starší build FFmpegu bez té
        // volby) tiše ignoruje.
        if (useH265) {
            // x265 má vlastní thread pool nezávislý na thread_count — bez
            // "pools" by omezení vláken zůstalo bez účinku.
            std::string x265Params = "b-pyramid=0";
            if (threadCount > 0) x265Params += ":pools=" + std::to_string(threadCount);
            av_opt_set(codecCtx->priv_data, "x265-params", x265Params.c_str(), 0);
        } else {
            av_opt_set(codecCtx->priv_data, "b-pyramid", "none", 0);
        }
    }

    int ret = avcodec_open2(codecCtx, codec, nullptr);
    if (ret < 0) {
        avcodec_free_context(&codecCtx);
        avformat_free_context(fmtCtx);
        return std::string("Nepodařilo se otevřít ") + (useH265 ? "H.265" : "H.264") +
               " encoder: " + avErr(ret);
    }

    avcodec_parameters_from_context(stream->codecpar, codecCtx);
    stream->time_base = codecCtx->time_base;

    // MP4 pro HEVC potřebuje explicitně "hvc1" (ne výchozí "hev1") — bez
    // toho ho spousta HEVC dekodérů (Apple/QuickTime, signage) buď nepřehraje
    // vůbec, nebo nesprávně (task #11).
    if (useH265) {
        stream->codecpar->codec_tag = MKTAG('h', 'v', 'c', '1');
    }

    out.fmtCtx = fmtCtx;
    out.codecCtx = codecCtx;
    out.stream = stream;
    return {};
}

std::string openAndWriteHeader(EncoderSetup &setup, const std::string &outputPath) {
    if (!(setup.fmtCtx->oformat->flags & AVFMT_NOFILE)) {
        int ret = avio_open(&setup.fmtCtx->pb, outputPath.c_str(), AVIO_FLAG_WRITE);
        if (ret < 0) {
            return "Nepodařilo se otevřít výstupní soubor: " + avErr(ret);
        }
    }

    // +faststart — moov atom na začátek souboru (streamovatelné MP4).
    AVDictionary *muxOpts = nullptr;
    av_dict_set(&muxOpts, "movflags", "faststart", 0);
    int ret = avformat_write_header(setup.fmtCtx, &muxOpts);
    av_dict_free(&muxOpts);
    if (ret < 0) {
        if (!(setup.fmtCtx->oformat->flags & AVFMT_NOFILE)) avio_closep(&setup.fmtCtx->pb);
        return "Nepodařilo se zapsat hlavičku MP4: " + avErr(ret);
    }
    return {};
}

void teardown(EncoderSetup &setup) {
    if (setup.fmtCtx) {
        if (setup.fmtCtx->pb && !(setup.fmtCtx->oformat->flags & AVFMT_NOFILE)) {
            avio_closep(&setup.fmtCtx->pb);
        }
    }
    if (setup.codecCtx) {
        avcodec_free_context(&setup.codecCtx);
    }
    if (setup.fmtCtx) {
        avformat_free_context(setup.fmtCtx);
        setup.fmtCtx = nullptr;
    }
    setup.stream = nullptr;
}

std::string applyTwoPassStats(AVCodecContext *codecCtx, bool useH265, const std::string &statsPath) {
    const int ret = av_opt_set(codecCtx->priv_data, useH265 ? "x265-stats" : "stats", statsPath.c_str(), 0);
    if (ret < 0) {
        return "Nepodařilo se nastavit soubor statistik pro 2-průchodové kódování: " + avErr(ret);
    }
    return {};
}

void removeTwoPassStats(const std::string &statsPath) {
    PathIO::removeFile(statsPath);
    PathIO::removeFile(statsPath + ".mbtree");  // x264
    PathIO::removeFile(statsPath + ".cutree");  // x265
}

void cleanupOnError(const std::string &outputPath, const std::string &error) {
    if (!error.empty()) {
        // Přes PathIO, ne std::remove — to by na Windows u cesty
        // s diakritikou tiše selhalo a torzo souboru by zůstalo na disku.
        PathIO::removeFile(outputPath);
    }
}

std::string verifyOutput(const std::string &path, const OutputVerifySpec &spec) {
    AVFormatContext *fmtCtx = nullptr;
    int ret = openLocalInput(&fmtCtx, path);
    if (ret < 0) {
        return "Nepodařilo se otevřít vytvořený soubor: " + avErr(ret);
    }

    ret = avformat_find_stream_info(fmtCtx, nullptr);
    if (ret < 0) {
        avformat_close_input(&fmtCtx);
        return "Soubor je poškozený (chybí informace o streamu): " + avErr(ret);
    }

    int videoStreamIndex = -1;
    int videoStreamCount = 0;
    for (unsigned i = 0; i < fmtCtx->nb_streams; ++i) {
        if (fmtCtx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            videoStreamIndex = static_cast<int>(i);
            ++videoStreamCount;
        }
    }
    if (videoStreamCount != 1) {
        avformat_close_input(&fmtCtx);
        return "Soubor neobsahuje přesně jeden video stream.";
    }

    const AVCodecParameters *par = fmtCtx->streams[videoStreamIndex]->codecpar;
    if (spec.expectedCodec != AV_CODEC_ID_NONE && par->codec_id != spec.expectedCodec) {
        avformat_close_input(&fmtCtx);
        return spec.codecMismatchMessage;
    }

    if (spec.expectedWidth > 0 &&
        (par->width != spec.expectedWidth ||
         std::abs(par->height - spec.expectedHeight) > spec.heightTolerance)) {
        avformat_close_input(&fmtCtx);
        return spec.sizeMismatchMessage;
    }

    // Epsilon jen na zaokrouhlení při převodu z AV_TIME_BASE / celočíselných
    // ms, ne skutečná shovívavost k odchylce — meze intervalu si volající
    // nastavuje sám (typicky min == max == snímky/fps, tedy proti tomu, co
    // encoder záměrně vyrobil).
    if (spec.maxDurationSeconds >= 0 && fmtCtx->duration != AV_NOPTS_VALUE) {
        const double actualSeconds = static_cast<double>(fmtCtx->duration) / AV_TIME_BASE;
        if (actualSeconds < spec.minDurationSeconds - 0.002 ||
            actualSeconds > spec.maxDurationSeconds + 0.002) {
            avformat_close_input(&fmtCtx);
            return spec.durationMismatchMessage;
        }
    }

    // Projít celý soubor a spočítat video packety — poškozený/uříznutý
    // zápis (např. ustřižené mdat po přesunutém moov atomu s +faststart)
    // se nemusí projevit jako chyba čtení (demuxer to tiše ukončí jako
    // EOF), ale počet skutečně přečtených snímků bude nižší, než kolik
    // jich encoder měl zapsat.
    AVPacket *pkt = av_packet_alloc();
    if (!pkt) {
        avformat_close_input(&fmtCtx);
        return "Nepodařilo se alokovat packet pro ověření souboru.";
    }
    std::string error;
    int64_t videoPacketCount = 0;
    while (true) {
        const int readRet = av_read_frame(fmtCtx, pkt);
        if (readRet == AVERROR_EOF) {
            break;
        }
        if (readRet < 0) {
            error = "Soubor je poškozený: " + avErr(readRet);
            break;
        }
        if (pkt->stream_index == videoStreamIndex) {
            ++videoPacketCount;
        }
        av_packet_unref(pkt);
    }
    av_packet_free(&pkt);
    avformat_close_input(&fmtCtx);

    if (!error.empty()) {
        return error;
    }

    if (videoPacketCount != spec.expectedFrames) {
        return spec.frameCountMismatchMessage;
    }

    return error;
}

std::string addPcmAudioTrack(const std::string &path, const std::vector<float> &stereoInterleaved,
                             int sampleRate) {
    // --- Otevřít zdroj (jen pro čtení video packetů beze změny) ---
    AVFormatContext *inFmt = nullptr;
    if (openLocalInput(&inFmt, path) < 0) {
        return "Nepodařilo se otevřít vytvořený soubor pro přidání zvukové stopy.";
    }
    if (avformat_find_stream_info(inFmt, nullptr) < 0) {
        avformat_close_input(&inFmt);
        return "Soubor je poškozený (chybí informace o streamu).";
    }
    const int inVideoIdx = av_find_best_stream(inFmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (inVideoIdx < 0) {
        avformat_close_input(&inFmt);
        return "Soubor neobsahuje video stream.";
    }
    AVStream *inVideoStream = inFmt->streams[inVideoIdx];

    // --- AAC encoder (stereo) ---
    const AVCodec *audioCodec = avcodec_find_encoder(AV_CODEC_ID_AAC);
    if (!audioCodec) {
        avformat_close_input(&inFmt);
        return "AAC encoder není v této sestavě FFmpeg dostupný.";
    }
    AVCodecContext *audioCtx = avcodec_alloc_context3(audioCodec);
    if (!audioCtx) {
        avformat_close_input(&inFmt);
        return "Nepodařilo se alokovat audio kodek.";
    }
    audioCtx->sample_rate = sampleRate;
    audioCtx->bit_rate = 192000;
    // Nativní AAC encoder umí jen AV_SAMPLE_FMT_FLTP — pevně dané (novější
    // FFmpeg už z AVCodec strukturně nevystavuje seznam podporovaných
    // formátů, avcodec_open2() by jinak neplatný formát sám odmítl).
    audioCtx->sample_fmt = AV_SAMPLE_FMT_FLTP;
    av_channel_layout_default(&audioCtx->ch_layout, 2);
    audioCtx->time_base = AVRational{1, audioCtx->sample_rate};
    if (avcodec_open2(audioCtx, audioCodec, nullptr) < 0) {
        avcodec_free_context(&audioCtx);
        avformat_close_input(&inFmt);
        return "Nepodařilo se otevřít AAC encoder.";
    }

    // --- Výstup: nový dočasný soubor vedle cílového (přejmenuje se přes
    // něj až na konci, ať se cílový soubor nikdy neocitne v rozpracovaném
    // stavu — viz PathIO::moveFile). ---
    const std::string tmpPath = path + ".withaudio.tmp.mp4";
    AVFormatContext *outFmt = nullptr;
    avformat_alloc_output_context2(&outFmt, nullptr, "mp4", tmpPath.c_str());
    if (!outFmt) {
        avcodec_free_context(&audioCtx);
        avformat_close_input(&inFmt);
        return "Nepodařilo se vytvořit výstupní MP4 kontejner.";
    }
    AVStream *outVideoStream = avformat_new_stream(outFmt, nullptr);
    AVStream *outAudioStream = avformat_new_stream(outFmt, nullptr);
    if (!outVideoStream || !outAudioStream) {
        avcodec_free_context(&audioCtx);
        avformat_close_input(&inFmt);
        avformat_free_context(outFmt);
        return "Nepodařilo se vytvořit výstupní streamy.";
    }
    avcodec_parameters_copy(outVideoStream->codecpar, inVideoStream->codecpar);
    // Tag nechá zvolit muxer, jen u HEVC musí zůstat "hvc1" (výchozí by byl "hev1",
    // který část přehrávačů nepřehraje — viz setupEncoderContext).
    outVideoStream->codecpar->codec_tag =
        inVideoStream->codecpar->codec_id == AV_CODEC_ID_HEVC ? MKTAG('h', 'v', 'c', '1') : 0;
    outVideoStream->time_base = inVideoStream->time_base;
    avcodec_parameters_from_context(outAudioStream->codecpar, audioCtx);
    outAudioStream->time_base = audioCtx->time_base;

    std::string error;
    if (!(outFmt->oformat->flags & AVFMT_NOFILE)) {
        if (avio_open(&outFmt->pb, tmpPath.c_str(), AVIO_FLAG_WRITE) < 0) {
            error = "Nepodařilo se otevřít dočasný soubor pro zápis.";
        }
    }
    if (error.empty()) {
        // +faststart jako u hlavního výstupu (viz openAndWriteHeader) — moov na začátku souboru.
        AVDictionary *muxOpts = nullptr;
        av_dict_set(&muxOpts, "movflags", "faststart", 0);
        const int headerRet = avformat_write_header(outFmt, &muxOpts);
        av_dict_free(&muxOpts);
        if (headerRet < 0) error = "Nepodařilo se zapsat hlavičku MP4.";
    }

    // --- Zkopírovat video packety beze změny ---
    AVPacket *pkt = av_packet_alloc();
    if (error.empty() && !pkt) error = "Nedostatek paměti.";
    if (error.empty()) {
        int readRet;
        while ((readRet = av_read_frame(inFmt, pkt)) >= 0) {
            if (pkt->stream_index == inVideoIdx) {
                av_packet_rescale_ts(pkt, inVideoStream->time_base, outVideoStream->time_base);
                pkt->stream_index = outVideoStream->index;
                if (av_interleaved_write_frame(outFmt, pkt) < 0) {
                    av_packet_unref(pkt);
                    error = "Chyba při kopírování video stopy.";
                    break;
                }
            }
            av_packet_unref(pkt);
        }
        // Chyba čtení není konec souboru — jinak by se zkrácený výstup tvářil jako hotový.
        if (error.empty() && readRet != AVERROR_EOF) error = "Chyba při čtení video stopy.";
    }

    // --- Zakódovat připravenou PCM stopu (stereo, prokládané floaty) ---
    if (error.empty()) {
        AVFrame *frame = av_frame_alloc();
        if (!frame) error = "Nedostatek paměti.";
        const int frameSize = audioCtx->frame_size > 0 ? audioCtx->frame_size : 1024;
        if (error.empty()) {
            frame->format = audioCtx->sample_fmt;
            frame->sample_rate = audioCtx->sample_rate;
            av_channel_layout_copy(&frame->ch_layout, &audioCtx->ch_layout);
            frame->nb_samples = frameSize;
            if (av_frame_get_buffer(frame, 0) < 0) {
                error = "Nepodařilo se alokovat audio frame.";
            }
        }
        const int64_t totalSamples = static_cast<int64_t>(stereoInterleaved.size() / 2);
        int64_t samplesDone = 0;
        auto drain = [&]() {
            while (true) {
                const int ret = avcodec_receive_packet(audioCtx, pkt);
                if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) return true;
                if (ret < 0) { error = "Chyba při kódování zvuku."; return false; }
                av_packet_rescale_ts(pkt, audioCtx->time_base, outAudioStream->time_base);
                pkt->stream_index = outAudioStream->index;
                const int w = av_interleaved_write_frame(outFmt, pkt);
                av_packet_unref(pkt);
                if (w < 0) { error = "Chyba při zápisu audio stopy."; return false; }
            }
        };
        while (error.empty() && samplesDone < totalSamples) {
            if (av_frame_make_writable(frame) < 0) {
                error = "Nepodařilo se alokovat audio frame.";
                break;
            }
            auto *left = reinterpret_cast<float *>(frame->extended_data[0]);
            auto *right = reinterpret_cast<float *>(frame->extended_data[1]);
            for (int i = 0; i < frameSize; ++i) {
                const int64_t idx = samplesDone + i;
                const bool valid = idx < totalSamples;
                left[i] = valid ? std::clamp(stereoInterleaved[static_cast<size_t>(2 * idx)], -1.0f, 1.0f) : 0.0f;
                right[i] = valid ? std::clamp(stereoInterleaved[static_cast<size_t>(2 * idx + 1)], -1.0f, 1.0f) : 0.0f;
            }
            frame->pts = samplesDone;
            if (avcodec_send_frame(audioCtx, frame) < 0) {
                error = "Chyba při kódování zvuku.";
                break;
            }
            samplesDone += frameSize;
            if (!drain()) break;
        }
        if (error.empty()) {
            avcodec_send_frame(audioCtx, nullptr);
            drain();
        }
        av_frame_free(&frame);
    }
    av_packet_free(&pkt);

    // Trailer i zavření souboru (finální flush) mohou selhat (plný disk, výpadek sdílené
    // složky) — takový soubor nesmí nahradit původní.
    if (error.empty() && av_write_trailer(outFmt) < 0) {
        error = "Nepodařilo se dokončit zápis souboru se zvukovou stopou.";
    }
    if (!(outFmt->oformat->flags & AVFMT_NOFILE) && outFmt->pb) {
        if (avio_closep(&outFmt->pb) < 0 && error.empty()) {
            error = "Nepodařilo se dokončit zápis souboru se zvukovou stopou.";
        }
    }
    avformat_free_context(outFmt);
    avcodec_free_context(&audioCtx);
    avformat_close_input(&inFmt);

    if (!error.empty()) {
        PathIO::removeFile(tmpPath);
        return error;
    }
    if (!PathIO::moveFile(tmpPath, path)) {
        PathIO::removeFile(tmpPath);
        return "Nepodařilo se nahradit soubor verzí se zvukovou stopou.";
    }
    return {};
}

}  // namespace VideoEncoderCommon
