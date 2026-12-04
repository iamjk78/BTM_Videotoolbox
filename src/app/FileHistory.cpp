#include "FileHistory.hpp"
#include <QSettings>
#include <QVariantList>
#include <QVariantMap>

namespace {
constexpr const char *kSettingsKey = "fileHistory/entries";
constexpr int kMaxEntries = 500;  // ať QSettings neroste bez omezení
}

void FileHistory::addEntry(const QString &filePath, const QString &toolName) {
    QSettings settings;
    QVariantList list = settings.value(kSettingsKey).toList();

    QVariantMap entry;
    entry["filePath"] = filePath;
    entry["toolName"] = toolName;
    entry["createdAt"] = QDateTime::currentDateTime();
    list.append(entry);

    while (list.size() > kMaxEntries) {
        list.removeFirst();
    }

    settings.setValue(kSettingsKey, list);
}

void FileHistory::clear() {
    QSettings settings;
    settings.remove(kSettingsKey);
}

std::vector<FileHistoryEntry> FileHistory::loadAll() {
    QSettings settings;
    const QVariantList list = settings.value(kSettingsKey).toList();

    std::vector<FileHistoryEntry> result;
    result.reserve(static_cast<size_t>(list.size()));
    for (const QVariant &item : list) {
        const QVariantMap map = item.toMap();
        result.push_back({
            map["filePath"].toString(),
            map["toolName"].toString(),
            map["createdAt"].toDateTime()
        });
    }
    return result;
}
