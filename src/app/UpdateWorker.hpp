#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;

// Běží na vlastním QThread (viz UpdateChecker) — dotazy na GitHub jsou tady
// synchronní (každý si točí vlastní QEventLoop), takže pomalá nebo nedostupná
// síť nikdy nezablokuje hlavní vlákno.
//
// Zdroj aktualizací je veřejný repozitář na GitHubu (GitHub Releases API,
// bez přihlášení). Na Windows appka umí nový instalátor i stáhnout, ověřit
// (SHA-256 + podpis vydavatele) a spustit; na ostatních platformách jen
// oznámí novou verzi s odkazem na stránku vydání (macOS dmg není podepsaný
// Apple Developer ID, takže se instaluje ručně).
class UpdateWorker : public QObject {
    Q_OBJECT

public:
    explicit UpdateWorker(QObject *parent = nullptr);

public slots:
    // Zjistí nejnovější vydání na GitHubu a emituje latestFound (bez ohledu
    // na to, jestli je novější než běžící appka — to porovnává UpdateChecker).
    void checkForUpdates();

    // installerUrl/checksumUrl pocházejí z předchozího latestFound,
    // installerFileName je jméno pro dočasnou lokální kopii i pro dohledání
    // řádku v souboru s kontrolním součtem.
    void downloadAndInstall(const QString &installerUrl, const QString &checksumUrl,
                             const QString &installerFileName);

signals:
    // installerUrl je prázdné, když se aktualizace nedá nainstalovat přímo
    // z appky (jiná platforma než Windows, nebo vydání instalátor nemá) —
    // uživatel se pak odkáže na releaseUrl.
    void latestFound(const QString &version, const QString &releaseUrl,
                      const QString &installerUrl, const QString &checksumUrl,
                      const QString &installerFileName);
    void checkFailed(const QString &error);
    void downloadProgress(qint64 received, qint64 total);
    void installerStarted();
    void installFailed(const QString &error);

private:
    QNetworkAccessManager *network();

    // Stáhne malou odpověď do paměti (API, kontrolní součet, podpis).
    bool httpGet(const QUrl &url, QByteArray *body, QString *error, qint64 maxBytes);

    QNetworkAccessManager *m_network = nullptr;
};
