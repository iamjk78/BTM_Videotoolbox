#include "ComplexVideoWorker.hpp"
#include "OutputWork.hpp"

#include <QElapsedTimer>
#include <QFile>

ComplexVideoWorker::ComplexVideoWorker(QObject *parent) : QObject(parent) {}

void ComplexVideoWorker::cancel() {
    {
        // Příznaky se mění pod stejným mutexem jako čeká waitIfPaused() — viz ostatní workery.
        std::lock_guard<std::mutex> lock(m_pauseMutex);
        m_cancelled = true;
        m_paused = false;
    }
    m_pauseCv.notify_all();
}

void ComplexVideoWorker::togglePause() {
    bool nowPaused;
    {
        std::lock_guard<std::mutex> lock(m_pauseMutex);
        m_paused = !m_paused.load();
        nowPaused = m_paused.load();
    }
    m_pauseCv.notify_all();
    emit paused(nowPaused);
}

void ComplexVideoWorker::run(std::vector<Job> jobs) {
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
                etaMs = timer.elapsed() * (100 - percent) / percent;
            }
            emit progressChanged(percent, etaMs, jobIndex + 1, jobCount);
            return !m_cancelled;
        };

        const QString workPath = OutputWork::workPath(job.outputPath);
        std::string error;
        // Výjimka z jádra by na vlákně Qt skončila std::terminate() — převedeme ji na chybu úkolu.
        try {
            {
                // HW dekódování volá na macOS Cocoa/VideoToolbox; priorita vlákna (a tím i vláken
                // kodéru) podle volby Výkon.
                PlatformThreadGuard threadGuard(job.priority);
                error = ComplexVideoEncoder::encode(job.blocks, job.settings, workPath.toStdString(),
                                                    progress, waitIfPaused);
            }
            if (error.empty()) {
                error = ComplexVideoEncoder::verify(workPath.toStdString(), job.blocks, job.settings);
                if (!error.empty()) {
                    QFile::remove(workPath);
                }
            }
        } catch (const std::exception &e) {
            error = std::string("Neočekávaná chyba při zpracování: ") + e.what();
            QFile::remove(workPath);
        } catch (...) {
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
