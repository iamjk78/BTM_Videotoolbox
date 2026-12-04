#pragma once

#include <cstdint>
#include <string>
#include <vector>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
}

// Sdílené FFmpeg encode-side helpery pro ImageToVideoEncoder i
// VideoToH26xEncoder — obě potřebují stejnou "recepturu" MP4/H.264/H.265
// výstupu (profil/level, faststart, hvc1 tag), jen se liší v tom, odkud
// berou zdrojové snímky (1 opakovaný obrázek vs. dekódovaný video stream).
namespace VideoEncoderCommon {

std::string avErr(int errnum);

// H.264/HEVC level podle cílového rozlišení A fps (Level Limits, Annex A/
// Table A.6) — nutné pro kompatibilitu se starými hardwarovými dekodéry,
// viz #11/#12. Level limity mají dva nezávislé stropy: velikost snímku
// (FrameSizeInMbs / MaxLumaPs — makrobloky/vzorky na SNÍMEK) a snímkovou
// rychlost (MaxMBPS / MaxLumaSr — makrobloky/vzorky za SEKUNDU). Level
// musí vyhovět OBĚMA, jinak by třeba FullHD @ 60 fps vyšlo označkované
// jako 4.1, i když ten level oficiálně povoluje jen ~30 fps na FullHD.
int computeH264Level(int width, int height, int fps);
int computeHevcLevel(int width, int height, int fps);

// Skutečný výstupní fps — targetFps > 0 → targetFps, jinak zdrojový fps
// zaokrouhlený na celé číslo. Sdílené mezi VideoToH26xEncoder (jeden
// zdroj) a VideoMergeEncoder (fps prvního/referenčního zdroje) — musí
// dát stejný výsledek v encode() i verify(), proto jedna funkce místo
// duplikování vzorce.
int resolveEffectiveFps(double sourceFps, int targetFps);

// Vejde zdrojový rozměr do rámečku `boxW`×`boxH` se zachováním poměru
// stran (menší ze dvou škál). `requireEven` sráží výsledek na sudá čísla —
// nutné pro YUV420P chroma podvzorkování u videa, zbytečné u JPEG.
// Nulový/záporný zdrojový rozměr vrátí 0/0 (beze změny) místo dělení
// nulou — FFmpeg u poškozeného souboru umí ohlásit width == 0 a
// `static_cast<int>` z NaN je nedefinované chování.
//
// Dřív měly tenhle vzorec tři stránky app vrstvy každá ve vlastní kopii
// (VideoToH26xPage/VideoMergePage/ImageToVideoPage) a ani jedna z nich
// ten guard neměla. Tabulka nabízených rámečků zůstává v UI (je to popis
// roletky) — sdílí se jen výpočet.
// avformat_open_input() jen pro lokální soubor: protocol_whitelist=file
// zabrání, aby cesta typu "http://…", "concat:…" nebo "subfile:…" otevřela
// síť / jiný protokol. Chování při chybě stejné jako avformat_open_input
// (kontext se uvolní a vynuluje).
int openLocalInput(AVFormatContext **fmtCtx, const std::string &path);

void fitToBox(int boxW, int boxH, int sourceW, int sourceH, bool requireEven,
              int &outW, int &outH);

// Ruční rotace o násobky 90° na YUV420P rovinách (Y plná velikost, U/V
// poloviční) — žádný libavfilter (zbytečná nová závislost jen kvůli
// čtyřem pevným úhlům). `src` musí být AV_PIX_FMT_YUV420P. Zapisuje do
// `dst` (předem alokovaný, správné otočené rozměry) — volající frame
// recykluje mezi snímky přes av_frame_make_writable(), stejný důvod jako
// u FrameConverter::toRgbaInto()/scaleToYuv420pInto().
void rotateYuv420pInto(const AVFrame *src, int degrees, AVFrame *dst);

// Zkopíruje Y/U/V roviny `src` (YUV420P) do `dst` (YUV420P) na zadaný
// pixelový posun (`dstX`/`dstY` musí být sudé — chroma podvzorkování
// 2×2) — skládání menšího snímku do konkrétního místa většího plátna
// (VideowallEncoder: 4× FullHD do jednoho 4K plátna), beze změny
// velikosti/škálování.
// Vrací false a nic nezapíše, pokud by se `src` do `dst` na dané pozici
// nevešel nebo nesedí sudost posunů — zápis mimo plátno by tiše přepsal
// cizí paměť. Dnes to volající hlídá validací zdrojů na 1920×1080, ale
// spoléhat na dodržení invariantu volajícím je přesně to, co u budoucí
// dlaždice s jinou geometrií selže potichu.
bool blitYuv420pInto(const AVFrame *src, AVFrame *dst, int dstX, int dstY);

// Totéž, ale kopíruje jen VÝŘEZ zdroje (`srcX`/`srcY`/`w`/`h`) — LED
// prstenec skládá výstup ze čtyř segmentů jednoho snímku, takže potřebuje
// kopírovat po částech, ne celý snímek. Všechny souřadnice i rozměry musí
// být sudé (chroma podvzorkování 2×2); `blitYuv420pInto()` je jen tenká
// obálka nad touhle funkcí pro celý snímek.
// Vrací false a nic nezapíše, pokud výřez nesedí do zdroje nebo cíle.
bool blitYuv420pRegion(const AVFrame *src, int srcX, int srcY, int w, int h,
                       AVFrame *dst, int dstX, int dstY);

// Vyplní obdélník `dst` (YUV420P) zadanou barvou v YUV složkách (limited
// range — stejná konvence jako zbytek H.264/H.265 výstupu appky).
// `dstX`/`dstY`/`w`/`h` musí být sudé. Vrací false a nic nezapíše při
// nesedících mezích (viz blitYuv420pInto).
bool fillYuv420p(AVFrame *dst, int dstX, int dstY, int w, int h,
                 uint8_t valueY, uint8_t valueU, uint8_t valueV);

// Zkratka pro plnou černou (Y=16, U=V=128).
bool fillBlackYuv420p(AVFrame *dst, int dstX, int dstY, int w, int h);

struct EncoderSetup {
    AVFormatContext *fmtCtx = nullptr;
    AVCodecContext *codecCtx = nullptr;
    AVStream *stream = nullptr;
};

// Vytvoří MP4 output kontext, najde H.264/HEVC encoder, nastaví stream +
// AVCodecContext (pix_fmt YUV420P, gop_size, CRF 18/preset veryslow,
// profil/level, hvc1 tag pro HEVC) a otevře encoder. Nevolá avio_open ani
// write_header — to dělá openAndWriteHeader(). Prázdný string = OK; při
// chybě je `out` nedefinovaný (volající nemá co uklízet).
//
// Volitelné parametry existují VÝHRADNĚ kvůli ImageToVideoEncoder a
// VideoToH26xEncoderu v 2-pass ABR režimu Obrázku na video (podrobné
// vysvětlení proč je u buildFrameSchedule() v ImageToVideoEncoder.cpp); ve
// výchozím stavu se chování ostatních nástrojů nemění:
//   statsFilePath != nullptr — místo CRF se použije 2-průchodové ABR
//     (tohle je druhý průchod, statistiky se čtou ze zadaného souboru
//     zapsaného v prvním).
//   limitBFrames — i ve 2-pass ABR (statsFilePath != nullptr) omezí
//     B-snímky stejně jako CRF (max_b_frames=2, bez pyramidové struktury).
//     Výchozí false = ABR si nechá plné výchozí nastavení presetu (ověřený
//     referenční výstup pro H.265 Obrázek na video/BrightSign). H.264
//     Obrázek na video (VideoToH26xEncoder) potřebuje true — ověřeno
//     kontrolovaným testem na Raspberry Pi/omxplayer, že musí zůstat
//     stejné omezení B-snímků, jaké má dnešní CRF průchod, jen se změní
//     rate control.
//   abrMaxRateBps/abrBufferSizeBps — VBV strop pro 2-pass ABR
//     (statsFilePath != nullptr). Výchozí 24 Mb/s maxrate + 8 Mb buffer je
//     laděné pro H.265 Obrázek na video (fixní pár, viz komentář u
//     volajícího). H.264 Obrázek na video potřebuje jiný, na bitrate
//     závislý pár — stejný vzorec jako CRF větev níž (maxrate = bitrateBps,
//     buffer = 2× bitrateBps) — ověřeno kontrolovaným testem na Raspberry
//     Pi/omxplayer (160/160 celých přehrání při 6 Mb/s).
//   preset — x264/x265 preset; výchozí "veryslow" pro všechny nástroje,
//     jen náhledové výstupy (LedShopfrontEncoder) berou rychlejší, kde na
//     úspoře velikosti nezáleží a čekání na ně ano.
//   threadCount — počet vláken kodéru (x264 thread_count, u x265 i velikost
//     jeho thread poolu); 0 = výchozí (všechna jádra). Jen pro výstupy,
//     kde má uživatel možnost omezit zátěž procesoru (LedShopfrontEncoder).
//   shortGop == false — klíčové snímky zůstanou na výchozím chování
//     x264/x265 (keyint 250) místo vynuceného jednoho za sekundu.
std::string setupEncoderContext(const std::string &outputPath, bool useH265,
                                 int width, int height, int fps, int bitrateBps,
                                 EncoderSetup &out,
                                 const std::string *statsFilePath = nullptr,
                                 bool shortGop = true,
                                 const char *preset = "veryslow",
                                 int threadCount = 0,
                                 bool limitBFrames = false,
                                 int64_t abrMaxRateBps = 24'000'000,
                                 int64_t abrBufferSizeBps = 8'000'000);

// avio_open + zápis MP4 hlavičky s +faststart. Prázdný string = OK.
std::string openAndWriteHeader(EncoderSetup &setup, const std::string &outputPath);

// Uvolní vše v `setup` (avio_closep, avcodec_free_context,
// avformat_free_context) — bezpečné volat i na částečně nastavený/nulový
// EncoderSetup.
void teardown(EncoderSetup &setup);

// Nastaví cestu ke stats souboru 2-pass ABR na kodeku. Volba se u kodeků
// jmenuje jinak: libx264 "stats", libx265 "x265-stats" (pod "stats" ji
// libx265 nezná a zapsal by x265_2pass.log do pracovního adresáře procesu).
// Prázdný string = OK, jinak popis chyby.
std::string applyTwoPassStats(AVCodecContext *codecCtx, bool useH265, const std::string &statsPath);

// Smaže stats soubor 2-pass ABR i jeho doplňkové soubory (x264 ".mbtree",
// x265 ".cutree"). Bezpečné volat i když některý neexistuje.
void removeTwoPassStats(const std::string &statsPath);

// Pokud `error` není prázdný, smaže (torzo) výstupní soubor — sjednocené
// chování při selhání i zrušení uživatelem napříč oběma encodery.
void cleanupOnError(const std::string &outputPath, const std::string &error);

// Parametry ověření vytvořeného souboru (verifyOutput) — to, čím se
// jednotlivé nástroje liší; společná kostra (otevření, stream info, počet
// video streamů, kodek, délka, spočítání packetů) je jen jednou. Dřív měl
// každý encoder vlastní kopii celé kostry (6×) a oprava chyby v jedné se
// nepropsala do ostatních (přesně tak vznikl bug s falešným "poškozený
// soubor" ve dvou nástrojích, zatímco třetí byl v pořádku).
struct OutputVerifySpec {
    AVCodecID expectedCodec = AV_CODEC_ID_NONE;

