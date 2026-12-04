#include "UpdateWorker.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVersionNumber>
#include <algorithm>

#ifdef Q_OS_WIN
#include "UpdateSignature.hpp"
#endif

namespace {

const QUrl kLatestReleaseApi(
    QStringLiteral("https://api.github.com/repos/iamjk78/BTM_Videotoolbox/releases/latest"));
const QRegularExpression kInstallerNameRe(
    QStringLiteral(R"(^BTMVideotoolbox-Setup-(\d+\.\d+\.\d+)\.exe$)"));

constexpr int kTransferTimeoutMs = 30'000;
constexpr qint64 kMaxApiBytes = 1LL * 1024 * 1024;

#ifdef Q_OS_WIN
constexpr qint64 kMaxSmallFileBytes = 4096;
constexpr qint64 kMaxInstallerBytes = 200LL * 1024 * 1024;

// Instalátor, kontrolní součet i podpis se stahují jen z přílohy vydání
// tohoto repozitáře — adresa z API odpovědi se před použitím kontroluje.
const QString kDownloadUrlPrefix =
    QStringLiteral("https://github.com/iamjk78/BTM_Videotoolbox/releases/download/");

bool isTrustedDownloadUrl(const QString &url) {
    return url.startsWith(kDownloadUrlPrefix);
}

// Připraví (a vyčistí) dočasnou složku pro stažený instalátor a vrátí její
// cestu. Složka patří výhradně appce, takže se maže všechno v ní — bez
// úklidu by tam po každé aktualizaci natrvalo zůstal ~50-100 MB velký
// spustitelný soubor předchozí verze.
//
// Mazání je best-effort: instalátor, který zrovna běží, je na Windows
// zamčený a smazat nejde. Takový zbytek zmizí při příští aktualizaci, kdy
// už neběží — proto se případné selhání jen ignoruje a stahování
// pokračuje.
QString prepareTempDir() {
    const QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) +
                             QStringLiteral("/BTMVideotoolboxUpdate");
    QDir dir(tempDir);
    dir.mkpath(QStringLiteral("."));  // no-op, pokud už existuje

    const auto stale = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo &entry : stale) {
        QFile::remove(entry.absoluteFilePath());
    }
    return tempDir;
}

// Řádek "<sha256>  <název souboru>" pro zadaný instalátor.
bool parseExpectedHash(const QByteArray &raw, const QString &installerFileName, QString *expectedHash) {
    const QRegularExpression whitespace(QStringLiteral("\\s+"));
    const auto lines = QString::fromUtf8(raw).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QStringList parts = line.split(whitespace, Qt::SkipEmptyParts);
        if (parts.size() >= 2 && parts[0].length() == 64 && parts[1] == installerFileName) {
            *expectedHash = parts[0];
            return true;
        }
    }
    return false;
}
#endif

}  // namespace

UpdateWorker::UpdateWorker(QObject *parent) : QObject(parent) {}

// Vytvoří se až při prvním použití, aby žil ve vlákně workeru (QObject
// vytvořený v hlavním vlákně a používaný z jiného by porušil vláknovou
// afinitu).
QNetworkAccessManager *UpdateWorker::network() {
    if (!m_network) {
        m_network = new QNetworkAccessManager(this);
    }
    return m_network;
}

bool UpdateWorker::httpGet(const QUrl &url, QByteArray *body, QString *error, qint64 maxBytes) {
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("BTMVideotoolbox/%1").arg(QCoreApplication::applicationVersion()));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(kTransferTimeoutMs);

    QNetworkReply *reply = network()->get(request);
    QEventLoop loop;
    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    connect(reply, &QNetworkReply::downloadProgress, &loop, [reply, maxBytes](qint64 received, qint64) {
        if (received > maxBytes) {
            reply->abort();
        }
    });
    loop.exec();

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString networkErrorText = reply->errorString();
    *body = reply->readAll();
    reply->deleteLater();

    if (status == 404) {
        *error = QStringLiteral("Na GitHubu zatím není žádné vydání.");
        return false;
    }
    if (status == 403 || status == 429) {
        *error = QStringLiteral("GitHub dočasně odmítl dotaz (příliš mnoho požadavků). Zkuste to později.");
        return false;
    }
    if (networkError != QNetworkReply::NoError) {
        *error = QStringLiteral("Nepodařilo se spojit s GitHubem: %1").arg(networkErrorText);
        return false;
    }
    if (body->size() > maxBytes) {
        *error = QStringLiteral("Odpověď GitHubu je neočekávaně velká.");
        return false;
    }
    return true;
}

