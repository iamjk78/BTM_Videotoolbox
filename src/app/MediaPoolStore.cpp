#include "MediaPoolStore.hpp"
#include "OutputPathResolver.hpp"
#include "VideoPlayerWidget.hpp"
#include <QApplication>
#include <QCollator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSettings>
#include <algorithm>
#include <cmath>

namespace {
// Cesta s URL schématem by FFmpeg otevřel jako síťový zdroj (viz ScenarioWidget.cpp).
// UNC cesty a písmena disků (C:\) nejsou URL.
bool isUrlLikePath(const QString &path) {
    static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]+://"));
    if (scheme.match(path).hasMatch()) return true;
    for (const char *prefix : {"file:", "http:", "https:", "ftp:"}) {
        if (path.startsWith(QLatin1String(prefix), Qt::CaseInsensitive)) return true;
    }
    return false;
}
}

const MediaPoolEntry *MediaPoolStore::find(const QString &path) const {
    for (const MediaPoolEntry &e : m_entries) {
        if (OutputPathResolver::samePath(e.path, path)) {
            return &e;
        }
    }
    return nullptr;
}

MediaPoolStore::MediaPoolStore(const QString &settingsKey, QObject *parent)
    : QObject(parent), m_settingsKey(settingsKey)
{
    m_loadPool.setMaxThreadCount(1);
    load();
}

MediaPoolStore::~MediaPoolStore() {
    m_stopping = true;
}

void MediaPoolStore::load() {
    QSettings settings;
    const int count = settings.beginReadArray(m_settingsKey);
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        MediaPoolEntry entry;
        entry.path = settings.value("path").toString();
        entry.summary = settings.value("summary").toString();
        entry.width = settings.value("width").toInt();
        entry.height = settings.value("height").toInt();
        entry.durationMs = settings.value("durationMs").toLongLong();
        entry.isVideo = settings.value("isVideo").toBool();
        entry.loading = true;
        m_entries.push_back(std::move(entry));
    }
    settings.endArray();
}

void MediaPoolStore::startLoading() {
    if (m_loadingStarted) {
        return;
    }
    m_loadingStarted = true;

    std::vector<QString> paths;
    for (const MediaPoolEntry &e : m_entries) {
        paths.push_back(e.path);
    }
    probePaths(paths);
}

void MediaPoolStore::probePaths(const std::vector<QString> &paths) {
    struct ProbeResult {
        QString path;
        MediaInfo info;
        bool ok = false;
        QString error;
        bool permissionDenied = false;
    };

    m_pendingLoads += static_cast<int>(paths.size());
    if (paths.empty() && m_pendingLoads == 0) {
        emit loadingFinished();
        return;
    }

    const quint64 generation = m_generation;
    for (const QString &path : paths) {
        auto *watcher = new QFutureWatcher<ProbeResult>(this);
        connect(watcher, &QFutureWatcher<ProbeResult>::finished, this, [this, watcher, path, generation]() {
            const ProbeResult result = watcher->result();
            watcher->deleteLater();
            // Výsledek kontroly ze staré dávky (pool mezitím nahradilo načtení souboru).
            if (generation != m_generation) return;

            // Položka mohla být mezitím odebrána — hledáme podle cesty.
            auto it = std::find_if(m_entries.begin(), m_entries.end(),
                [&](const MediaPoolEntry &e) { return e.path == path; });
            if (it != m_entries.end()) {
                it->loading = false;
                if (result.ok) {
                    it->summary = result.info.summary;
                    it->thumbnail = result.info.thumbnail;
                    it->width = result.info.width;
                    it->height = result.info.height;
                    it->durationMs = result.info.durationMs;
                    it->isVideo = result.info.isVideo;
                    it->missing = false;
                    it->error.clear();
                    it->permissionDenied = false;
                } else {
                    it->missing = true;  // neexistuje nebo nejde přečíst
                    it->error = result.error;
                    it->permissionDenied = result.permissionDenied;
                }
                emit entryUpdated(path);
            }
            if (--m_pendingLoads == 0) {
                if (m_silentBatch) {
                    m_silentBatch = false;
                } else {
                    emit loadingFinished();
                }
            }
        });
        // Čtení souboru i náhled běží mimo GUI vlákno (softwarové
        // dekódování, žádné Cocoa); výsledek se přebírá ve vlákně GUI.
        watcher->setFuture(QtConcurrent::run(&m_loadPool, [path, generation, stopping = &m_stopping, current = &m_generation]() {
            ProbeResult result;
            result.path = path;
            // Zastaralá dávka (nebo zanikající pool) nemá cenu kontrolovat — úlohy čekající
            // ve frontě by jinak zdržely kontrolu nově načteného poolu.
            if (stopping->load() || generation != current->load()) {
                return result;
            }
            if (!QFileInfo::exists(path)) {
                result.error = "Soubor na této cestě neexistuje.";
                return result;
            }
            // Přečtení začátku vyvolá stažení souboru z OneDrive, je-li jen zástupný.
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) {
                result.error = file.errorString();
                result.permissionDenied = file.error() == QFileDevice::PermissionsError;
                return result;
            }
            file.read(1);
            file.close();

            QString error;
            result.info = probeMedia(path, error);
            result.ok = error.isEmpty();
            result.error = error;
            return result;
        }));
    }
}

