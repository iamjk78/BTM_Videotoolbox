#include "ImageToVideoEncoder.hpp"
#include "VideoEncoderCommon.hpp"
#include "PathIO.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <vector>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libavutil/imgutils.h>
#include <libavutil/avutil.h>
#include <libavutil/opt.h>
}

using VideoEncoderCommon::avErr;

namespace {

// Zabalí zdrojová RGBA data (beze změny/kopie) do dočasného AVFrame — jen
// wrapper pro sws_scale, buffer zůstává vlastněný voláním (img.pixels).
AVFrame *wrapRgba(const FrameConverter::RgbaImage &img) {
    AVFrame *frame = av_frame_alloc();
    if (!frame) return nullptr;
    frame->format = AV_PIX_FMT_RGBA;
    frame->width = img.width;
    frame->height = img.height;
    av_image_fill_arrays(frame->data, frame->linesize,
                         const_cast<uint8_t *>(img.pixels.data()),
                         AV_PIX_FMT_RGBA, img.width, img.height, 1);
    return frame;
}

AVFrame *allocYuv(int w, int h) {
    AVFrame *f = av_frame_alloc();
    if (!f) return nullptr;
    f->format = AV_PIX_FMT_YUV420P;
    f->width = w;
    f->height = h;
    if (av_frame_get_buffer(f, 32) < 0) {
        av_frame_free(&f);
        return nullptr;
    }
    return f;
}

// Cesta pro dočasný stats soubor 2-průchodového kódování — SYSTÉMOVÝ temp
// adresář s čistě ASCII názvem (ne odvozený z uživatelovy výstupní cesty),
// protože x264/x265 si tenhle soubor otevírají vlastním interním fopen()
// mimo FFmpeg avio, kde appka jinak UTF-8 cesty s diakritikou řeší (viz
// PathIO.hpp). Counter + čas = jedinečný název i při souběžném zpracování
// víc obrázků najednou.
std::string makeStatsPath() {
    return PathIO::makeTempFilePath("btm_imgtovideo_", ".pass1.log");
}

// Vrátí kopii snímku prohnanou JPEG kvantizací zadané síly (`qscale`:
// 2 = nejjemnější, vyšší = hrubší). Výsledek je okem nerozeznatelný od
// předlohy, ale liší se v blokové struktuře DCT koeficientů — a přesně o
// takové odlišnosti mezi snímky jde, viz buildFrameSchedule() níž.
// nullptr = nepodařilo se; volající pak variantu přeskočí a použije
// nezměněný snímek (video se tím nezkazí, jen ztratí odolnost pro
// Raspberry).
AVFrame *requantized(const AVFrame *src, int qscale) {
    const AVCodec *enc = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
    const AVCodec *dec = avcodec_find_decoder(AV_CODEC_ID_MJPEG);
    if (!enc || !dec) return nullptr;

    // YUV420P → YUVJ420P (formát, který mjpeg encoder očekává). SWS_POINT:
    // jde jen o přeznačení rozsahu, ne o škálování — žádná interpolace.
    AVFrame *j = av_frame_alloc();
    if (!j) return nullptr;
    j->format = AV_PIX_FMT_YUVJ420P;
    j->width = src->width;
    j->height = src->height;
    if (av_frame_get_buffer(j, 32) < 0) {
        av_frame_free(&j);
        return nullptr;
    }
    SwsContext *toJ = sws_getContext(src->width, src->height, AV_PIX_FMT_YUV420P,
                                     src->width, src->height, AV_PIX_FMT_YUVJ420P,
                                     SWS_POINT, nullptr, nullptr, nullptr);
    if (!toJ) {
        av_frame_free(&j);
        return nullptr;
    }
    sws_scale(toJ, src->data, src->linesize, 0, src->height, j->data, j->linesize);
    sws_freeContext(toJ);

    AVCodecContext *ec = avcodec_alloc_context3(enc);
    if (!ec) {
        av_frame_free(&j);
        return nullptr;
    }
    ec->width = src->width;
    ec->height = src->height;
    ec->pix_fmt = AV_PIX_FMT_YUVJ420P;
    ec->time_base = AVRational{1, 25};
    ec->flags |= AV_CODEC_FLAG_QSCALE;
    ec->global_quality = FF_QP2LAMBDA * qscale;
    // Jedno vlákno: jde o jediný snímek, takže paralelizace nic nepřinese, a
    // hlavně je výsledek zaručeně stejný při každém spuštění. Na tom tady
    // záleží — kdyby varianta jednou vyšla a podruhé ne, lišila by se i
    // struktura výsledného videa a s ní i to, jestli ho Raspberry dohraje.
    ec->thread_count = 1;
    if (avcodec_open2(ec, enc, nullptr) < 0) {
        avcodec_free_context(&ec);
        av_frame_free(&j);
        return nullptr;
    }
    j->quality = ec->global_quality;

    AVPacket *pkt = av_packet_alloc();
    AVFrame *decoded = av_frame_alloc();
    AVFrame *out = nullptr;
    // Po flushi se na packet čeká ve smyčce — encoder smí prvně vrátit
    // EAGAIN, než snímek dokončí. Dřív se tu volalo receive_packet jen
    // jednou a při EAGAIN se varianta tiše zahodila (použil se místo ní
    // nezměněný obrázek), takže výstup appky nebyl reprodukovatelný.
    bool havePacket = false;
    if (pkt && decoded && avcodec_send_frame(ec, j) >= 0 &&
        avcodec_send_frame(ec, nullptr) >= 0) {
        while (true) {
            const int ret = avcodec_receive_packet(ec, pkt);
            if (ret == 0) { havePacket = true; break; }
            if (ret != AVERROR(EAGAIN)) break;  // EOF nebo skutečná chyba
        }
    }
    if (havePacket) {
        AVCodecContext *dc = avcodec_alloc_context3(dec);
        if (dc) dc->thread_count = 1;
        if (dc && avcodec_open2(dc, dec, nullptr) >= 0 &&
            avcodec_send_packet(dc, pkt) >= 0 && avcodec_receive_frame(dc, decoded) == 0) {
            out = allocYuv(src->width, src->height);
            if (out) {
                SwsContext *back = sws_getContext(
                    decoded->width, decoded->height,
                    static_cast<AVPixelFormat>(decoded->format),
                    src->width, src->height, AV_PIX_FMT_YUV420P,
                    SWS_POINT, nullptr, nullptr, nullptr);
                if (back) {
                    sws_scale(back, decoded->data, decoded->linesize, 0, decoded->height,
                              out->data, out->linesize);
                    sws_freeContext(back);
                } else {
                    av_frame_free(&out);
                }
            }
        }
        if (dc) avcodec_free_context(&dc);
    }
    av_frame_free(&decoded);
    av_packet_free(&pkt);
    avcodec_free_context(&ec);
    av_frame_free(&j);
    return out;
}

// Průměrná velikost rozdílu mezi sousedními vzorky jasu — jednoduchá míra
// "kolik je v obrázku detailu". Fotky a grafika s kresbou vycházejí nad 4,
// plynulý přechod kolem 0,06, jednolitá plocha přesně 0. Podle toho se volí
// rozvrh variant (viz variantForFrame níž) — každý z těch dvou případů
// potřebuje jiný a oba jsou ověřené na Raspberry.
double meanLumaGradient(const AVFrame *f) {
    if (!f || f->width < 2 || f->height < 2) return 0.0;
    int64_t sum = 0;
    int64_t count = 0;
    for (int y = 0; y < f->height; ++y) {
        const uint8_t *row = f->data[0] + static_cast<size_t>(y) * f->linesize[0];
        const uint8_t *below = (y + 1 < f->height)
                                   ? row + f->linesize[0]
                                   : nullptr;
        for (int x = 0; x + 1 < f->width; ++x) {
            sum += std::abs(static_cast<int>(row[x + 1]) - static_cast<int>(row[x]));
            ++count;
            if (below) {
                sum += std::abs(static_cast<int>(below[x]) - static_cast<int>(row[x]));
                ++count;
            }
        }
    }
    return count > 0 ? static_cast<double>(sum) / static_cast<double>(count) : 0.0;
}

// Přimíchá do snímku deterministický šum ±1 do zhruba osminy vzorků.
// Samotná JPEG rekvantizace (requantized výš) totiž u obrázků bez detailu
// nic nezmění — jednolitá plocha i plynulý přechod se zakódují prakticky
// stejně při jakékoli kvalitě — a video by pak na Raspberry nedohrálo do
// konce (viz variantForFrame níž). Šum ±1 z 255 je okem nerozeznatelný
// (ověřeno na jednobarevném obrázku: odchylka ve výsledném videu max 3
// úrovně, průměrně 0,15), u fotek se navíc ztratí v rekvantizaci.
void addSubtleNoise(AVFrame *variant, int seed) {
    if (!variant) return;
    uint32_t state = 0x9E3779B9u * static_cast<uint32_t>(seed + 1);
    auto next = [&state]() {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return state;
    };
    for (int y = 0; y < variant->height; ++y) {
        uint8_t *row = variant->data[0] + static_cast<size_t>(y) * variant->linesize[0];
        for (int x = 0; x < variant->width; ++x) {
            const uint32_t r = next();
            if ((r & 7u) != 0) continue;  // ~1/8 vzorků
            const int delta = ((r >> 3) & 1u) ? 1 : -1;
            row[x] = static_cast<uint8_t>(std::clamp(static_cast<int>(row[x]) + delta, 16, 235));
        }
    }
}

// Který snímek videa dostane kterou variantu obrazu (viz addSubtleNoise a
// requantized výš) — varianty se střídají dokola po celé délce videa.
//
// PROČ TO VŮBEC DĚLÁME — jinak by stačilo poslat jeden snímek totalFrames×:
// Raspberry Pi 3 B+ (omxplayer/VideoCore IV), na kterém zákazník videa
// přehrává, NEDOHRAJE video, jehož snímky jsou navzájem identické. H.264 je
// zakóduje jako prázdné "skip" snímky (~76 B) a přehrávání skončí zhruba
// o 2 s dřív, než odpovídá skutečné délce. Ověřeno experimentálně: tentýž
// obrázek zopakovaný 300× hraje ~8 s, zatímco snímky s drobnými odlišnostmi
// hrají celých 10 s — při naprosto stejném nastavení kódování, stejném
// kontejneru, bit po bitu shodných SPS hlavičkách i časovacích tabulkách.
// (Že problém není v kódování ani kontejneru, potvrdilo i to, že funkční
// referenční soubor přebalený i překódovaný touhle appkou hraje správně.)
//
// Rozhodující je, aby větší snímky vznikaly i v POSLEDNÍ třetině videa.
// Když jsou odlišnosti jen v úvodu, Raspberry ukončí přehrávání kolem
// 250. snímku (~8 s) — ověřeno na jednobarevném obrázku, u kterého se do
// závěru nic nepromítne. Střídání dokola po celé délce tomu předchází
// spolehlivě u všech typů předloh (fotka, plynulý přechod, jednolitá
// plocha, šum) — u každé z nich vyjdou velké snímky až do konce.
//
// Každá změna musí být NOVÝ stav, ne návrat k dřívějšímu — jinak si ho
// x264 levně předpoví z předchozího snímku (B-snímky vidí i dopředu) a
// větší snímek, o který jde, vůbec nevznikne. Proto varianty s klesající
// kvalitou a perioda 9 snímků: než se řada zopakuje, uplyne 54 snímků,
// což je mimo dosah referenčních snímků enkodéru.
//
// Odchylky jsou okem nerozeznatelné — jde jen o jinou kvantizaci DCT bloků
// a šum ±1 z 255. Cenou je větší výsledný soubor (kolem 7 MB místo 3 MB
// pro 10 s FullHD), protože enkodér nemůže použít prázdné snímky.
constexpr int kVariantCount = 6;
constexpr int64_t kVariantPeriod = 9;   // po kolika snímcích se varianta mění
constexpr double kLowDetailGradient = 1.0;

int variantForFrame(int64_t i, bool lowDetail) {
    if (lowDetail) {
        // Bez detailu není co dopřesňovat — odlišnosti musí být po celé
        // délce, jinak v závěru videa nevznikne nic (viz komentář výš).
        return static_cast<int>((i / kVariantPeriod) % kVariantCount);
    }
    // Obrázek s detailem: stačí odlišnosti v úvodu, zbytek videa si
    // rate control dopřesňuje sám. Od pozice 36 dál jde čistý, nedotčený
    // obrázek, takže přes 85 % délky má plnou kvalitu.
    if (i < 18) return 0;
    if (i == 18) return 1;
    if (i == 19) return 2;
    if (i == 20) return 3;
    if (i < 28) return 4;
    if (i < 36) return 5;
    return -1;  // čistý obrázek
}

// Pošle celou sekvenci snímků do už otevřeného encoderu. `onPacket` dostane
// každý vzniklý packet (zápis, nebo zahození v 1. průchodu), `onProgress`
// se volá před každým snímkem (postup + zrušení uživatelem).
bool encodeSequence(AVCodecContext *codecCtx, int64_t totalFrames, AVFrame *clean,
                    const std::vector<AVFrame *> &variants, bool lowDetail,
                    const std::function<bool(AVPacket *)> &onPacket,
                    const std::function<bool(int64_t)> &onProgress,
                    std::string &error) {
    AVPacket *pkt = av_packet_alloc();
    if (!pkt) {
        error = "Nepodařilo se alokovat packet.";
        return false;
    }
    bool ok = true;

    auto drain = [&]() -> bool {
        while (true) {
            const int ret = avcodec_receive_packet(codecCtx, pkt);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) return true;
            if (ret < 0) {
                error = "Chyba při enkódování: " + avErr(ret);
                return false;
            }
            const bool cont = onPacket(pkt);
            av_packet_unref(pkt);
            if (!cont) return false;
        }
    };

