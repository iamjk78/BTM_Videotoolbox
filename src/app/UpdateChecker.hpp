#pragma once

#include <QObject>
#include <QString>

class QThread;
class UpdateWorker;

// Kontrola/stažení/instalace nové verze appky z GitHub Releases (veřejný
// repozitář, bez přihlášení). Na Windows se instalátor stáhne, ověří (SHA-256
// a podpis vydavatele) a spustí; na ostatních platformách appka jen oznámí
// novou verzi s odkazem na stránku vydání.
//
// Veškerá práce se sítí běží v UpdateWorker na vlastním QThread — tahle třída
// je jen tenká fasáda na hlavním vlákně, která hlídá `m_busy` a porovnává
// verze.
class UpdateChecker : public QObject {
    Q_OBJECT

public:
    explicit UpdateChecker(QObject *parent = nullptr);
    ~UpdateChecker() override;

    // silent=true: startup kontrola — upToDate/checkFailed se v tichém
    // režimu jen predávají volajícímu s příznakem (žádný dialog).
    // updateAvailable se hlásí vždy, ať uživatel novou verzi nepropásne.
    void checkForUpdates(bool silent);

    void downloadAndInstall(const QString &installerUrl, const QString &checksumUrl,
                             const QString &installerFileName);

    bool isBusy() const { return m_busy; }

    // Veřejné kvůli testovatelnosti/čitelnosti — čisté porovnání dvou
    // řetězců verze bez závislosti na instanci.
    static bool isNewerVersion(const QString &remote, const QString &current);

signals:
    // installerUrl je prázdné, když se verze nedá nainstalovat přímo z appky —
    // volající pak uživatele odkáže na releaseUrl.
    void updateAvailable(const QString &version, const QString &releaseUrl,
                          const QString &installerUrl, const QString &checksumUrl,
                          const QString &installerFileName);
    void upToDate(bool silent);
    void checkFailed(const QString &error, bool silent);
    void downloadProgress(qint64 received, qint64 total);
    void installerStarted();
    void installFailed(const QString &error);

    // Interní signály pro předání práce workeru na jeho vlákně — nejsou
    // součástí veřejného rozhraní, ať MainWindow/LauncherWidget nemusí nic
    // vědět o vlákně/workeru uvnitř.
    void requestCheck();
    void requestDownload(const QString &installerUrl, const QString &checksumUrl,
                          const QString &installerFileName);

private slots:
    void onLatestFound(const QString &version, const QString &releaseUrl,
                        const QString &installerUrl, const QString &checksumUrl,
                        const QString &installerFileName);
    void onWorkerCheckFailed(const QString &error);
    void onWorkerInstallFailed(const QString &error);

private:
    QThread *m_thread = nullptr;
    UpdateWorker *m_worker = nullptr;
    bool m_busy = false;
    bool m_pendingSilent = false;
};
