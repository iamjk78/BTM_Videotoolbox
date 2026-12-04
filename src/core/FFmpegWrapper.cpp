#include "FFmpegWrapper.hpp"
#include "PathIO.hpp"
#include "VideoEncoderCommon.hpp"
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>

namespace {
// Přečte 32bitové číslo velké endian (formát boxů v MP4/MOV souborech).
uint32_t readBE32(const uint8_t *buf) {
    return (static_cast<uint32_t>(buf[0]) << 24) |
           (static_cast<uint32_t>(buf[1]) << 16) |
           (static_cast<uint32_t>(buf[2]) << 8) |
            static_cast<uint32_t>(buf[3]);
}

uint64_t readBE64(const uint8_t *buf) {
    uint64_t hi = readBE32(buf);
    uint64_t lo = readBE32(buf + 4);
    return (hi << 32) | lo;
}

// "Faststart" — jestli moov box (metadata) leží před mdat boxem (samotná
// data) v MP4/MOV souboru. Čistě strukturální kontrola nad syrovým
// souborem (boxy: 4B velikost + 4B typ), FFmpeg pro tohle nemá vlastní
// příznak. applicable = false, pokud se nepodařilo najít ani jeden z
// boxů (typicky ne-ISOBMFF kontejner, kde koncept faststart nedává smysl).
bool detectMp4FastStart(const std::string &path, bool &applicable) {
    applicable = false;
    // Přes avio, ne std::ifstream — ten by na Windows u cesty s diakritikou
    // soubor neotevřel a "faststart" by se tvářil jako nezjistitelný.
    AVIOContext *file = nullptr;
    if (avio_open(&file, path.c_str(), AVIO_FLAG_READ) < 0) {
        return false;
    }

    // Vstup je nedůvěryhodný (velikosti boxů čteme přímo ze souboru), proto
    // strop počtu boxů i kontrola přetečení offsetu — poškozený/podvržený
    // soubor jinak mohl smyčku protáhnout nebo přetéct int64.
    constexpr int kMaxBoxes = 10000;

    int64_t moovOffset = -1;
    int64_t mdatOffset = -1;
    int64_t offset = 0;
    uint8_t header[8];

    for (int box = 0; box < kMaxBoxes; ++box) {
        if (avio_seek(file, offset, SEEK_SET) < 0 || avio_read(file, header, 8) != 8) {
            break;
        }
        uint64_t boxSize = readBE32(header);
        const std::string boxType(reinterpret_cast<const char *>(header) + 4, 4);
        int64_t headerLen = 8;

        if (boxSize == 1) {
            uint8_t ext[8];
            if (avio_read(file, ext, 8) != 8) break;
            boxSize = readBE64(ext);
            headerLen = 16;
        } else if (boxSize == 0) {
            break;  // poslední box, sahá až do konce souboru
        }

        if (boxType == "moov" && moovOffset < 0) {
            moovOffset = offset;
            applicable = true;
        } else if (boxType == "mdat" && mdatOffset < 0) {
            mdatOffset = offset;
            applicable = true;
        }

        if (boxSize < static_cast<uint64_t>(headerLen)) break;  // poškozený box
        if (moovOffset >= 0 && mdatOffset >= 0) break;

        // Posun na další box jen když se vejde do int64 (jinak je velikost
        // boxu evidentně nesmyslná a další čtení by stejně selhalo).
        if (boxSize > static_cast<uint64_t>(std::numeric_limits<int64_t>::max() - offset)) {
            break;
        }
        offset += static_cast<int64_t>(boxSize);
    }

    avio_closep(&file);

    if (!applicable || moovOffset < 0) {
        return false;
    }
    if (mdatOffset < 0) {
        return true;  // mdat se v naskenované části nenašel — moov je jistě první
    }
    return moovOffset < mdatOffset;
}
}

FFmpegWrapper::FFmpegWrapper() = default;

FFmpegWrapper::~FFmpegWrapper() {
    closeFile();
}

void FFmpegWrapper::setAbortFlag(const std::atomic<bool> *abortFlag) {
    m_abortFlag = abortFlag;
    // Už otevřený kontext má ukazatel v opaque — musí se přepsat taky,
    // jinak by po zrušení příznaku visel na uvolněné paměti.
    if (m_formatCtx && m_formatCtx->interrupt_callback.callback) {
        m_formatCtx->interrupt_callback.opaque =
            const_cast<void *>(static_cast<const void *>(abortFlag));
    }
}

