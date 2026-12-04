#pragma once

#include "PlatformThreadGuard.hpp"
#include "../core/ComplexVideoEncoder.hpp"

#include <QObject>
#include <QString>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <vector>

// Vytvoří komplexní videa (Levá, Pravá, Center) na pozadí — jedno video =
// jeden úkol fronty; stejný vzor jako ostatní workery (EncodeSession::run).
class ComplexVideoWorker : public QObject {
    Q_OBJECT

public:
    struct Job {
        std::vector<ComplexBlock> blocks;
        ComplexSettings settings;
        QString outputPath;
        PlatformThreadGuard::Priority priority = PlatformThreadGuard::Priority::Normal;
    };

    explicit ComplexVideoWorker(QObject *parent = nullptr);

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
