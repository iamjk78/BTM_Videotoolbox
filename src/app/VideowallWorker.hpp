#pragma once

#include "../core/VideowallEncoder.hpp"

#include <QObject>
#include <QString>
#include <array>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <vector>

// Zpracuje jednu nebo víc sestav "Videowall 2×2" na pozadí (přesunuto do
// QThread ve VideowallPage) — stejný vzor jako VideoMergeWorker
// (progress/ETA, zrušení, pauza), jen Job nese 4 pozice (prázdný QString =
// neobsazená/černá) a už vyřešenou cílovou délku výstupu.
class VideowallWorker : public QObject {
    Q_OBJECT

public:
    struct Job {
        std::array<QString, 4> sourcePaths;  // 0=LH,1=PH,2=LD,3=PD; prázdné = černá
        VideowallSettings settings;
        QString outputPath;
        // Už vyřešená cílová délka výstupu (nejkratší z obsazených pozic,
        // pokud uživatel potvrdil zkrácení; jinak společná/jediná délka) —
        // rozhodnutí udělané stránkou/uživatelem, worker/verify() ho jen použije.
        int64_t targetDurationMs = 0;
    };

    explicit VideowallWorker(QObject *parent = nullptr);

public slots:
    void run(std::vector<Job> jobs);
    void cancel();
    void togglePause();

signals:
    // jobIndex/jobCount jsou 1-based (např. "2/5"); etaMs = odhad
    // zbývajícího času aktuální položky v milisekundách.
    void progressChanged(int percent, qint64 etaMs, int jobIndex, int jobCount);
    void jobFinished(int jobIndex, const QString &outputPath, const QString &error);
    void allFinished();
    void paused(bool isPaused);

private:
    std::atomic<bool> m_cancelled{false};
    std::atomic<bool> m_paused{false};
    std::mutex m_pauseMutex;
    std::condition_variable m_pauseCv;
};
