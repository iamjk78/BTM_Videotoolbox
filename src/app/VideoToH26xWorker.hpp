#pragma once

#include "../core/VideoToH26xEncoder.hpp"

#include <QObject>
#include <QString>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <vector>

// Zpracuje jedno nebo víc videí na pozadí (přesunuto do QThread ve
// VideoToH26xPage) — stejný vzor jako ImageToVideoWorker (progress/ETA,
// zrušení, pauza), jen Job navíc nese sourcePath (potřebné pro kontrolu, že
// výstup nepřepíše zdrojové video, viz VideoToH26xPage).
class VideoToH26xWorker : public QObject {
    Q_OBJECT

public:
    struct Job {
        QString sourcePath;
        VideoToH26xSettings settings;
        QString outputPath;
        int64_t expectedDurationMs = 0;  // očekávaná délka výstupu, pro verify() po dokončení
        // Skutečný výstupní fps (VideoToH26xEncoder::resolveEffectiveFps()),
        // dopočítaný stránkou při sestavení jobu (ta zná zdrojový fps ze
        // VideoMetadata) — worker/verify() ho pak nemusí znovu odhadovat.
        int effectiveFps = 30;
    };

    explicit VideoToH26xWorker(QObject *parent = nullptr);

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