void UpdateWorker::checkForUpdates() {
    QByteArray body;
    QString error;
    if (!httpGet(kLatestReleaseApi, &body, &error, kMaxApiBytes)) {
        emit checkFailed(error);
        return;
    }

    const QJsonObject release = QJsonDocument::fromJson(body).object();
    QString version = release.value(QStringLiteral("tag_name")).toString();
    if (version.startsWith(QLatin1Char('v'))) {
        version.remove(0, 1);
    }
    if (QVersionNumber::fromString(version).isNull()) {
        emit checkFailed(QStringLiteral("Odpověď GitHubu neobsahuje platné číslo verze."));
        return;
    }
    const QString releaseUrl = release.value(QStringLiteral("html_url")).toString();

    QString installerUrl;
    QString checksumUrl;
    QString installerFileName;
#ifdef Q_OS_WIN
    const QJsonArray assets = release.value(QStringLiteral("assets")).toArray();
    QString checksumFileName;
    for (const QJsonValue &value : assets) {
        const QString name = value.toObject().value(QStringLiteral("name")).toString();
        const QRegularExpressionMatch match = kInstallerNameRe.match(name);
        if (match.hasMatch() && match.captured(1) == version) {
            installerFileName = name;
            checksumFileName = name;
            checksumFileName.replace(QStringLiteral(".exe"), QStringLiteral(".sha256.txt"));
        }
    }
    if (!installerFileName.isEmpty()) {
        for (const QJsonValue &value : assets) {
            const QJsonObject asset = value.toObject();
            const QString name = asset.value(QStringLiteral("name")).toString();
            const QString url = asset.value(QStringLiteral("browser_download_url")).toString();
            if (name == installerFileName && isTrustedDownloadUrl(url)) {
                installerUrl = url;
            } else if (name == checksumFileName && isTrustedDownloadUrl(url)) {
                checksumUrl = url;
            }
        }
        // Bez kontrolního součtu se nic neinstaluje — uživatel se odkáže na
        // stránku vydání.
        if (installerUrl.isEmpty() || checksumUrl.isEmpty()) {
            installerUrl.clear();
            checksumUrl.clear();
            installerFileName.clear();
        }
    }
#endif
    emit latestFound(version, releaseUrl, installerUrl, checksumUrl, installerFileName);
}

#ifdef Q_OS_WIN

