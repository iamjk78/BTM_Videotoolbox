#pragma once

#include "../core/FFmpegWrapper.hpp"
#include "../core/VideoMetadata.hpp"
#include <QObject>
#include <QString>
#include <QMetaType>
#include <atomic>
#include <memory>

// Otevře video (FFmpeg open + metadata) na pozadí — appka díky tomu
// zůstává použitelná (jde hned začít otevírat další video, třeba do
// druhého přehrávače u Porovnání videí) i u velkých/síťových souborů,
// kde by otevření na hlavním vlákně appku znatelně zaseklo.
//
// Záměrně NEvytváří FrameDecoder ani nedekóduje první snímek — HW dekodér
// (VideoToolbox/CUDA/QSV) je nutné inicializovat a používat na tomtéž
// vlákně po celou dobu přehrávání (jinak HW session přežije zánik vlákna,
// na kterém vznikla, a dekódování je pak i řádově pomalejší — reálně
// naměřeno a odladěno, viz VideoPlayerWidget::openVideo()). Proto
// FrameDecoder vzniká a inicializuje se až na GUI vlákně, v obsluze
// signálu opened().
class VideoOpenWorker : public QObject {
    Q_OBJECT

public:
    // Požádá běžící open() o co nejrychlejší ukončení. Volá se z GUI vlákna,
    // aby se na dobíhající otevírání nemuselo blokujícím způsobem čekat
    // (viz VideoPlayerWidget::openVideo). Příznak je sdílený přes
    // shared_ptr, protože worker může zaniknout dřív, než ho volající pustí.
    std::shared_ptr<std::atomic<bool>> abortFlag() const { return m_abort; }

public slots:
    void open(const QString &filePath, bool analyzeExtendedInfo);

signals:
    void opened(std::shared_ptr<FFmpegWrapper> ffmpeg, VideoMetadata metadata);
    void failed(QString error);

private:
    std::shared_ptr<std::atomic<bool>> m_abort = std::make_shared<std::atomic<bool>>(false);
};

Q_DECLARE_METATYPE(std::shared_ptr<FFmpegWrapper>)
Q_DECLARE_METATYPE(VideoMetadata)
