#pragma once

#include "EncodeSessionRunner.hpp"
#include <QAction>
#include <functional>
#include <QFileInfo>
#include <QMenu>
#include <QPoint>
#include <QString>

// Kontextové menu miniatury souboru (pool, scénář): zobrazení souboru ve
// správci souborů operačního systému (Finder / Průzkumník).
//
// Volitelně přidá nahoru volbu "Zkrátit na 10 sekund" (scénář): `onTrim` se
// zavolá po jejím zvolení; `trimEnabled` = false ji zašedí (už má 10 s).
inline void showMediaContextMenu(const QPoint &globalPos, const QString &path,
                                 const std::function<void()> &onTrim = {}, bool trimEnabled = false) {
    QMenu menu;
    QAction *trim = nullptr;
    if (onTrim) {
        trim = menu.addAction("Zkrátit na 10 sekund");
        trim->setEnabled(trimEnabled);
        menu.addSeparator();
    }
#if defined(Q_OS_MAC)
    const QString label = "Zobrazit ve Finderu";
#elif defined(Q_OS_WIN)
    const QString label = "Zobrazit v Průzkumníku";
#else
    const QString label = "Zobrazit složku se souborem";
#endif
    const bool exists = QFileInfo::exists(path);
    QAction *reveal = menu.addAction(exists ? label : label + " (soubor není dostupný)");
    reveal->setEnabled(exists);
    const QAction *chosen = menu.exec(globalPos);
    if (chosen == reveal) {
        EncodeSession::revealInFileManager(path);
    } else if (trim && chosen == trim) {
        onTrim();
    }
}
