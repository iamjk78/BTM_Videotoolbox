#include "LedShopfrontWorker.hpp"
#include "OutputWork.hpp"
#include "PlatformThreadGuard.hpp"

#include <QElapsedTimer>
#include <QFile>

namespace {
// Chybný průchod nesmí nechat žádný z rozpracovaných (".part") výstupů napůl.
void removeOutputs(const std::vector<LedShopfrontOutput> &outputs) {
    for (const LedShopfrontOutput &output : outputs) {
        QFile::remove(QString::fromStdString(output.path));
    }
}
}

LedShopfrontWorker::LedShopfrontWorker(QObject *parent) : QObject(parent) {}

void LedShopfrontWorker::cancel() {
    {
        // Příznaky, na kterých čeká waitIfPaused(), se mění pod stejným
        // mutexem — jinak hrozí ztracená notifikace.
        std::lock_guard<std::mutex> lock(m_pauseMutex);
        m_cancelled = true;
        m_paused = false;
    }
    m_pauseCv.notify_all();
}

void LedShopfrontWorker::togglePause() {
    bool nowPaused;
    {
        std::lock_guard<std::mutex> lock(m_pauseMutex);
        m_paused = !m_paused.load();
        nowPaused = m_paused.load();
    }
    m_pauseCv.notify_all();
    emit paused(nowPaused);
}

void LedShopfrontWorker::run(std::vector<Job> jobs) {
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

        // Zapisuje se do ".part" souborů, na cílové cesty se přesouvá až po
        // ověření všech výstupů — chyba/zrušení nezničí existující soubory
        // při politice "Přepsat".
        std::vector<LedShopfrontOutput> workOutputs = job.outputs;
        for (LedShopfrontOutput &output : workOutputs) {
            output.path = OutputWork::workPath(QString::fromStdString(output.path)).toStdString();
        }

        std::string error;
        // Výjimka z jádra by na vlákně Qt skončila std::terminate() —
        // převedeme ji na běžnou chybu úkolu.
        try {
            {
                // HW dekódování volá na macOS Cocoa/VideoToolbox na vlákně
                // na pozadí, které potřebuje vlastní autorelease pool.
                PlatformThreadGuard threadGuard(job.priority);
                error = LedShopfrontEncoder::encode(
                    job.sources, job.settings, workOutputs, progress, waitIfPaused);
            }
            if (error.empty()) {
                const auto plan = LedShopfrontEncoder::planFor(job.sources, job.settings, error);
                for (size_t i = 0; error.empty() && i < workOutputs.size(); ++i) {
                    error = LedShopfrontEncoder::verify(workOutputs[i], job.settings, plan);
                }
            }
        } catch (const std::exception &e) {
            error = std::string("Neočekávaná chyba při zpracování: ") + e.what();
        } catch (...) {
            error = "Neočekávaná chyba při zpracování.";
        }

        for (size_t i = 0; error.empty() && i < workOutputs.size(); ++i) {
            if (!OutputWork::commit(QString::fromStdString(workOutputs[i].path),
                                    QString::fromStdString(job.outputs[i].path))) {
                error = "Nepodařilo se uložit výsledný soubor na cílové místo.";
            }
        }
        // Po chybě (i částečném přesunu) uklidit zbylé ".part" soubory; už
        // přesunuté cíle zůstávají, jejich ".part" už neexistuje.
        if (!error.empty()) {
            removeOutputs(workOutputs);
        }

        emit jobFinished(jobIndex, QString::fromStdString(job.outputs.front().path),
                         QString::fromStdString(error));
    }

    emit allFinished();
}