    // Kontrola rozměrů — 0 = nekontrolovat. heightTolerance: povolená
    // odchylka výšky (GIF ±1 px kvůli zachování poměru stran při lichém
    // dopočtu, jinak 0 = přesně).
    int expectedWidth = 0;
    int expectedHeight = 0;
    int heightTolerance = 0;
    std::string sizeMismatchMessage = "Soubor nemá očekávané rozměry.";

    // Očekávaný počet video packetů — počítá volající STEJNÝM vzorcem
    // jako jeho encode(), jinak validní výstup neprojde.
    int64_t expectedFrames = 0;
    std::string frameCountMismatchMessage =
        "Soubor neobsahuje přesně očekávaný počet snímků — je pravděpodobně useknutý/poškozený.";

    // Povolený interval délky kontejneru v sekundách; maxDurationSeconds
    // < 0 = délku nekontrolovat. Typicky min == max == snímky/fps; interval
    // je pro výstupy se zvukovou stopou (kontejner smí být delší než video
    // stopa). Epsilon na zaokrouhlení z AV_TIME_BASE přidává verifyOutput.
    double minDurationSeconds = -1.0;
    double maxDurationSeconds = -1.0;
    std::string durationMismatchMessage =
        "Délka videa neodpovídá očekávané — soubor je pravděpodobně poškozený.";

    std::string codecMismatchMessage = "Soubor obsahuje neočekávaný video kodek.";
};

// Ověří vytvořený soubor podle `spec`: přesně 1 video stream, očekávaný
// kodek, případně rozměry a délka, a přečte celý soubor a spočítá video
// packety (poškozený/uříznutý zápis se nemusí projevit jako chyba čtení —
// demuxer to tiše ukončí jako EOF, ale packetů je míň). Prázdný string =
// soubor v pořádku.
std::string verifyOutput(const std::string &path, const OutputVerifySpec &spec);

// Domuxuje k existujícímu (čistě obrazovému) MP4 souboru zvukovou stopu z hotového
// PCM (stereo, prokládané floaty, `sampleRate` Hz) zakódovanou do AAC; video
// stopa se nepřekóduje. Prázdný string = OK.
std::string addPcmAudioTrack(const std::string &path, const std::vector<float> &stereoInterleaved,
                             int sampleRate);

}  // namespace VideoEncoderCommon
