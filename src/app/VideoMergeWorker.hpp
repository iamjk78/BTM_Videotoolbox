#pragma once

#include "../core/VideoMergeEncoder.hpp"

#include <QObject>
#include <QString>
#include <QStringList>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <vector>

// Zpracuje jedno nebo víc spojení videí na pozadí (přesunuto do QThread ve
// VideoMergePage) — stejný vzor jako VideoToH26xWorker (progress/ETA,
// zrušení, pauza), jen Job nese více zdrojů (sourcePaths) místo jednoho.
class VideoMergeWorker : public QObject {
    Q_OBJECT

public:
    struct Job {
        QStringList sourcePaths;  // v pořadí, ve kterém se mají spojit
        VideoMergeSettings settings;
        QString outputPath;
        // Skutečný výstupní fps (VideoEncoderCommon::resolveEffectiveFps()),
        // dopočítaný stránkou při sestavení jobu (ta zná fps referenčního
        // videa ze VideoMetadata) — worker/verify() ho pak nemusí znovu odhadovat.
        int effectiveFps = 30;
    };

    explicit VideoMergeWorker(QObject *parent = nullptr);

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
