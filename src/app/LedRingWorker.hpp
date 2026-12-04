#pragma once

#include "../core/LedRingEncoder.hpp"

#include <QObject>
#include <QString>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <vector>

// Sestaví výstupy LED prstence na pozadí (přesunuto do QThread
// v EncodeSession::run) — stejný vzor jako VideowallWorker.
//
// Jeden zdroj vyrábí ČTYŘI soubory (finální video + tři náhledy), takže
// stránka posílá čtyři joby na každé vložené video; worker je bere jako
// běžnou frontu úkolů a o jejich souvislost se nestará.
class LedRingWorker : public QObject {
    Q_OBJECT

public:
    struct Job {
        QString sourcePath;
        LedRingSettings settings;
        QString outputPath;
        int64_t sourceDurationMs = 0;  // pro verify() po dokončení
        // Skutečný výstupní fps (zdrojový, zaokrouhlený) — dopočítaný
        // stránkou, která zná VideoMetadata, ať ho verify() nemusí
        // odhadovat znovu.
        int effectiveFps = 30;
    };

    explicit LedRingWorker(QObject *parent = nullptr);

public slots:
    void run(std::vector<Job> jobs);
    void cancel();
    void togglePause();

signals:
    // jobIndex/jobCount jsou 1-based (např. "2/8"); etaMs = odhad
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
