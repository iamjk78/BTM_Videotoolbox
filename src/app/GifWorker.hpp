#pragma once

#include "../core/GifEncoder.hpp"

#include <QObject>
#include <QString>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <vector>

// Zpracuje jedno nebo víc videí na pozadí (na rozdíl od VideoMergeWorker
// N nezávislých úkolů, ne N zdrojů jednoho spojení) — stejný vzor jako
// ImageToVideoWorker (progress/ETA, zrušení, pauza, Job/run(vector<Job>)).
class GifWorker : public QObject {
    Q_OBJECT

public:
    struct Job {
        QString sourcePath;
        GifSettings settings;
        QString outputPath;
        // Délka zdroje a očekávaná výška výstupu (dopočítané stránkou při
        // sestavení jobu ze zdrojových metadat) — verify() je pak
        // nemusí znovu odhadovat.
        int64_t sourceDurationMs = 0;
        int expectedWidth = 0;
        int expectedHeight = 0;
    };

    explicit GifWorker(QObject *parent = nullptr);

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
