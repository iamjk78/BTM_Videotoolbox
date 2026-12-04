#pragma once

#include "../core/PathIO.hpp"
#include <QDir>
#include <QFileInfo>
#include <QString>

// Rozpracovaný výstup se zapisuje do souboru "<název>.part.<přípona>" a až po
// úspěšném zpracování a ověření se přesune na cílovou cestu. Při chybě nebo
// zrušení tak zůstane původní soubor stejného jména (politika "Přepsat") nedotčený.
namespace OutputWork {

inline QString workPath(const QString &outputPath) {
    const QFileInfo info(outputPath);
    const QString suffix = info.suffix();
    return info.dir().filePath(info.completeBaseName() + ".part" + (suffix.isEmpty() ? QString() : "." + suffix));
}

inline bool commit(const QString &work, const QString &output) {
    return PathIO::moveFile(work.toStdString(), output.toStdString());
}

}  // namespace OutputWork