    for (int64_t i = 0; ok && i < totalFrames; ++i) {
        if (!onProgress(i)) {
            error = "Zrušeno uživatelem.";
            ok = false;
            break;
        }
        const int v = variantForFrame(i, lowDetail);
        AVFrame *frame = clean;
        if (v >= 0 && static_cast<size_t>(v) < variants.size() && variants[static_cast<size_t>(v)]) {
            frame = variants[static_cast<size_t>(v)];
        }
        frame->pts = i;
        const int sendRet = avcodec_send_frame(codecCtx, frame);
        if (sendRet < 0) {
            error = "Chyba při odeslání snímku do encoderu: " + avErr(sendRet);
            ok = false;
            break;
        }
        ok = drain();
    }
    if (ok) {
        avcodec_send_frame(codecCtx, nullptr);  // flush
        ok = drain();
    }

    av_packet_free(&pkt);
    return ok;
}

}  // namespace

std::string ImageToVideoEncoder::encode(const FrameConverter::RgbaImage &image,
                                        const ImageToVideoSettings &settings,
                                        const std::string &outputPath,
                                        ProgressCallback progress,
                                        PauseCallback waitIfPaused) {
    if (!image.isValid()) {
        return "Neplatný vstupní obrázek.";
    }

    // Cílový rozměr — 0/0 znamená beze změny (Originální), jinak už
    // dopočítaný fit-to-box rozměr od volajícího. Zaokrouhlit na sudé
    // číslo je nutné (H.264/yuv420p vyžaduje sudou šířku i výšku).
    int dstW = settings.targetWidth > 0 ? settings.targetWidth : image.width;
    int dstH = settings.targetHeight > 0 ? settings.targetHeight : image.height;
    dstW -= dstW % 2;
    dstH -= dstH % 2;
    if (dstW <= 0 || dstH <= 0) {
        return "Neplatný cílový rozměr videa.";
    }

    // Zdrojový RGBA → cílový YUV420P, jeden přepočet. Tenhle snímek pak jde
    // do encoderu po celou délku videa, jen s odchylkami podle rozvrhu
    // variant (viz variantForFrame výš).
    AVFrame *srcFrame = wrapRgba(image);
    AVFrame *clean = allocYuv(dstW, dstH);
    if (!srcFrame || !clean) {
        if (srcFrame) av_frame_free(&srcFrame);
        if (clean) av_frame_free(&clean);
        return "Nepodařilo se alokovat frame.";
    }
    SwsContext *sws = sws_getContext(image.width, image.height, AV_PIX_FMT_RGBA,
                                     dstW, dstH, AV_PIX_FMT_YUV420P,
                                     SWS_LANCZOS, nullptr, nullptr, nullptr);
    if (!sws) {
        av_frame_free(&srcFrame);
        av_frame_free(&clean);
        return "Nepodařilo se vytvořit škálovací kontext.";
    }
    sws_scale(sws, srcFrame->data, srcFrame->linesize, 0, image.height,
              clean->data, clean->linesize);
    sws_freeContext(sws);
    av_frame_free(&srcFrame);

    // Šum má smysl jen u předloh bez detailu — u fotky ho rekvantizace
    // stejně přebije a jen by zbytečně nafoukla soubor.
    const bool lowDetail = meanLumaGradient(clean) < kLowDetailGradient;

    // Varianty pro úvodní snímky — klesající kvalita, aby každá byla NOVÝ
    // stav (viz komentář u variantForFrame).
    static constexpr int kQscales[kVariantCount] = {4, 5, 6, 7, 8, 9};

    std::vector<AVFrame *> variants;
    variants.reserve(kVariantCount);
    for (int i = 0; i < kVariantCount; ++i) {
        AVFrame *v = requantized(clean, kQscales[i]);
        // Šum má smysl jen u periodického rozvrhu — u detailní předlohy ho
        // rekvantizace stejně přebije a jen by zbytečně nafoukla soubor.
        if (lowDetail) addSubtleNoise(v, i);
        variants.push_back(v);
    }

    const int64_t totalFrames =
        static_cast<int64_t>(settings.durationSeconds) * settings.fps;
    const std::string statsPath = makeStatsPath();

    auto cleanupAll = [&]() {
        for (AVFrame *f : variants) {
            if (f) av_frame_free(&f);
        }
        variants.clear();
        av_frame_free(&clean);
        VideoEncoderCommon::removeTwoPassStats(statsPath);
    };

    std::string error;

    // --- 1. průchod (2-pass ABR): jen sběr rate-control statistik, žádný
    // muxer ani zápis videa — packety se zahazují.
    {
        const AVCodec *codec =
            avcodec_find_encoder_by_name(settings.useH265 ? "libx265" : "libx264");
        if (!codec) {
            cleanupAll();
            return settings.useH265
                       ? "H.265 encoder (libx265) není v této sestavě FFmpeg dostupný."
                       : "H.264 encoder (libx264) není v této sestavě FFmpeg dostupný.";
        }
        AVCodecContext *pass1 = avcodec_alloc_context3(codec);
        if (!pass1) {
            cleanupAll();
            return "Nepodařilo se alokovat kodek (1. průchod).";
        }
        pass1->width = dstW;
        pass1->height = dstH;
        pass1->time_base = AVRational{1, settings.fps};
        pass1->framerate = AVRational{settings.fps, 1};
        pass1->pix_fmt = AV_PIX_FMT_YUV420P;
        pass1->bit_rate = settings.bitrateBps;
        // Rate control i profil/level MUSÍ být v obou průchodech shodné —
        // statistiky z prvního průchodu druhý používá k rozvržení bitů, a
        // když první počítá bez stropu na datový tok, vyjde druhému jiné
        // rozložení, než jaké má ověřená kombinace nastavení. Konkrétně se
        // tím ztratily velké snímky v poslední třetině videa a Raspberry
        // pak přehrávání ukončilo kolem 250. snímku (~8 s).
        // Hodnoty musí zůstat shodné se 2. průchodem — vysvětlení, proč zrovna
        // tyhle, je u setupEncoderContext() ve VideoEncoderCommon.cpp.
        pass1->rc_max_rate = 24000000;
        pass1->rc_buffer_size = 8000000;
        if (settings.useH265) {
            pass1->profile = AV_PROFILE_HEVC_MAIN;
            pass1->level = VideoEncoderCommon::computeHevcLevel(dstW, dstH, settings.fps);
        } else {
            pass1->profile = AV_PROFILE_H264_HIGH;
            pass1->level = VideoEncoderCommon::computeH264Level(dstW, dstH, settings.fps);
        }
        // Jedno vlákno kvůli REPRODUKOVATELNOSTI. Vícevláknové x264 dá při
        // každém spuštění mírně jiný výsledek (ověřeno: tři běhy nad týmž
        // obrázkem = tři různé soubory), protože se souběžně zpracované
        // snímky ovlivňují v rozvržení bitů. U videa z obrázku na tom
        // záleží víc než jinde: rozdíl rozhoduje o tom, jestli ho Raspberry
        // dohraje do konce (viz variantForFrame), takže by video jednou
        // hrálo a podruhé ne. Zkoušeno i AV_CODEC_FLAG_BITEXACT a
        // sliced-threads/lookahead-threads — determinismus zajistí až
        // jedno vlákno. Kódování tím trvá zhruba 2,5× déle (16 s místo 7 s
        // pro 10s FullHD video), což je u dvouprůchodového veryslow
        // přijatelné. Ostatních nástrojů appky se to netýká.
        pass1->thread_count = 1;
        pass1->flags |= AV_CODEC_FLAG_PASS1;
        av_opt_set(pass1->priv_data, "preset", "veryslow", 0);
        // Bez explicitní cesty by si x264/x265 zkusil zapsat stats soubor do
        // aktuálního pracovního adresáře appky, kam GUI aplikace nemusí mít
        // právo zapisovat (avcodec_open2 by pak selhalo).
        const std::string statsError =
            VideoEncoderCommon::applyTwoPassStats(pass1, settings.useH265, statsPath);
        if (!statsError.empty()) {
            avcodec_free_context(&pass1);
            cleanupAll();
            return statsError;
        }
        if (avcodec_open2(pass1, codec, nullptr) < 0) {
            avcodec_free_context(&pass1);
            cleanupAll();
            return "Nepodařilo se otevřít encoder pro první průchod (2-pass).";
        }

        const bool ok = encodeSequence(
            pass1, totalFrames, clean, variants, lowDetail,
            /*onPacket=*/[](AVPacket *) { return true; },  // 1. průchod nic nezapisuje
            /*onProgress=*/[&](int64_t i) {
                if (waitIfPaused) waitIfPaused();
                // 1. průchod je první polovina postupu — 0-50 %.
                return !progress || progress(static_cast<int>(i * 50 / totalFrames));
            },
            error);
        avcodec_free_context(&pass1);
        if (!ok) {
            // outputPath se v 1. průchodu ještě vůbec neotevřel (píše se jen
            // stats soubor) — mazat ho by zničilo cizí, už existující soubor.
            cleanupAll();
            return error;
        }
    }

    // --- 2. průchod: skutečný výstup.
    VideoEncoderCommon::EncoderSetup setup;
    error = VideoEncoderCommon::setupEncoderContext(
        outputPath, settings.useH265, dstW, dstH, settings.fps, settings.bitrateBps, setup,
        &statsPath, /*shortGop=*/false);
    if (!error.empty()) {
        cleanupAll();
        return error;
    }

    error = VideoEncoderCommon::openAndWriteHeader(setup, outputPath);
    if (!error.empty()) {
        VideoEncoderCommon::teardown(setup);
        VideoEncoderCommon::cleanupOnError(outputPath, error);
        cleanupAll();
        return error;
    }

    AVCodecContext *codecCtx = setup.codecCtx;
    AVStream *stream = setup.stream;

    const bool ok = encodeSequence(
        codecCtx, totalFrames, clean, variants, lowDetail,
        /*onPacket=*/[&](AVPacket *pkt) {
            av_packet_rescale_ts(pkt, codecCtx->time_base, stream->time_base);
            // Muxer počítá celkovou délku stopy z pts posledního snímku, ne
            // z pts + jeho vlastní délky — bez explicitního duration by tak
            // výsledný soubor byl o přesně 1 snímek kratší, než zadaná délka.
            // mov muxer navíc během avformat_write_header() může
            // stream->time_base sám změnit (typicky z {1,fps} na jemnější
            // interní časovou základnu) — proto se délka 1 snímku vždy
            // dopočítá přes stávající stream->time_base, ne natvrdo jako 1.
            pkt->duration = av_rescale_q(1, codecCtx->time_base, stream->time_base);
            pkt->stream_index = stream->index;
            const int writeRet = av_interleaved_write_frame(setup.fmtCtx, pkt);
            if (writeRet < 0) {
                error = "Chyba při zápisu videa (možná nedostupné cílové úložiště): " +
                        avErr(writeRet);
                return false;
            }
            return true;
        },
        /*onProgress=*/[&](int64_t i) {
            if (waitIfPaused) waitIfPaused();
            // 2. průchod navazuje na 50-100 %.
            return !progress || progress(50 + static_cast<int>(i * 50 / totalFrames));
        },
        error);

    if (ok) {
        av_write_trailer(setup.fmtCtx);
    }

    VideoEncoderCommon::teardown(setup);
    cleanupAll();

    // Chyba nebo zrušení uprostřed enkódování — smazat torzo souboru, ať
    // v cílové složce nezůstane nedokončený/poškozený výstup.
    VideoEncoderCommon::cleanupOnError(outputPath, error);

    return error;
}

