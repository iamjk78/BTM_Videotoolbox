#include "UpdateChecker.hpp"
#include "UpdateWorker.hpp"

#include <QCoreApplication>
#include <QThread>
#include <QVersionNumber>

UpdateChecker::UpdateChecker(QObject *parent) : QObject(parent) {
    m_thread = new QThread(this);
    m_worker = new UpdateWorker();
    m_worker->moveToThread(m_thread);

    // deleteLater musí být zapojený PŘED thread->quit()/wait() v
    // destruktoru — jinak se worker smaže až po skončení event loopu jeho
    // vlákna a deleteLater se nikdy neprovede (stejná chyba jako dřív u
    // ostatních *Worker tříd, viz #75).
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);

    connect(this, &UpdateChecker::requestCheck, m_worker, &UpdateWorker::checkForUpdates);
    connect(this, &UpdateChecker::requestDownload, m_worker, &UpdateWorker::downloadAndInstall);

    connect(m_worker, &UpdateWorker::latestFound, this, &UpdateChecker::onLatestFound);
    connect(m_worker, &UpdateWorker::checkFailed, this, &UpdateChecker::onWorkerCheckFailed);
    connect(m_worker, &UpdateWorker::downloadProgress, this, &UpdateChecker::downloadProgress);
    connect(m_worker, &UpdateWorker::installerStarted, this, &UpdateChecker::installerStarted);
    connect(m_worker, &UpdateWorker::installFailed, this, &UpdateChecker::onWorkerInstallFailed);

    m_thread->start();
}

UpdateChecker::~UpdateChecker() {
    m_thread->quit();
    // Worker může čekat na síť (HTTP má timeout, ale ne nulový) — appka se kvůli
    // tomu nesmí zavírat donekonečna.
    if (!m_thread->wait(10000)) {
        m_thread->terminate();
        m_thread->wait();
    }
}

void UpdateChecker::checkForUpdates(bool silent) {
    if (m_busy) {
        // Ruční kontrola během tiché (po startu) — výsledek se má uživateli ukázat.
        if (!silent) m_pendingSilent = false;
        return;
    }
    m_busy = true;
    m_pendingSilent = silent;
    emit requestCheck();
}

void UpdateChecker::downloadAndInstall(const QString &installerUrl, const QString &checksumUrl,
                                        const QString &installerFileName) {
    if (m_busy) {
        return;
    }
    m_busy = true;
    emit requestDownload(installerUrl, checksumUrl, installerFileName);
}

bool UpdateChecker::isNewerVersion(const QString &remote, const QString &current) {
    const QVersionNumber r = QVersionNumber::fromString(remote).normalized();
    const QVersionNumber c = QVersionNumber::fromString(current).normalized();
    if (r.isNull() || c.isNull()) {
        return false;
    }
    return QVersionNumber::compare(r, c) > 0;
}

void UpdateChecker::onLatestFound(const QString &version, const QString &releaseUrl,
                                   const QString &installerUrl, const QString &checksumUrl,
                                   const QString &installerFileName) {
    m_busy = false;
    if (isNewerVersion(version, QCoreApplication::applicationVersion())) {
        emit updateAvailable(version, releaseUrl, installerUrl, checksumUrl, installerFileName);
    } else {
        emit upToDate(m_pendingSilent);
    }
}

void UpdateChecker::onWorkerCheckFailed(const QString &error) {
    m_busy = false;
    emit checkFailed(error, m_pendingSilent);
}

void UpdateChecker::onWorkerInstallFailed(const QString &error) {
    m_busy = false;
    emit installFailed(error);
}