void MediaPoolStore::recheckMissing() {
    std::vector<QString> paths;
    for (MediaPoolEntry &e : m_entries) {
        if (e.missing) {
            e.missing = false;
            e.loading = true;
            paths.push_back(e.path);
        }
    }
    if (paths.empty()) {
        return;
    }
    for (const QString &path : paths) {
        emit entryUpdated(path);
    }
    m_silentBatch = true;
    probePaths(paths);
}

void MediaPoolStore::save() const {
    QSettings settings;
    settings.beginWriteArray(m_settingsKey, static_cast<int>(m_entries.size()));
    for (size_t i = 0; i < m_entries.size(); ++i) {
        settings.setArrayIndex(static_cast<int>(i));
        settings.setValue("path", m_entries[i].path);
        settings.setValue("summary", m_entries[i].summary);
        settings.setValue("width", m_entries[i].width);
        settings.setValue("height", m_entries[i].height);
        settings.setValue("durationMs", m_entries[i].durationMs);
        settings.setValue("isVideo", m_entries[i].isVideo);
    }
    settings.endArray();
}

void MediaPoolStore::addFiles(const QStringList &paths, QWidget *dialogParent) {
    QStringList failures;
    bool added = false;
    size_t insertPos = 0;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const QString &path : paths) {
        const bool duplicate = std::any_of(m_entries.begin(), m_entries.end(),
            [&](const MediaPoolEntry &e) { return OutputPathResolver::samePath(e.path, path); });
        if (duplicate) {
            continue;  // stejný soubor podruhé nepřidáváme
        }

        QString error;
        const MediaInfo info = probeMedia(path, error);
        if (!error.isEmpty()) {
            failures << QString("%1: %2").arg(QFileInfo(path).fileName(), error);
            continue;
        }
        if (info.durationMs < kMinDurationMs) {
            failures << QString("%1: kratší než 10 s (%2 s)")
                .arg(QFileInfo(path).fileName(), formatSeconds(info.durationMs));
            continue;
        }
        MediaPoolEntry entry;
        entry.path = path;
        entry.summary = info.summary;
        entry.thumbnail = info.thumbnail;
        entry.width = info.width;
        entry.height = info.height;
        entry.durationMs = info.durationMs;
        entry.isVideo = info.isVideo;
        // Nejnověji přidané nahoře; dávka souborů zůstává ve svém pořadí.
        m_entries.insert(m_entries.begin() + insertPos, std::move(entry));
        ++insertPos;
        added = true;
    }
    QApplication::restoreOverrideCursor();

    if (added) {
        save();
        emit changed();
    }
    if (!failures.isEmpty()) {
        QMessageBox::warning(dialogParent, "Pool médií",
            "Tyto soubory se nepodařilo načíst:\n" + failures.join('\n'));
    }
}

void MediaPoolStore::clear() {
    if (m_entries.empty()) {
        return;
    }
    m_entries.clear();
    save();
    emit changed();
}

void MediaPoolStore::moveEntries(const QStringList &paths, int beforeIndex) {
    const int count = static_cast<int>(m_entries.size());
    beforeIndex = std::clamp(beforeIndex, 0, count);
    std::vector<MediaPoolEntry> moved;
    std::vector<MediaPoolEntry> rest;
    int target = 0;  // pozice cíle v seznamu po vyjmutí přesouvaných položek
    for (int i = 0; i < count; ++i) {
        if (i == beforeIndex) target = static_cast<int>(rest.size());
        MediaPoolEntry &e = m_entries[static_cast<size_t>(i)];
        (paths.contains(e.path) ? moved : rest).push_back(std::move(e));
    }
    if (beforeIndex >= count) target = static_cast<int>(rest.size());
    if (moved.empty()) {
        m_entries = std::move(rest);
        return;
    }
    rest.insert(rest.begin() + target, std::make_move_iterator(moved.begin()), std::make_move_iterator(moved.end()));
    m_entries = std::move(rest);
    save();
    emit changed();
}

