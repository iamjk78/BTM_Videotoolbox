#pragma once

#include <cstdint>
#include <vector>

extern "C" {
#include <libavutil/frame.h>
#include <libswscale/swscale.h>
}

// Konvertuje dekódované AVFrame (typicky YUV) na RGBA buffer pro OpenGL
// nebo pro pixelwise porovnání. Držení SwsContext je cachované mezi voláními.
class FrameConverter {
public:
    FrameConverter() = default;
    ~FrameConverter();

    FrameConverter(const FrameConverter &) = delete;
    FrameConverter &operator=(const FrameConverter &) = delete;

    struct RgbaImage {
        std::vector<uint8_t> pixels;  // RGBA, řádek po řádku (tightly packed)
        int width = 0;
        int height = 0;

        bool isValid() const { return width > 0 && height > 0 && !pixels.empty(); }
    };

    // Převede frame na RGBA v původním rozlišení.
    RgbaImage toRgba(const AVFrame *frame);

    // Jako toRgba(), ale zapíše do už existujícího bufferu (`out`) místo
    // vracení nového — při přehrávání se tak dokola recykluje jedna
    // alokace. Alokace ~8 MB pole na každý snímek je totiž řádově dražší
    // než samotný převod (naměřeno 68 ms vs 0,7 ms u FullHD).
    void toRgbaInto(const AVFrame *frame, RgbaImage &out);

    // Zdrojový frame (libovolný pixel formát) → YUV420P o zadaném rozlišení,
    // zapsáno do `dst` — pro re-encode video→video (VideoToH26xEncoder), kde
    // je zbytečné/ztrátové chodit přes RGBA mezikrok jako u toRgba(). `dst`
    // musí mít předem nastavené format/width/height a alokovaný buffer
    // (av_frame_get_buffer) — volající si frame recykluje mezi snímky
    // (přes av_frame_make_writable()) místo alokace nového na každý snímek,
    // stejný důvod jako u toRgbaInto(). Vrací false při chybě.
    bool scaleToYuv420pInto(const AVFrame *frame, AVFrame *dst);

    // Zdrojový frame → fixní 8bitový RGB obraz (AV_PIX_FMT_RGB8, formát
    // 3-3-2 bitů), zapsáno do `dst` (GifEncoder). Tenhle formát (na rozdíl
    // od PAL8, který tahle sestava swscale jako výstup nepodporuje) přijímá
    // FFmpeg GIF encoder přímo — jednoduchá kvalita bez palettegen/
    // paletteuse dvouprůchodové optimalizace, stejně jako referenční
    // skript MP4_to_gif.py. `dst` musí mít předem nastavené format/width/
    // height a alokovaný buffer (av_frame_get_buffer).
    bool scaleToRgb8Into(const AVFrame *frame, AVFrame *dst);

    // Zvýrazní všechny rozdílné pixely červeně (pixelwise comparison)
    static void highlightDifferences(RgbaImage &left, const RgbaImage &right, int diffThreshold = 20);

    // Zvýrazní všechny rozdílné pixely ŠEDĚ (pro druhý stav blikání)
    static void highlightDifferencesGray(RgbaImage &left, const RgbaImage &right, int diffThreshold = 20);

private:
    RgbaImage convert(const AVFrame *frame, int dstW, int dstH);

    // Společný jádro pro convert()/toRgbaInto() — zapisuje do `out`,
    // jehož buffer se jen zvětší, když nestačí (žádná realokace při
    // stejném rozlišení snímku).
    void convertInto(const AVFrame *frame, int dstW, int dstH, RgbaImage &out);

    // Společná implementace pro highlightDifferences / …Gray — obarví pixely,
    // které se od `right` liší o víc než diffThreshold, zadanou barvou.
    static void highlightWith(RgbaImage &left, const RgbaImage &right,
                              uint8_t r, uint8_t g, uint8_t b, int diffThreshold);

    SwsContext *m_swsCtx = nullptr;
    int m_cachedSrcW = 0;
    int m_cachedSrcH = 0;
    int m_cachedSrcFmt = -1;
    int m_cachedDstW = 0;
    int m_cachedDstH = 0;

    // Samostatný cachovaný kontext pro scaleToYuv420pInto() — jiný cílový
    // formát (YUV420P místo RGBA), nesdílet s m_swsCtx.
    SwsContext *m_yuvSwsCtx = nullptr;
    int m_yuvCachedSrcW = 0;
    int m_yuvCachedSrcH = 0;
    int m_yuvCachedSrcFmt = -1;
    int m_yuvCachedDstW = 0;
    int m_yuvCachedDstH = 0;

    // Samostatný cachovaný kontext pro scaleToRgb8Into() — jiný cílový
    // formát (RGB8), nesdílet s m_swsCtx/m_yuvSwsCtx.
    SwsContext *m_rgb8SwsCtx = nullptr;
    int m_rgb8CachedSrcW = 0;
    int m_rgb8CachedSrcH = 0;
    int m_rgb8CachedSrcFmt = -1;
    int m_rgb8CachedDstW = 0;
    int m_rgb8CachedDstH = 0;
};
