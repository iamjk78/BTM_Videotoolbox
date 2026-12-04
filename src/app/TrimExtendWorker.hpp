#pragma once

#include "../core/TrimExtendEncoder.hpp"

#include <QObject>
#include <QString>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <vector>

// Zpracuje jedno nebo víc videí na pozadí — stejný vzor jako
// VideoToH26xWorker (progress/ETA, zrušení, pauza). Job nese sourcePath
// jen kvůli kontrole, že výstup nepřepíše zdroj (viz TrimExtendPage) —
// verify() na rozdíl od VideoToH26xWorker nepotřebuje délku zdroje,
// cílová délka je vždy pevných 10 s.
class TrimExtendWorker : public QObject {
    Q_OBJECT

public:
    struct Job {
        QString sourcePath;
        TrimExtendSettings settings;
        QString outputPath;
        // Skutečný výstupní fps (TrimExtendEncoder::resolveEffectiveFps()),
        // dopočítaný stránkou při sestavení jobu — worker/verify() ho pak
        // nemusí znovu odhadovat.
        int effectiveFps = 30;
    };

    explicit TrimExtendWorker(QObject *parent = nullptr);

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
