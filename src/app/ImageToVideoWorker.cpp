#include "ImageToVideoWorker.hpp"
#include "VideoToH26xEncoder.hpp"
#include "VideoEncoderCommon.hpp"
#include "../core/PathIO.hpp"
#include "OutputWork.hpp"

#include <QElapsedTimer>
#include <QFile>
#include <atomic>
#include <chrono>
#include <filesystem>

namespace {

// Cesta pro dočasné video 1. průchodu (viz run() níž) — systémový temp
// adresář s čistě ASCII názvem, stejný vzor jako ImageToVideoEncoder's
// makeStatsPath(). Counter + čas = jedinečný název i při souběžném
// zpracování víc obrázků najednou (fronta).
std::string makeTempVideoPath() {
    return PathIO::makeTempFilePath("btm_imgtovideo_", ".pass1.mp4");
}

}  // namespace

ImageToVideoWorker::ImageToVideoWorker(QObject *parent) : QObject(parent) {}

void ImageToVideoWorker::cancel() {
    {
        // Příznaky, na kterých čeká waitIfPaused() přes condition_variable,
        // musí být měněné pod stejným mutexem — jinak hrozí ztracená
        // notifikace (worker se zablokuje těsně po vyhodnocení predikátu,
        // ještě než je zaregistrovaný jako čekající, a notify se ztratí).
        std::lock_guard<std::mutex> lock(m_pauseMutex);
        m_cancelled = true;
        m_paused = false;  // kdyby čekal na pauzu, probrat ho
    }
    m_pauseCv.notify_all();
}

void ImageToVideoWorker::togglePause() {
    bool nowPaused;
    {
        std::lock_guard<std::mutex> lock(m_pauseMutex);
        m_paused = !m_paused.load();
        nowPaused = m_paused.load();
    }
    m_pauseCv.notify_all();
    emit paused(nowPaused);
}