void UpdateWorker::downloadAndInstall(const QString &installerUrl, const QString &checksumUrl,
                                       const QString &installerFileName) {
    if (!isTrustedDownloadUrl(installerUrl) || !isTrustedDownloadUrl(checksumUrl) ||
        !kInstallerNameRe.match(installerFileName).hasMatch()) {
        emit installFailed(QStringLiteral("Adresa instalátoru není z důvěryhodného zdroje."));
        return;
    }
    const QString signatureUrl = installerUrl + QStringLiteral(".sig");

    QString error;
    QByteArray checksumRaw;
    QString expectedHash;
    if (!httpGet(QUrl(checksumUrl), &checksumRaw, &error, kMaxSmallFileBytes)) {
        emit installFailed(error);
        return;
    }
    if (!parseExpectedHash(checksumRaw, installerFileName, &expectedHash)) {
        emit installFailed(QStringLiteral("Kontrolní součet pro %1 nebyl nalezen.").arg(installerFileName));
        return;
    }

    QByteArray signature;
    if (!httpGet(QUrl(signatureUrl), &signature, &error, kMaxSmallFileBytes) || signature.isEmpty()) {
        emit installFailed(QStringLiteral(
            "Instalátor nemá podpis — aktualizace se z bezpečnostních důvodů neprovede."));
        return;
    }

    const QString localPath = prepareTempDir() + QStringLiteral("/") + installerFileName;
    QFile dest(localPath);
    if (!dest.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit installFailed(QStringLiteral("Nelze uložit instalátor do dočasné složky."));
        return;
    }

    QNetworkRequest request{QUrl(installerUrl)};
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("BTMVideotoolbox/%1").arg(QCoreApplication::applicationVersion()));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(kTransferTimeoutMs);

    QNetworkReply *reply = network()->get(request);
    qint64 received = 0;
    bool writeFailed = false;
    QEventLoop loop;
    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    connect(reply, &QNetworkReply::readyRead, &loop, [&] {
        const QByteArray chunk = reply->readAll();
        received += chunk.size();
        if (received > kMaxInstallerBytes || dest.write(chunk) != chunk.size()) {
            writeFailed = true;
            reply->abort();
            return;
        }
    });
    connect(reply, &QNetworkReply::downloadProgress, this, &UpdateWorker::downloadProgress);
    loop.exec();

    const bool ok = reply->error() == QNetworkReply::NoError && !writeFailed;
    const QString networkErrorText = reply->errorString();
    reply->deleteLater();
    const bool flushed = dest.flush();
    dest.close();

    if (!ok || !flushed || dest.error() != QFileDevice::NoError) {
        QFile::remove(localPath);
        emit installFailed(ok || writeFailed
            ? QStringLiteral("Zápis instalátoru na disk selhal, nebo je instalátor neočekávaně velký.")
            : QStringLiteral("Stažení instalátoru selhalo: %1").arg(networkErrorText));
        return;
    }

    // Ověřuje se kopie na disku (ne bajty z paměti), co nejblíž spuštění — jinak by
    // useknutý nebo podvržený soubor prošel kontrolou a byl by spuštěn.
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QFile verifyFile(localPath);
    if (!verifyFile.open(QIODevice::ReadOnly) || verifyFile.size() != received || !hash.addData(&verifyFile)) {
        verifyFile.close();
        QFile::remove(localPath);
        emit installFailed(QStringLiteral("Instalátor uložený na disku nejde ověřit nebo je neúplný — instalace zrušena."));
        return;
    }
    verifyFile.close();

    const QString actualHash = QString::fromLatin1(hash.result().toHex());
    if (actualHash.compare(expectedHash, Qt::CaseInsensitive) != 0) {
        QFile::remove(localPath);
        emit installFailed(QStringLiteral(
            "Ověření integrity staženého souboru selhalo — instalace zrušena."));
        return;
    }

    // Kontrolní součet chrání jen před poškozením přenosu; původ instalátoru
    // ověřuje až podpis vydavatele.
    UpdateSignature::Digest digest;
    const QByteArray raw = hash.result();
    std::copy_n(raw.constBegin(), digest.size(), digest.begin());
    std::string signatureError;
    if (!UpdateSignature::verify(digest, signature.toStdString(), &signatureError)) {
        QFile::remove(localPath);
        emit installFailed(QStringLiteral("Podpis instalátoru není platný (%1) — instalace zrušena.")
                               .arg(QString::fromStdString(signatureError)));
        return;
    }

    const bool started = QProcess::startDetached(
        localPath, {QStringLiteral("/VERYSILENT"), QStringLiteral("/NORESTART")});
    if (!started) {
        emit installFailed(QStringLiteral("Instalátor se nepodařilo spustit."));
        return;
    }
    emit installerStarted();
}

#else

// Mimo Windows se instalátor nestahuje (dmg je nepodepsaný, instaluje se
// ručně) — appka jen odkáže na stránku vydání.
void UpdateWorker::downloadAndInstall(const QString &, const QString &, const QString &) {
    emit installFailed(QStringLiteral(
        "Automatické aktualizace jsou jen pro Windows. Novou verzi stáhněte ze stránky vydání na GitHubu."));
}

#endif