void MediaPoolStore::sortByName(bool ascending) {
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(m_entries.begin(), m_entries.end(), [&](const MediaPoolEntry &a, const MediaPoolEntry &b) {
        const int cmp = collator.compare(QFileInfo(a.path).fileName(), QFileInfo(b.path).fileName());
        return ascending ? cmp < 0 : cmp > 0;
    });
    save();
    emit changed();
}

void MediaPoolStore::removePaths(const QStringList &paths) {
    const size_t before = m_entries.size();
    m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(),
        [&](const MediaPoolEntry &e) { return paths.contains(e.path); }), m_entries.end());
    if (m_entries.size() != before) {
        save();
        emit changed();
    }
}

QStringList MediaPoolStore::missingDescriptions() const {
    QStringList result;
    for (const MediaPoolEntry &e : m_entries) {
        if (!e.missing) continue;
        // summary = "název\nrozlišení, délka" → "název — rozlišení, délka"
        QString description = e.summary;
        description.replace('\n', " — ");
        QString item = QString("%1\n    %2").arg(description, e.path);
        if (!e.error.isEmpty()) {
            item += QString("\n    Důvod: %1").arg(e.error);
        }
        result << item;
    }
    return result;
}

bool MediaPoolStore::hasPermissionDenied() const {
    return std::any_of(m_entries.begin(), m_entries.end(),
        [](const MediaPoolEntry &e) { return e.missing && e.permissionDenied; });
}

QString MediaPoolStore::permissionHint() {
#ifdef Q_OS_MACOS
    return "macOS aplikaci nepouští do složky se soubory (typicky OneDrive). Povolte přístup v "
           "Nastavení systému → Soukromí a zabezpečení → Soubory a složky (případně Úplný přístup "
           "k disku) u BTMVideotoolbox, appku restartujte a v poolu klikněte na „Zkontrolovat znovu\".";
#else
    return "Systém aplikaci do souboru nepustil — zkontrolujte oprávnění ke složce.";
#endif
}

QJsonArray MediaPoolStore::toJson() const {
    QJsonArray array;
    for (const MediaPoolEntry &e : m_entries) {
        array.append(QJsonObject{{"path", e.path}, {"summary", e.summary}, {"width", e.width},
                                 {"height", e.height}, {"durationMs", e.durationMs}, {"isVideo", e.isVideo}});
    }
    return array;
}

QString MediaPoolStore::validateJson(const QJsonArray &array) {
    for (const QJsonValue &value : array) {
        if (!value.isObject()) return "položka poolu není objekt";
        const QJsonObject o = value.toObject();
        const QString path = o["path"].toString();
        if (path.isEmpty()) return "položka poolu nemá cestu k souboru";
        if (isUrlLikePath(path)) return "položka poolu odkazuje na URL nebo síťový zdroj, jen místní cesty a UNC sdílení jsou povoleny";
    }
    return {};
}

void MediaPoolStore::replaceFromJson(const QJsonArray &array) {
    m_entries.clear();
    std::vector<QString> paths;
    for (const QJsonValue &value : array) {
        const QJsonObject o = value.toObject();
        MediaPoolEntry entry;
        entry.path = o["path"].toString();
        if (entry.path.isEmpty() || std::find(paths.begin(), paths.end(), entry.path) != paths.end()) continue;
        entry.summary = o["summary"].toString();
        entry.width = o["width"].toInt();
        entry.height = o["height"].toInt();
        entry.durationMs = static_cast<qint64>(o["durationMs"].toDouble());
        entry.isVideo = o["isVideo"].toBool();
        entry.loading = true;
        paths.push_back(entry.path);
        m_entries.push_back(std::move(entry));
    }
    save();
    emit changed();
    // Soubory z načteného nastavení se zkontrolují na pozadí jako po startu appky;
    // rozběhlé kontroly starého poolu se zahodí (nová generace, nulový počet čekajících).
    ++m_generation;
    m_pendingLoads = 0;
    m_loadingStarted = true;
    probePaths(paths);
}
