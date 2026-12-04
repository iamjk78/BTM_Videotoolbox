#pragma once

#include "../core/ImageResizeEncoder.hpp"

#include <QObject>
#include <QString>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <vector>

// Zpracuje jeden nebo víc obrázků na pozadí — stejný vzor jako
// ImageToVideoWorker (progress/ETA, zrušení, pauza, Job/run(vector<Job>)).
// Bez PlatformThreadGuard — žádné HW dekódování videa, jen RGBA škálování
// + JPEG encode (stejně jako ImageToVideoWorker).
class ImageResizeWorker : public QObject {
    Q_OBJECT

public:
    struct Job {
        // Jen cesta, ne pixely — obrázek načte worker z disku až těsně před
        // zpracováním a hned ho zase uvolní. Kdyby Job nesl dekódovaná data,
        // držela by fronta v paměti všechny najednou (12Mpx fotka ≈ 48 MB,
        // dvacet fotek ≈ 1 GB). Stejný princip jako u video nástrojů, které
        // taky streamují ze zdroje.
        QString sourcePath;
        ImageResizeSettings settings;
        QString outputPath;
        // Cílové rozměry dopočítané stránkou (ImageResizeEncoder::
        // computeTargetSize()) — verify() je pak nemusí znovu počítat.
        int expectedWidth = 0;
        int expectedHeight = 0;
    };

    explicit ImageResizeWorker(QObject *parent = nullptr);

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
