#pragma once

#include "EncodeProgressDialog.hpp"
#include "DockProgress.hpp"
#include "SystemNotifier.hpp"
#include "FileHistory.hpp"

#include <QDialog>
#include <QDir>
#include <QDesktopServices>
#include <QFileInfo>
#include <QMessageBox>
#include <QObject>
#include <QProcess>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QThread>
#include <QUrl>
#include <QWidget>
#include <memory>
#include <utility>
#include <vector>

// Sdílené spuštění fronty úkolů na vlákně na pozadí — vlákno + worker,
// průběhový dialog (pauza/zrušení/ETA), Dock badge, zápis do historie
// souborů, souhrnné hlášení, systémová notifikace a otevření
// Finderu/Průzkumníku na výsledku.
//
// Dřív měla tenhle ~110řádkový blok každá stránka s frontou ve vlastní
// kopii (7×), lišící se jen typem workeru a texty — každá oprava (naposledy
// únik worker objektu při mazání až po thread->wait()) se musela dělat
// sedmkrát a bylo snadné na jednu zapomenout. Stejný princip sdílení jako
// u OutputPathResolver a VideoEncoderCommon.
namespace EncodeSession {

// Jeden sdílený vypínač napříč VŠEMI nástroji appky (ne per-nástroj) —
// zaškrtávátko v SystemUsageBar (viz MainWindow), vedle "Historie
// souborů". Výchozí zapnuto = dnešní chování beze změny.
constexpr const char *kOpenFolderAfterCreateSettingsKey = "general/openFolderAfterCreate";

// Otevře Finder/Průzkumník s daným souborem označeným.
inline void revealInFileManager(const QString &path) {
#if defined(Q_OS_MAC)
    QProcess::startDetached("open", {"-R", path});
#elif defined(Q_OS_WIN)
    QProcess::startDetached("explorer.exe", {"/select," + QDir::toNativeSeparators(path)});
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

// Texty, kterými se sezení liší mezi nástroji. Celé věty (ne skládané
// z kousků) — čeština mění rod podle výsledku ("Video vytvořeno" vs.
// "GIF vytvořen"), takže by se skládáním komolila.
struct Labels {
    QString progressAction;  // "Vytvářím GIF" — průběhový dialog
    QString dialogTitle;     // "Vytvořit GIFy" — titulek souhrnných hlášení
    QString historyTool;     // "Video na GIF" — zápis do historie souborů
    QString itemsGenitive;   // "GIFů" — "Vytvořeno GIFů: 1/3"
    QString singleDone;      // "GIF vytvořen: %1" — notifikace u jediného úkolu
};

// Blokuje (vnořená smyčka událostí průběhového dialogu), dokud fronta
// nedoběhne nebo ji uživatel nezruší. Stav tlačítek stránky si volající
// řeší sám kolem tohohle volání — sem nepatří, každá stránka je má jiná.
template <typename Worker>
void run(QWidget *page, std::vector<typename Worker::Job> jobs, const Labels &labels) {
    const int jobCount = static_cast<int>(jobs.size());

    auto dialog = new EncodeProgressDialog(labels.progressAction, page);
    auto thread = new QThread(page);
    auto worker = new Worker();
    worker->moveToThread(thread);

    struct Result { QString path; QString error; bool attempted = false; };
    // shared_ptr, ne lokální vektor zachycený referencí: connect je vázaný
    // na `page`, takže spojení přežije návrat z téhle funkce a lambda by
    // zapisovala do zaniklého zásobníku.
    auto results = std::make_shared<std::vector<Result>>(static_cast<size_t>(jobCount));

    QObject::connect(thread, &QThread::started, worker,
        [worker, jobs = std::move(jobs)]() mutable {
            worker->run(std::move(jobs));
        });
    QObject::connect(worker, &Worker::progressChanged,
                     dialog, &EncodeProgressDialog::setProgress);
    QObject::connect(worker, &Worker::progressChanged, page,
        [](int percent, qint64, int, int) {
            DockProgress::setPercent(percent);
        });
    QObject::connect(worker, &Worker::paused,
                     dialog, &EncodeProgressDialog::setPaused);
    QObject::connect(dialog, &EncodeProgressDialog::cancelRequested,
                     worker, &Worker::cancel, Qt::DirectConnection);
    QObject::connect(dialog, &EncodeProgressDialog::pauseToggleRequested,
                     worker, &Worker::togglePause, Qt::DirectConnection);
    QObject::connect(worker, &Worker::jobFinished, page,
        [results](int jobIndex, const QString &path, const QString &error) {
            if (jobIndex >= 0 && static_cast<size_t>(jobIndex) < results->size()) {
                (*results)[static_cast<size_t>(jobIndex)] = {path, error, true};
            }
        });
    // Worker se maže přes signál QThread::finished, ne deleteLater() až po
    // thread->wait() — v tu chvíli už smyčka událostí jeho vlákna neběží,
    // odložené smazání by se nikdy nevykonalo a objekt by unikl.
    QObject::connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    QObject::connect(worker, &Worker::allFinished, page,
        [dialog, thread]() {
            DockProgress::setPercent(-1);
            dialog->done(QDialog::Accepted);
            thread->quit();
            thread->wait();
            thread->deleteLater();
            dialog->deleteLater();
        });

    // Nižší priorita vlákna — ať má uživatel procesor volný pro jiné práce.
    thread->start(QThread::LowPriority);
    dialog->exec();

    int successCount = 0;
    int attemptedCount = 0;
    QString lastSuccessPath;
    QStringList failureMessages;
    bool cancelled = false;

    for (int i = 0; i < jobCount; ++i) {
        const Result &result = (*results)[static_cast<size_t>(i)];
        if (!result.attempted) {
            continue;
        }
        ++attemptedCount;
        if (result.error == "Zrušeno uživatelem.") {
            cancelled = true;
            continue;
        }
        if (!result.error.isEmpty()) {
            failureMessages << QString("%1: %2").arg(QFileInfo(result.path).fileName(), result.error);
            continue;
        }
        ++successCount;
        lastSuccessPath = result.path;
        FileHistory::addEntry(result.path, labels.historyTool);
    }

    if (cancelled && failureMessages.isEmpty()) {
        return;
    }
    if (!failureMessages.isEmpty()) {
        QMessageBox::warning(page, labels.dialogTitle,
            QString("Vytvořeno %1/%2 %3. Chyby:\n")
                .arg(successCount).arg(attemptedCount).arg(labels.itemsGenitive) +
            failureMessages.join('\n'));
    } else if (jobCount > 1) {
        QMessageBox::information(page, labels.dialogTitle,
            QString("Vytvořeno %1: %2/%3").arg(labels.itemsGenitive).arg(successCount).arg(jobCount));
    }

    if (successCount > 0) {
        const std::string body = jobCount > 1
            ? QString("Vytvořeno %1: %2/%3")
                  .arg(labels.itemsGenitive).arg(successCount).arg(jobCount).toStdString()
            : labels.singleDone.arg(QFileInfo(lastSuccessPath).fileName()).toStdString();
        SystemNotifier::notify("BTM Videotoolbox", body);
    }

    if (!lastSuccessPath.isEmpty() &&
        QSettings().value(kOpenFolderAfterCreateSettingsKey, true).toBool()) {
        revealInFileManager(lastSuccessPath);
    }
}

}  // namespace EncodeSession