bool ImageToVideoEncoder::intermediateSupportsSize(const FrameConverter::RgbaImage &image,
                                                   const ImageToVideoSettings &settings) {
    int w = settings.targetWidth > 0 ? settings.targetWidth : image.width;
    int h = settings.targetHeight > 0 ? settings.targetHeight : image.height;
    w -= w % 2;
    h -= h % 2;
    // MPEG-2 encoder (mpeg12enc) odmítne rozměr větší než 16383 a šířku či
    // výšku dělitelnou 4096.
    return w <= 16383 && h <= 16383 && w % 4096 != 0 && h % 4096 != 0;
}

std::string ImageToVideoEncoder::encodeLossyIntermediate(const FrameConverter::RgbaImage &image,
                                                         const ImageToVideoSettings &settings,
                                                         const std::string &outputPath,
                                                         ProgressCallback progress,
                                                         PauseCallback waitIfPaused) {
    if (!image.isValid()) {
        return "Neplatný vstupní obrázek.";
    }

    int dstW = settings.targetWidth > 0 ? settings.targetWidth : image.width;
    int dstH = settings.targetHeight > 0 ? settings.targetHeight : image.height;
    dstW -= dstW % 2;
    dstH -= dstH % 2;
    if (dstW <= 0 || dstH <= 0) {
        return "Neplatný cílový rozměr videa.";
    }

    AVFrame *srcFrame = wrapRgba(image);
    AVFrame *clean = allocYuv(dstW, dstH);
    if (!srcFrame || !clean) {
        if (srcFrame) av_frame_free(&srcFrame);
        if (clean) av_frame_free(&clean);
        return "Nepodařilo se alokovat frame.";
    }
    SwsContext *sws = sws_getContext(image.width, image.height, AV_PIX_FMT_RGBA,
                                     dstW, dstH, AV_PIX_FMT_YUV420P,
                                     SWS_LANCZOS, nullptr, nullptr, nullptr);
    if (!sws) {
        av_frame_free(&srcFrame);
        av_frame_free(&clean);
        return "Nepodařilo se vytvořit škálovací kontext.";
    }
    sws_scale(sws, srcFrame->data, srcFrame->linesize, 0, image.height,
              clean->data, clean->linesize);
    sws_freeContext(sws);
    av_frame_free(&srcFrame);

    const AVCodec *codec = avcodec_find_encoder_by_name("mpeg2video");
    if (!codec) {
        av_frame_free(&clean);
        return "MPEG-2 encoder není v této sestavě FFmpeg dostupný.";
    }
    AVCodecContext *ec = avcodec_alloc_context3(codec);
    if (!ec) {
        av_frame_free(&clean);
        return "Nepodařilo se alokovat kodek (mezikrok).";
    }
    ec->width = dstW;
    ec->height = dstH;
    ec->time_base = AVRational{1, settings.fps};
    ec->framerate = AVRational{settings.fps, 1};
    ec->pix_fmt = AV_PIX_FMT_YUV420P;
    // Datový tok vysoko nad reálnou potřebou — kvalitu tak určuje jen
    // qmax (viz níž), GOP 12 snímků, bez B-snímků.
    ec->bit_rate = std::min<int64_t>(
        static_cast<int64_t>(dstW) * dstH * settings.fps, INT_MAX / 2);
    ec->gop_size = 12;
    ec->max_b_frames = 0;
    ec->qmin = 1;
    // MPEG-2 místo MPEG-4: při srovnatelné obrazové kvalitě dá měřitelně
    // víc reálně odlišných snímků po dekódování (změřeno: PSNR 45,8 dB a
    // 18 různých snímků ze 300 vs. MPEG-4 se srovnatelnou kvalitou a jen
    // 9 odlišnými) — beze změny rychlosti, appka MPEG-2 už uměla
    // (vestavěný FFmpeg kodek, žádná nová závislost).
    //
    // qmax=3 je ta samá páka jako qmin výš u MPEG-4 byla bezzubá: bez
    // stropu si kodek i s obřím bit_rate stropem sám zvolí kvantizér podle
    // odhadu složitosti obrazu (u statického snímku nízké), qmax mu horní
    // hranici vynutí. Nižší qmax = lepší kvalita, ale i míň odlišných
    // snímků (viz kNoiseVariantCount/kLowDetailGradient — stejný
    // kompromis, jen jiná páka) — 3 je vyvážený bod, ověřený na obou
    // předlohách, na kterých appka dřív u části zařízení selhávala.
    ec->qmax = 3;
    ec->thread_count = 1;
    if (avcodec_open2(ec, codec, nullptr) < 0) {
        avcodec_free_context(&ec);
        av_frame_free(&clean);
        return "Nepodařilo se otevřít MPEG-2 encoder (mezikrok).";
    }

    AVFormatContext *fmtCtx = nullptr;
    avformat_alloc_output_context2(&fmtCtx, nullptr, "mp4", outputPath.c_str());
    if (!fmtCtx) {
        avcodec_free_context(&ec);
        av_frame_free(&clean);
        return "Nepodařilo se vytvořit výstupní MP4 kontejner (mezikrok).";
    }
    AVStream *stream = avformat_new_stream(fmtCtx, nullptr);
    if (!stream) {
        avcodec_free_context(&ec);
        av_frame_free(&clean);
        avformat_free_context(fmtCtx);
        return "Nepodařilo se vytvořit video stream (mezikrok).";
    }
    avcodec_parameters_from_context(stream->codecpar, ec);
    stream->time_base = ec->time_base;

    std::string error;
    if (!(fmtCtx->oformat->flags & AVFMT_NOFILE)) {
        if (avio_open(&fmtCtx->pb, outputPath.c_str(), AVIO_FLAG_WRITE) < 0) {
            error = "Nepodařilo se otevřít dočasný soubor (mezikrok).";
        }
    }
    if (error.empty() && avformat_write_header(fmtCtx, nullptr) < 0) {
        error = "Nepodařilo se zapsat hlavičku dočasného souboru (mezikrok).";
    }

    AVPacket *pkt = av_packet_alloc();
    const int64_t totalFrames = static_cast<int64_t>(settings.durationSeconds) * settings.fps;
    if (error.empty() && pkt) {
        auto drain = [&]() -> bool {
            while (true) {
                const int ret = avcodec_receive_packet(ec, pkt);
                if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) return true;
                if (ret < 0) {
                    error = "Chyba při kódování mezikroku: " + avErr(ret);
                    return false;
                }
                av_packet_rescale_ts(pkt, ec->time_base, stream->time_base);
                // Bez explicitního duration by muxer počítal celkovou délku
                // stopy jen z pts posledního snímku, ne z pts + jeho délky —
                // výsledek by byl o přesně 1 snímek kratší, než kolik jich
                // je skutečně zapsáno (stejná past chyba jako jinde v appce,
                // viz VideoToH26xEncoder).
                pkt->duration = av_rescale_q(1, ec->time_base, stream->time_base);
                pkt->stream_index = stream->index;
                const int writeRet = av_interleaved_write_frame(fmtCtx, pkt);
                av_packet_unref(pkt);
                if (writeRet < 0) {
                    error = "Chyba při zápisu mezikroku: " + avErr(writeRet);
                    return false;
                }
            }
        };
        for (int64_t i = 0; error.empty() && i < totalFrames; ++i) {
            if (waitIfPaused) waitIfPaused();
            if (progress && !progress(static_cast<int>(i * 100 / totalFrames))) {
                error = "Zrušeno uživatelem.";
                break;
            }
            clean->pts = i;
            const int sendRet = avcodec_send_frame(ec, clean);
            if (sendRet < 0) {
                error = "Chyba při odeslání snímku do mezikroku: " + avErr(sendRet);
                break;
            }
            if (!drain()) break;
        }
        if (error.empty()) {
            avcodec_send_frame(ec, nullptr);
            drain();
        }
    } else if (error.empty()) {
        error = "Nepodařilo se alokovat packet (mezikrok).";
    }

    if (error.empty()) {
        const int trailerRet = av_write_trailer(fmtCtx);
        if (trailerRet < 0) {
            error = "Chyba při dokončení dočasného souboru (mezikrok): " + avErr(trailerRet);
        }
    }
    if (pkt) av_packet_free(&pkt);
    if (!(fmtCtx->oformat->flags & AVFMT_NOFILE) && fmtCtx->pb) {
        const int closeRet = avio_closep(&fmtCtx->pb);
        if (closeRet < 0 && error.empty()) {
            error = "Chyba při zavření dočasného souboru (mezikrok): " + avErr(closeRet);
        }
    }
    avformat_free_context(fmtCtx);
    avcodec_free_context(&ec);
    av_frame_free(&clean);

    if (!error.empty()) {
        PathIO::removeFile(outputPath);
    }
    return error;
}

std::string ImageToVideoEncoder::verify(const std::string &path, const ImageToVideoSettings &settings) {
    VideoEncoderCommon::OutputVerifySpec spec;
    spec.expectedCodec = settings.useH265 ? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264;
    spec.expectedFrames = static_cast<int64_t>(settings.durationSeconds) * settings.fps;
    // Délka i počet snímků jsou z celočíselného zadání (sekundy × fps) —
    // přesná shoda, žádné zaokrouhlování na mřížku snímků.
    spec.minDurationSeconds = settings.durationSeconds;
    spec.maxDurationSeconds = settings.durationSeconds;
    spec.durationMismatchMessage =
        "Délka videa neodpovídá očekávané hodnotě — soubor je pravděpodobně poškozený.";
    return VideoEncoderCommon::verifyOutput(path, spec);
}
