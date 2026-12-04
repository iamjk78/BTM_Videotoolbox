#pragma once

#include "PlatformThreadGuard.hpp"
#include "../core/LedShopfrontEncoder.hpp"

#include <QObject>
#include <QString>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <vector>

// Sestaví vizualizaci LED Shopfront 31051 na pozadí (přesunuto do QThread
// v EncodeSession::run) — stejný vzor jako LedRingWorker.
class LedShopfrontWorker : public QObject {
    Q_OBJECT

public:
    struct Job {
        LedShopfrontSources sources;
        LedShopfrontSettings settings;
        // Priorita vlákna kódování (roletka "Výkon" — snížení zátěže procesoru).
        PlatformThreadGuard::Priority priority = PlatformThreadGuard::Priority::Normal;
        // Víc výstupů se kóduje v jednom průchodu (zdroje se dekódují jednou);
        // jobFinished hlásí cestu prvního z nich.
        std::vector<LedShopfrontOutput> outputs;
    };

    explicit LedShopfrontWorker(QObject *parent = nullptr);

public slots:
    void run(std::vector<Job> jobs);
    void cancel();
    void togglePause();

signals:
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