void FFmpegWrapper::openFile(const std::string &filePath) {
    closeFile();

    // Rychlá předkontrola (#25) — prázdný/neexistující soubor odmítnout
    // hned s jasnou hláškou, ne s obecnou FFmpeg chybou. Přes PathIO, ne
    // std::filesystem — to na Windows bere úzkou cestu ve výchozí kódové
    // stránce procesu, takže u UTF-8 cesty s diakritikou hlásilo chybu
    // i u existujícího souboru a appka video vůbec neotevřela.
    const int64_t fileSize = PathIO::fileSize(filePath);
    if (fileSize < 0) {
        throw FFmpegException("Soubor neexistuje nebo se nedá přečíst: " + filePath);
    }
    if (fileSize == 0) {
        throw FFmpegException("Soubor je prázdný (0 B): " + filePath);
    }

    // Kontext alokujeme sami, ať do něj jde ještě před otevřením vložit
    // interrupt callback — jinak by se avformat_open_input() u pomalého
    // síťového souboru nedal přerušit a čekání by se přeneslo na volajícího.
    if (m_abortFlag) {
        m_formatCtx = avformat_alloc_context();
        if (!m_formatCtx) {
            throw FFmpegException("Nepodařilo se alokovat FFmpeg kontext.");
        }
        m_formatCtx->interrupt_callback.callback = [](void *opaque) -> int {
            const auto *flag = static_cast<const std::atomic<bool> *>(opaque);
            return (flag && flag->load()) ? 1 : 0;
        };
        m_formatCtx->interrupt_callback.opaque =
            const_cast<void *>(static_cast<const void *>(m_abortFlag));
    }

    int ret = VideoEncoderCommon::openLocalInput(&m_formatCtx, filePath);
    if (ret < 0) {
        // avformat_open_input() při chybě kontext sám uvolní a vynuluje.
        m_formatCtx = nullptr;
        if (aborted()) {
            throw FFmpegException("Otevírání souboru bylo přerušeno.");
        }
        throw FFmpegException("Failed to open file: " + filePath);
    }

    if (avformat_find_stream_info(m_formatCtx, nullptr) < 0) {
        avformat_close_input(&m_formatCtx);
        m_formatCtx = nullptr;
        throw FFmpegException("Failed to find stream info: " + filePath);
    }

    m_videoStreamIdx = av_find_best_stream(m_formatCtx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (m_videoStreamIdx < 0) {
        avformat_close_input(&m_formatCtx);
        m_formatCtx = nullptr;
        throw FFmpegException("No video stream found: " + filePath);
    }
}

void FFmpegWrapper::closeFile() {
    if (m_formatCtx) {
        avformat_close_input(&m_formatCtx);
        m_formatCtx = nullptr;
    }
    m_videoStreamIdx = -1;
}

VideoMetadata FFmpegWrapper::getMetadata(bool analyzeExtendedInfo) const {
    VideoMetadata meta;
    if (!m_formatCtx || m_videoStreamIdx < 0) {
        return meta;
    }

    AVStream *stream = m_formatCtx->streams[m_videoStreamIdx];
    const AVCodecParameters *codecpar = stream->codecpar;

    if (m_formatCtx->url) {
        meta.filePath = m_formatCtx->url;
    }
    meta.width = codecpar->width;
    meta.height = codecpar->height;
    // U některých kontejnerů/streamů délka známá není (AV_NOPTS_VALUE =
    // INT64_MIN) — bez téhle kontroly by násobení přeteklo (nedefinované
    // chování) a do UI i encoderu by propadla nesmyslná záporná délka.
    // 0 = "neznámá", volající to tak už umí (viz ComparisonEngine).
    if (m_formatCtx->duration != AV_NOPTS_VALUE && m_formatCtx->duration > 0) {
        // Násobíme před dělením, jinak by se délka zaokrouhlila na celé sekundy
        // (duration je v jednotkách AV_TIME_BASE = mikrosekundy).
        meta.durationMs = m_formatCtx->duration * 1000 / AV_TIME_BASE;
    }

    // r_frame_rate je u VFR MP4 s timescale 1000 nesmyslných 1000/1, proto
    // dřív zkusíme avg_frame_rate; hodnoty mimo (0, 240] jsou neplatné.
    for (const AVRational rate : {stream->avg_frame_rate, stream->r_frame_rate}) {
        if (rate.num > 0 && rate.den > 0) {
            const double fps = av_q2d(rate);
            if (fps > 0.0 && fps <= 240.0) {
                meta.fps = fps;
                break;
            }
        }
    }
    meta.nbFrames = stream->nb_frames;

    // Codec name
    const AVCodec *codec = avcodec_find_decoder(codecpar->codec_id);
    if (codec) {
        meta.videoCodec = codec->name;
    }

    meta.videoBitRate = codecpar->bit_rate;
    // U některých kontejnerů (např. MKV) není bitrate uveden na streamu —
    // fallback na celkový bitrate kontejneru.
    if (meta.videoBitRate <= 0 && m_formatCtx->bit_rate > 0) {
        meta.videoBitRate = static_cast<int>(m_formatCtx->bit_rate);
    }

    // Velikost souboru — jen jeden stat() přes PathIO, ne drahá analýza,
    // takže se počítá vždy (potřebuje ji i MetadataPanel karty "Porovnání
    // videí", ne jen "Prozkoumat video" s analyzeExtendedInfo).
    if (!meta.filePath.empty()) {
        const int64_t size = PathIO::fileSize(meta.filePath);
        if (size >= 0) {
            meta.fileSizeBytes = size;
        }
    }

    // Vše od tohohle bodu je "doplňková" informace, kterou potřebuje jen
    // karta "Prozkoumat video" — ostatní nástroje (Porovnání videí…) ji
    // nevyužijí, proto se počítá jen na vyžádání (analyzeExtendedInfo),
    // ať se pro ně zbytečně nezjišťuje.
    if (analyzeExtendedInfo) {
        meta.containerBitRate = m_formatCtx->bit_rate;
        const char *pixName = av_get_pix_fmt_name((AVPixelFormat)codecpar->format);
        if (pixName) {
            meta.pixelFormat = pixName;
        }

        // Profil/level kodeku — dané přehrávače (levné mediaplayery,
        // Raspberry Pi…) často odmítnou vyšší profil/level.
        const char *profileName = avcodec_profile_name(codecpar->codec_id, codecpar->profile);
        if (profileName) {
            meta.videoProfile = profileName;
        }
        if (codecpar->level > 0) {
            meta.videoLevel = codecpar->level;
        }

        // Barevný prostor/rozsah.
        if (codecpar->color_space != AVCOL_SPC_UNSPECIFIED) {
            const char *csName = av_color_space_name(codecpar->color_space);
            if (csName) meta.colorSpace = csName;
        }
        if (codecpar->color_range != AVCOL_RANGE_UNSPECIFIED) {
            const char *crName = av_color_range_name(codecpar->color_range);
            if (crName) meta.colorRange = crName;
        }

        // Poměr stran zobrazeného obrazu — přes pixel aspect ratio, ne jen
        // prosté width:height (u nesquare pixelů by se lišilo).
        if (codecpar->width > 0 && codecpar->height > 0) {
            int sarNum = codecpar->sample_aspect_ratio.num;
            int sarDen = codecpar->sample_aspect_ratio.den;
            if (sarNum <= 0 || sarDen <= 0) {
                sarNum = 1;
                sarDen = 1;
            }
            int64_t dispW = static_cast<int64_t>(codecpar->width) * sarNum;
            int64_t dispH = static_cast<int64_t>(codecpar->height) * sarDen;
            const int64_t g = std::gcd(dispW, dispH);
            if (g > 0) {
                dispW /= g;
                dispH /= g;
                meta.displayAspectRatio = std::to_string(dispW) + ":" + std::to_string(dispH);
            }
        }

        // Rotační metadata (běžné u telefonních videí) — appka podle nich
        // obraz sama neotáčí, jen informuje.
        const AVPacketSideData *rotationSd = av_packet_side_data_get(
            codecpar->coded_side_data, codecpar->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX);
        if (rotationSd) {
            const int32_t *displayMatrix = reinterpret_cast<const int32_t *>(rotationSd->data);
            const double rotation = av_display_rotation_get(displayMatrix);
            if (!std::isnan(rotation)) {
                int deg = static_cast<int>(std::lround(rotation)) % 360;
                if (deg < 0) deg += 360;
                meta.rotationDegrees = deg;
            }
        }

        // Počet audio kanálů (mono/stereo/5.1…) — doplněk k audioCodec,
        // který se zjišťuje vždy (viz níže mimo tuhle podmínku).
        int extAudioIdx = av_find_best_stream(m_formatCtx, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
        if (extAudioIdx >= 0) {
            meta.audioChannels = m_formatCtx->streams[extAudioIdx]->codecpar->ch_layout.nb_channels;
        }

        // Kolik video/audio stop soubor obsahuje — appka vždy bere jen tu
        // "nejlepší", víc než jedna stopa může sama o sobě dělat problémy
        // některým přehrávačům.
        for (unsigned i = 0; i < m_formatCtx->nb_streams; ++i) {
            const AVMediaType type = m_formatCtx->streams[i]->codecpar->codec_type;
            if (type == AVMEDIA_TYPE_VIDEO) ++meta.videoStreamCount;
            else if (type == AVMEDIA_TYPE_AUDIO) ++meta.audioStreamCount;
        }

        // Format (container) — jen interně pro detekci faststart níž,
        // appka ho nikde nezobrazuje.
        std::string containerFormat;
        if (m_formatCtx->iformat && m_formatCtx->iformat->name) {
            containerFormat = m_formatCtx->iformat->name;
        }

        // Volné metadata tagy vložené programem, který soubor vytvořil/
        // exportoval — čistě dobrovolné, prázdné necháváme beze změny
        // (appka pak takový řádek v UI vůbec nezobrazí).
        auto getTag = [this](const char *key) -> std::string {
            const AVDictionaryEntry *entry = av_dict_get(m_formatCtx->metadata, key, nullptr, 0);
            return entry ? std::string(entry->value) : std::string();
        };
        meta.metaEncoder = getTag("encoder");
        if (meta.metaEncoder.empty()) {
            meta.metaEncoder = getTag("com.apple.quicktime.software");
        }
        meta.metaCreationTime = getTag("creation_time");
        meta.metaDeviceMake = getTag("com.apple.quicktime.make");
        meta.metaDeviceModel = getTag("com.apple.quicktime.model");
        meta.metaAuthor = getTag("artist");
        if (meta.metaAuthor.empty()) {
            meta.metaAuthor = getTag("author");
        }
        meta.metaCopyright = getTag("copyright");
        meta.metaComment = getTag("comment");

        // "Faststart" dává smysl jen u MP4/MOV kontejnerů (mov demuxer
        // se v FFmpeg registruje pod názvem "mov,mp4,m4a,3gp,3g2,mj2").
        if (!meta.filePath.empty()) {
            if (containerFormat.find("mov") != std::string::npos ||
                containerFormat.find("mp4") != std::string::npos) {
                meta.hasFastStart = detectMp4FastStart(meta.filePath, meta.fastStartApplicable);
            }
        }

        analyzeGopAndFrameRate(meta);
    }

    // Audio stopa (pokud existuje) — pro zobrazení ANO/NE, potřebuje
    // i MetadataPanel (Porovnání videí), proto se zjišťuje vždy.
    int audioIdx = av_find_best_stream(m_formatCtx, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (audioIdx >= 0) {
        const AVCodecParameters *aparams = m_formatCtx->streams[audioIdx]->codecpar;
        const AVCodec *acodec = avcodec_find_decoder(aparams->codec_id);
        meta.audioCodec = acodec ? acodec->name : "unknown";
        meta.audioBitRate = static_cast<int>(aparams->bit_rate);
        meta.audioSampleRate = aparams->sample_rate;
    }

    return meta;
}

namespace {

// B-snímky se dají spolehlivě zjistit jen rozborem skutečného bitstreamu
// (typ každého snímku podle NAL hlavičky), ne z hlavičky kontejneru — ta
// může být zavádějící (deklarovaný "reorder delay" v SPS zůstává nízký
// i při vysokém reálném počtu B-snímků v řadě, viz VideoMetadata::maxConsecutiveBFrames).
// Podporováno jen
// pro H.264/H.265 (pokrývá vše, co appka sama produkuje i naprostou
// většinu reálných souborů) — MP4/MOV ukládá NAL jednotky s délkovým
// prefixem (AVC), zatímco parser čeká Annex-B se startcody, proto se
// každý packet napřed převede přes *_mp4toannexb bitstream filter.
// Žádné dekódování pixelů, jen parsování hlaviček — levné jako zbytek
// týhle analýzy.
struct BFrameAnalyzer {
    AVBSFContext *bsf = nullptr;
    AVCodecParserContext *parser = nullptr;
    AVCodecContext *parserCtx = nullptr;
    AVPacket *filteredPkt = nullptr;
    int consecutiveB = 0;
    int maxConsecutiveB = 0;
    bool sawAnyFrame = false;

    bool init(const AVCodecParameters *codecpar) {
        const AVCodecID codecId = codecpar->codec_id;
        const char *bsfName = (codecId == AV_CODEC_ID_H264) ? "h264_mp4toannexb" :
                              (codecId == AV_CODEC_ID_HEVC) ? "hevc_mp4toannexb" : nullptr;
        if (!bsfName) {
            return false;
        }
        const AVBitStreamFilter *bsfFilter = av_bsf_get_by_name(bsfName);
        if (!bsfFilter || av_bsf_alloc(bsfFilter, &bsf) < 0) {
            return false;
        }
        if (avcodec_parameters_copy(bsf->par_in, codecpar) < 0 || av_bsf_init(bsf) < 0) {
            return false;
        }
        parser = av_parser_init(codecId);
        if (!parser) {
            return false;
        }
        // Každý filtrovaný packet je už kompletní snímek — bez tohohle by
        // parser čekal na začátek DALŠÍHO snímku, než by ten aktuální
        // vůbec vrátil (zpoždění o 1 snímek napříč celým souborem).
        parser->flags |= PARSER_FLAG_COMPLETE_FRAMES;
        parserCtx = avcodec_alloc_context3(nullptr);
        if (!parserCtx || avcodec_parameters_to_context(parserCtx, bsf->par_out) < 0) {
            return false;
        }
        filteredPkt = av_packet_alloc();
        return filteredPkt != nullptr;
    }

    void feed(AVPacket *pkt) {
        if (av_bsf_send_packet(bsf, pkt) < 0) {
            return;
        }
        while (av_bsf_receive_packet(bsf, filteredPkt) >= 0) {
            parseComplete(filteredPkt->data, filteredPkt->size);
            av_packet_unref(filteredPkt);
        }
    }

    void parseComplete(const uint8_t *data, int size) {
        while (size > 0) {
            uint8_t *outbuf = nullptr;
            int outlen = 0;
            int consumed = av_parser_parse2(parser, parserCtx, &outbuf, &outlen, data, size,
                                             AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
            data += consumed;
            size -= consumed;
            if (outlen > 0) {
                sawAnyFrame = true;
                if (parser->pict_type == AV_PICTURE_TYPE_B) {
                    ++consecutiveB;
                    maxConsecutiveB = std::max(maxConsecutiveB, consecutiveB);
                } else {
                    consecutiveB = 0;
                }
            }
            if (consumed == 0) {
                break;  // ochrana proti nekonečné smyčce u vadných dat
            }
        }
    }

    ~BFrameAnalyzer() {
        if (parser) av_parser_close(parser);
        if (parserCtx) avcodec_free_context(&parserCtx);
        if (bsf) av_bsf_free(&bsf);
        if (filteredPkt) av_packet_free(&filteredPkt);
    }
};

}  // namespace

void FFmpegWrapper::analyzeGopAndFrameRate(VideoMetadata &meta) const {
    if (!m_formatCtx || m_videoStreamIdx < 0) {
        return;
    }

    // Bezpečnostní limit počtu iterací (video i ostatní stopy dohromady) —
    // demux je levný, ale u extrémně dlouhých/nestandardních souborů se
    // takhle analýza časově omezí, ať se otevření videa zbytečně neprotáhne.
    constexpr int64_t kMaxIterations = 200000;

    AVPacket *pkt = av_packet_alloc();
    if (!pkt) {
        return;
    }

    BFrameAnalyzer bFrameAnalyzer;
    const bool bFrameAnalysisAvailable =
        bFrameAnalyzer.init(m_formatCtx->streams[m_videoStreamIdx]->codecpar);

    int64_t iterations = 0;
    int64_t totalPackets = 0;
    int64_t keyframeCount = 0;
    int64_t lastPts = AV_NOPTS_VALUE;
    std::vector<int64_t> deltas;
    deltas.reserve(1024);

    while (iterations < kMaxIterations && !aborted() &&
           av_read_frame(m_formatCtx, pkt) >= 0) {
        ++iterations;
        if (pkt->stream_index == m_videoStreamIdx) {
            ++totalPackets;
            if (pkt->flags & AV_PKT_FLAG_KEY) {
                ++keyframeCount;
            }
            if (pkt->pts != AV_NOPTS_VALUE) {
                if (lastPts != AV_NOPTS_VALUE) {
                    deltas.push_back(pkt->pts - lastPts);
                }
                lastPts = pkt->pts;
            }
            if (bFrameAnalysisAvailable) {
                bFrameAnalyzer.feed(pkt);
            }
        }
        av_packet_unref(pkt);
    }
    av_packet_free(&pkt);

    if (bFrameAnalysisAvailable && bFrameAnalyzer.sawAnyFrame) {
        meta.maxConsecutiveBFrames = bFrameAnalyzer.maxConsecutiveB;
    }

    // Vrátit pozici čtení na začátek — ať tahle analýza neovlivní
    // navazující přehrávání/dekódování (VideoPlayerWidget::openVideo).
    av_seek_frame(m_formatCtx, m_videoStreamIdx, 0, AVSEEK_FLAG_BACKWARD);

    if (totalPackets == 0) {
        return;
    }

    meta.frameRateAnalyzed = true;
    meta.avgGopFrames = keyframeCount > 0
        ? static_cast<double>(totalPackets) / static_cast<double>(keyframeCount)
        : static_cast<double>(totalPackets);

    if (deltas.size() >= 2) {
        // Medián jako referenční délka snímku — odchylky nad ~5 % od
        // mediánu u víc než 2 % snímků značí proměnnou snímkovou frekvenci.
        std::sort(deltas.begin(), deltas.end());
        const int64_t median = deltas[deltas.size() / 2];
        int64_t outliers = 0;
        for (int64_t d : deltas) {
            if (median != 0 && std::abs(d - median) > std::max<int64_t>(1, median / 20)) {
                ++outliers;
            }
        }
        meta.isVariableFrameRate = (static_cast<double>(outliers) / deltas.size()) > 0.02;
    }
}

int FFmpegWrapper::getVideoStreamIndex() const {
    return m_videoStreamIdx;
}

AVStream *FFmpegWrapper::getVideoStream() const {
    if (!m_formatCtx || m_videoStreamIdx < 0) {
        return nullptr;
    }
    return m_formatCtx->streams[m_videoStreamIdx];
}

int FFmpegWrapper::getAudioStreamIndex() const {
    if (!m_formatCtx) {
        return -1;
    }
    return av_find_best_stream(m_formatCtx, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
}

AVStream *FFmpegWrapper::getAudioStream() const {
    const int idx = getAudioStreamIndex();
    if (!m_formatCtx || idx < 0) {
        return nullptr;
    }
    return m_formatCtx->streams[idx];
}

void FFmpegWrapper::seekFrame(int64_t timestampMs) {
    if (!m_formatCtx || m_videoStreamIdx < 0) {
        return;
    }

    AVStream *stream = m_formatCtx->streams[m_videoStreamIdx];
    int64_t timestamp = (timestampMs * stream->time_base.den) / (1000 * stream->time_base.num);
    // Symetricky s ptsToMs(): časy jsou relativní ke start_time.
    if (stream->start_time != AV_NOPTS_VALUE) {
        timestamp += stream->start_time;
    }

    av_seek_frame(m_formatCtx, m_videoStreamIdx, timestamp, AVSEEK_FLAG_BACKWARD);
}

bool FFmpegWrapper::readNextPacket(AVPacket *packet) {
    if (!m_formatCtx) {
        return false;
    }

    int ret = av_read_frame(m_formatCtx, packet);
    m_lastReadError = ret < 0 ? ret : 0;
    return ret >= 0;
}

int64_t FFmpegWrapper::ptsToMs(int64_t pts) const {
    if (!m_formatCtx || m_videoStreamIdx < 0 || pts == AV_NOPTS_VALUE) {
        return -1;
    }
    const AVStream *stream = m_formatCtx->streams[m_videoStreamIdx];
    // Čas od začátku videa: zdroje s nenulovým start_time (MPEG-TS, MP4 bez edit
    // listu) by jinak měly celou osu posunutou a výstup by se o ten posun zkrátil.
    if (stream->start_time != AV_NOPTS_VALUE) {
        pts = std::max<int64_t>(0, pts - stream->start_time);
    }
    return pts * 1000 * stream->time_base.num / stream->time_base.den;
}
