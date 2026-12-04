#pragma once

#include "VideoMetadata.hpp"
#include <atomic>
#include <memory>
#include <string>
#include <stdexcept>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavcodec/bsf.h>
#include <libavutil/avutil.h>
#include <libavutil/pixdesc.h>
#include <libavutil/pixfmt.h>
#include <libavutil/display.h>
#include <libavutil/dict.h>
#include <libswscale/swscale.h>
}

class FFmpegException : public std::runtime_error {
public:
    explicit FFmpegException(const std::string &message) : std::runtime_error(message) {}
};

class FFmpegWrapper {
public:
    FFmpegWrapper();
    ~FFmpegWrapper();

    FFmpegWrapper(const FFmpegWrapper &) = delete;
    FFmpegWrapper &operator=(const FFmpegWrapper &) = delete;

    // Nastaví příznak, kterým lze zvenčí přerušit probíhající čtení. Musí
    // se zavolat PŘED openFile() — instaluje se jako AVIOInterruptCB, takže
    // z něj vycouvá i samotné otevírání síťového/pomalého souboru, nejen
    // následná analýza. Ukazatel musí přežít celý FFmpegWrapper.
    // Bez něj (výchozí stav) se nic nepřerušuje.
    void setAbortFlag(const std::atomic<bool> *abortFlag);
    bool aborted() const { return m_abortFlag && m_abortFlag->load(); }

    void openFile(const std::string &filePath);
    void closeFile();

    // analyzeExtendedInfo = true navíc provede jeden průchod celým
    // souborem (GOP/CFR-VFR analýza, viz analyzeGopAndFrameRate()) — o
    // něco pomalejší, proto se zapíná jen tam, kde je to skutečně potřeba
    // (karta "Prozkoumat video"), ne pro každé otevření videa.
    VideoMetadata getMetadata(bool analyzeExtendedInfo = false) const;

    int getVideoStreamIndex() const;
    AVStream *getVideoStream() const;

    // Audio stream (nejlepší dostupný, stejný výběr jako getMetadata()) —
    // -1/nullptr, pokud soubor zvuk vůbec nemá. Používá VideoToH26xEncoder
    // pro volitelný audio passthrough (stream copy, viz "Zvuk" nastavení).
    int getAudioStreamIndex() const;
    AVStream *getAudioStream() const;

    AVFormatContext *getFormatContext() const { return m_formatCtx; }

    void seekFrame(int64_t timestampMs);
    bool readNextPacket(AVPacket *packet);
    // Výsledek posledního readNextPacket(): 0 při úspěchu, AVERROR_EOF při čistém
    // konci souboru, jiná záporná hodnota = I/O chyba (síťový disk, vypadlé médium).
    int lastReadError() const { return m_lastReadError; }

    // Převede PTS video streamu na milisekundy. Vrací -1, pokud není otevřen
    // stream nebo je PTS neznámé (AV_NOPTS_VALUE).
    int64_t ptsToMs(int64_t pts) const;

    bool isFileOpen() const { return m_formatCtx != nullptr; }

private:
    // Jeden průchod přes celý soubor (jen demux packetů, bez dekódování) —
    // zjistí průměrný GOP a jestli je snímková frekvence konstantní (CFR)
    // nebo proměnná (VFR). Volá se z getMetadata() jen když si to volající
    // vyžádá (analyzeExtendedInfo = true) — je to jediná citelně pomalejší
    // část, zbytečná mimo kartu "Prozkoumat video". Appka i tak celé
    // otevírání videa (viz VideoPlayerWidget::openVideo()) pouští na
    // pozadí, takže by GUI vlákno neblokovalo, ani kdyby se volalo vždy.
    void analyzeGopAndFrameRate(VideoMetadata &meta) const;

    AVFormatContext *m_formatCtx = nullptr;
    int m_videoStreamIdx = -1;
    int m_lastReadError = 0;
    const std::atomic<bool> *m_abortFlag = nullptr;
};
