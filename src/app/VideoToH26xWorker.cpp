#include "VideoToH26xWorker.hpp"
#include "OutputWork.hpp"
#include "PlatformThreadGuard.hpp"

#include <QElapsedTimer>
#include <QFile>

VideoToH26xWorker::VideoToH26xWorker(QObject *parent) : QObject(parent) {}

void VideoToH26xWorker::cancel() {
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

void VideoToH26xWorker::togglePause() {
    bool nowPaused;
    {
        std::lock_guard<std::mutex> lock(m_pauseMutex);
        m_paused = !m_paused.load();
        nowPaused = m_paused.load();
    }
    m_pauseCv.notify_all();
    emit paused(nowPaused);
}

void VideoToH26xWorker::run(std::vector<Job> jobs) {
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

        auto progress = [&](int percent) -> bool {
            qint64 etaMs = 0;
            if (percent > 0) {
                const qint64 elapsed = timer.elapsed();
                etaMs = elapsed * (100 - percent) / percent;
            }
            emit progressChanged(percent, etaMs, jobIndex + 1, jobCount);
            return !m_cancelled;
        };

        const QString workPath = OutputWork::workPath(job.outputPath);
        std::string error;
        // Poslední záchrana proti výjimce z jádra: propagovaná ze slotu na
        // vlákně Qt by skončila std::terminate(), tedy tvrdým pádem appky
        // i se zbytkem fronty. Radši ji převedeme na běžnou chybu úkolu.
        try {
            {
                // FFmpeg tu (kvůli HW dekódování) volá Cocoa/VideoToolbox API
                // na tomhle vlákně na pozadí — na macOS potřebuje vlastní
                // autorelease pool (viz VideoOpenWorker).
                PlatformThreadGuard threadGuard;
                error = VideoToH26xEncoder::encode(
                    job.sourcePath.toStdString(), job.settings, workPath.toStdString(),
                    progress, waitIfPaused);
            }

            // Ověření integrity výstupu (#22 vzor) na worker vlákně, ne až na
            // hlavním — u fronty víc videí by sekvenční ověřování na UI vlákně
            // appku na chvíli zaseklo. Poškozený soubor rovnou smažeme.
            if (error.empty()) {
                error = VideoToH26xEncoder::verify(
                    workPath.toStdString(), job.settings, job.expectedDurationMs, job.effectiveFps);
                if (!error.empty()) {
                    QFile::remove(workPath);
                }
            }
        } catch (const std::exception &e) {
            error = std::string("Neočekávaná chyba při zpracování: ") + e.what();
            QFile::remove(workPath);
        } catch (...) {
            // Výjimka mimo std:: hierarchii by jinak propadla ze slotu na
            // vlákně Qt až do std::terminate() (tvrdý pád i se zbytkem fronty).
            error = "Neočekávaná chyba při zpracování.";
            QFile::remove(workPath);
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