void ImageToVideoWorker::run(std::vector<Job> jobs) {
    const int jobCount = static_cast<int>(jobs.size());

    for (int jobIndex = 0; jobIndex < jobCount; ++jobIndex) {
        if (m_cancelled) {
            break;
        }
        const Job &job = jobs[static_cast<size_t>(jobIndex)];

        QElapsedTimer timer;
        timer.start();

        auto waitIfPaused = [this]() {
            std::unique_lock<std::mutex> lock(m_pauseMutex);
            m_pauseCv.wait(lock, [this]() { return !m_paused || m_cancelled.load(); });
        };

        // U H.264 appka dřív opakovaně narážela na to, že video z jednoho
        // opakovaného obrázku se na některých hardwarových přehrávačích
        // (Raspberry Pi/omxplayer) přehraje jen z části (ukončí se o pár
        // sekund dřív), nebo se nepřehraje vůbec. Jde o DVA nezávislé
        // mechanismy, které appka řeší zvlášť:
        //
        // 1) Identické/téměř identické snímky → H.264 je zakóduje jako
        //    prázdné "skip" snímky, na kterých se HW dekodér zasekává.
        //    Řešení: zakódovat obrázek DVAKRÁT po sobě, každým průchodem
        //    JINÝM kodekem. 1. průchod (níž) vyrobí jen DOČASNÉ video přes
        //    MPEG-2 (viz ImageToVideoEncoder::encodeLossyIntermediate —
        //    proč zrovna MPEG-2, ne H.264, i pro tenhle mezikrok, je
        //    vysvětlené tam) — ztrátová kvantizace dá opakovaným snímkům
        //    drobné, ale reálné odlišnosti po celé délce. 2. průchod (dál
        //    v tomhle souboru) ho stejným postupem jako karta "Převod
        //    videa do H264/H265" znovu překóduje na finální H.264
        //    (VideoToH26xEncoder).
        //
        // 2) Rate control CRF u 2. průchodu — i s odlišnými snímky z 1)
        //    uměl na Raspberry Pi/omxplayer video pořád ukončit o pár
        //    sekund dřív (nespolehlivě, závisí na obrázku). Řešení —
        //    ověřené kontrolovaným testem na reálném zařízení (160/160
        //    celých přehrání, i přes skutečný PiSignage playlist engine):
        //    2. průchod běží jako 2-pass ABR (VideoToH26xSettings::
        //    twoPassAbr) místo CRF, při stejném datovém toku (6 Mb/s),
        //    stejném GOP (1 s) a stejném omezení B-snímků jako dřív u CRF
        //    — měnilo se jen rate control.
        //
        // H.265 ani jeden z obou problémů nemá (BrightSign přehrávače ho
        // hrají spolehlivě už z jednoho CRF průchodu), proto zůstává beze
        // změny.
        const bool useTwoPass = !job.settings.useH265 &&
                                ImageToVideoEncoder::intermediateSupportsSize(job.image, job.settings);
        const std::string tempPath = useTwoPass ? makeTempVideoPath() : std::string();

        // Sjednocené hlášení postupu — u H.264 (dva průchody) namapuje 1.
        // průchod na 0-50 % a 2. na 50-100 %, u H.265 (jeden průchod) je to
        // prostá identita (base=0).
        auto reportProgress = [&](int base, int percent) -> bool {
            const int overall = useTwoPass ? base + percent / 2 : percent;
            qint64 etaMs = 0;
            if (overall > 0) {
                etaMs = timer.elapsed() * (100 - overall) / overall;
            }
            emit progressChanged(overall, etaMs, jobIndex + 1, jobCount);
            return !m_cancelled;
        };
        auto progressPass1 = [&](int percent) { return reportProgress(0, percent); };
        auto progressPass2 = [&](int percent) { return reportProgress(50, percent); };

        // Rozpracovaný výstup se píše do ".part" souboru a na cílovou cestu
        // se přesune až po ověření — zrušení/chyba (i v 1. průchodu) tak
        // nesmí zničit už existující soubor při politice "Přepsat".
        const QString workPath = OutputWork::workPath(job.outputPath);
        const std::string workPathStd = workPath.toStdString();

        std::string error;
        // Poslední záchrana proti výjimce z jádra: propagovaná ze slotu na
        // vlákně Qt by skončila std::terminate(), tedy tvrdým pádem appky
        // i se zbytkem fronty. Radši ji převedeme na běžnou chybu úkolu.
        try {
            if (useTwoPass) {
                reportProgress(0, 0);
                error = ImageToVideoEncoder::encodeLossyIntermediate(
                    job.image, job.settings, tempPath, progressPass1, waitIfPaused);
            } else {
                error = ImageToVideoEncoder::encode(
                    job.image, job.settings, workPathStd, progressPass1, waitIfPaused);
            }
            const std::string firstPassOutput = useTwoPass ? tempPath : workPathStd;

            if (error.empty() && useTwoPass) {
                VideoToH26xSettings pass2;
                // Rozměr/fps/otočení už 1. průchod nastavil přesně podle
                // job.settings — 2. průchod jen překóduje beze změny.
                pass2.bitrateBps = job.settings.bitrateBps;
                pass2.useH265 = false;
                pass2.twoPassAbr = true;
                error = VideoToH26xEncoder::encode(
                    firstPassOutput, pass2, workPathStd, progressPass2, waitIfPaused);

                PathIO::removeFile(firstPassOutput);

                if (error.empty()) {
                    error = VideoToH26xEncoder::verify(
                        workPathStd, pass2,
                        static_cast<int64_t>(job.settings.durationSeconds) * 1000,
                        job.settings.fps);
                }
            } else if (error.empty()) {
                // Ověření integrity výstupu (#22) běží tady na pracovním vlákně, ne
                // až na hlavním po dokončení — u velké fronty 4K souborů by
                // sekvenční ověřování na UI vlákně appku na chvíli zaseklo.
                // Poškozený soubor se nepřesune na cíl (smaže se pod chybou níž).
                error = ImageToVideoEncoder::verify(workPathStd, job.settings);
            }
        } catch (const std::exception &e) {
            error = std::string("Neočekávaná chyba při zpracování: ") + e.what();
            if (useTwoPass) PathIO::removeFile(tempPath);
        } catch (...) {
            // Výjimka mimo std:: hierarchii by jinak propadla ze slotu na
            // vlákně Qt až do std::terminate() (tvrdý pád i se zbytkem fronty).
            error = "Neočekávaná chyba při zpracování.";
            if (useTwoPass) PathIO::removeFile(tempPath);
        }

        if (error.empty() && !OutputWork::commit(workPath, job.outputPath)) {
            error = "Nepodařilo se uložit výsledný soubor na cílové místo.";
        }
        if (!error.empty()) {
            QFile::remove(workPath);
        }

        emit jobFinished(jobIndex, job.outputPath, QString::fromStdString(error));
    }

    emit allFinished();
}
