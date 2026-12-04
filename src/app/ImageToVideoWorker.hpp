#pragma once

#include "ImageToVideoEncoder.hpp"

#include <QObject>
#include <QString>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <vector>

// Zpracuje jeden nebo víc obrázků na video na pozadí (přesunuto do
// QThread v ImageToVideoPage) — umožňuje UI zůstat responzivní a hlásit
// průběh/ETA, podporuje zrušení a pauzu. Víc položek = fronta (#15).
class ImageToVideoWorker : public QObject {
    Q_OBJECT

public:
    struct Job {
        FrameConverter::RgbaImage image;
        ImageToVideoSettings settings;
        QString outputPath;
    };

    explicit ImageToVideoWorker(QObject *parent = nullptr);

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
