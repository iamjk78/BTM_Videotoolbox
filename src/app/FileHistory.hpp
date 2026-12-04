#pragma once

#include <QString>
#include <QDateTime>
#include <vector>

// Trvalá evidence vytvořených souborů napříč všemi nástroji appky —
// ukládá se do QSettings (#30). Jedno sdílené místo pro zápis, ne
// zvlášť pro každou stránku.
struct FileHistoryEntry {
    QString filePath;
    QString toolName;    // "Obrázek na video", "Prozkoumat video" apod.
    QDateTime createdAt;
};

class FileHistory {
public:
    static void addEntry(const QString &filePath, const QString &toolName);
    static std::vector<FileHistoryEntry> loadAll();

    // Smaže celou evidenci. Týká se jen záznamu v appce — samotné
    // vytvořené soubory na disku zůstávají nedotčené.
    static void clear();
};
