#pragma once

#include "ComboBoxStyle.hpp"
#include <QAbstractItemView>
#include <QColor>
#include <QComboBox>
#include <QDir>
#include <QMetaType>
#include <QSettings>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QString>
#include <QList>
#include <QUuid>
#include <QVariant>

// Cílová umístění nabízená v roletce "Kam se uloží videosoubor/obrázek".
//
// Dřív byl seznam napevno 2 položky (Downloads, pevná síťová složka), vybírané
// podle POZICE v seznamu (int index) — jakmile appka umožnila uživateli
// přidávat a odebírat vlastní složky, pozice přestala být bezpečný
// identifikátor: smazání jedné vlastní položky by posunulo pozice všem
// za ní a jiné stránce, která má uloženou "položku č. 2", by potichu
// podstrčilo jinou složku. Vestavěné i vlastní položky proto mají
// stabilní `id` (item-data comba), které se neposouvá bez ohledu na to,
// kolik dalších položek přibude nebo ubude.
namespace OutputLocations {

struct Location {
    QString id;
    QString label;
    QString path;
    bool removable = false;
};

constexpr const char *kDownloadsId = "downloads";

namespace detail {
constexpr const char *kCustomLocationsKey = "output/customLocations";
}

namespace detail {

// Seznam se čte podstatně častěji, než se mění: pathForId() volá all() pro
// KAŽDÝ vložený zdroj uvnitř resolveAllOutputs(), a ta běží při každém
// stisku klávesy v poli názvu souboru. Bez cache to u deseti vložených
// videí znamená deset průchodů QSettings polem na znak. Invaliduje se
// v addCustom()/removeCustom() — jediných dvou místech, kde se seznam mění.
//
// Předpokládá jednu běžící instanci appky: kdyby druhá instance přidala
// umístění, tahle by ho uviděla až po restartu. Appka se spouští jako
// jedno okno na uživatele, takže je to přijatelné.
inline QList<Location> &cache() {
    static QList<Location> instance;
    return instance;
}

inline void invalidateCache() {
    cache().clear();
}

}  // namespace detail

// Vestavěné + vlastní umístění, v tomhle pořadí (vestavěné první).
inline QList<Location> all() {
    QList<Location> &cached = detail::cache();
    if (!cached.isEmpty()) {
        return cached;
    }

    QList<Location> result;
    result.append({kDownloadsId,
                    "Složka Downloads na počítači uživatele",
                    QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
                    false});

    QSettings settings;
    const int count = settings.beginReadArray(detail::kCustomLocationsKey);
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        result.append({settings.value("id").toString(),
                        settings.value("label").toString(),
                        settings.value("path").toString(),
                        true});
    }
    settings.endArray();

    cached = result;
    return result;
}

inline QString pathForId(const QString &id) {
    for (const auto &loc : all()) {
        if (loc.id == id) {
            return loc.path;
        }
    }
    return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
}

inline QString labelForId(const QString &id) {
    for (const auto &loc : all()) {
        if (loc.id == id) {
            return loc.label;
        }
    }
    return QString();
}

// Přidá vlastní umístění a vrátí jeho nové id.
inline QString addCustom(const QString &label, const QString &path) {
    QList<Location> customOnly;
    QSettings settings;
    int count = settings.beginReadArray(detail::kCustomLocationsKey);
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        customOnly.append({settings.value("id").toString(),
                            settings.value("label").toString(),
                            settings.value("path").toString(),
                            true});
    }
    settings.endArray();

    const QString newId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    customOnly.append({newId, label, path, true});

    // Nejdřív celou skupinu smazat a zapsat znovu od nuly — beginWriteArray
    // sám o sobě nezkrátí pole, pokud by bylo kratší než to předchozí.
    settings.remove(detail::kCustomLocationsKey);
    settings.beginWriteArray(detail::kCustomLocationsKey);
    for (int i = 0; i < customOnly.size(); ++i) {
        settings.setArrayIndex(i);
        settings.setValue("id", customOnly[i].id);
        settings.setValue("label", customOnly[i].label);
        settings.setValue("path", customOnly[i].path);
    }
    settings.endArray();
    detail::invalidateCache();
    return newId;
}

inline void removeCustom(const QString &id) {
    QList<Location> remaining;
    QSettings settings;
    const int count = settings.beginReadArray(detail::kCustomLocationsKey);
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        const QString storedId = settings.value("id").toString();
        if (storedId != id) {
            remaining.append({storedId, settings.value("label").toString(),
                               settings.value("path").toString(), true});
        }
    }
    settings.endArray();

    settings.remove(detail::kCustomLocationsKey);
    settings.beginWriteArray(detail::kCustomLocationsKey);
    for (int i = 0; i < remaining.size(); ++i) {
        settings.setArrayIndex(i);
        settings.setValue("id", remaining[i].id);
        settings.setValue("label", remaining[i].label);
        settings.setValue("path", remaining[i].path);
    }
    settings.endArray();
    detail::invalidateCache();
}

// Bezpečně přečte uloženou volbu z QSettings — a pokud jde o starý formát
// (int pozice z doby před touhle změnou), tiše ji přemapuje na nové id
// a rovnou přepíše v QSettings, ať uživatel o svou dosavadní volbu
// nepřijde a další čtení už narazí na nový formát.
inline QString readSelectedId(const QString &key, const QString &defaultId) {
    QSettings settings;
    const QVariant stored = settings.value(key);
    if (!stored.isValid()) {
        return defaultId;
    }
    if (stored.typeId() == QMetaType::Int || stored.typeId() == QMetaType::LongLong) {
        // Dřívější druhá pozice (pevná síťová složka) už vestavěná není.
        const QString migrated = QString(kDownloadsId);
        settings.setValue(key, migrated);
        return migrated;
    }
    const QString id = stored.toString();
    // Uložené id mohlo mezitím zaniknout (uživatel vlastní umístění
    // odebral) — v tom případě spadnout na výchozí, ne zůstat na
    // neplatné, nikde nenabízené hodnotě.
    for (const auto &loc : all()) {
        if (loc.id == id) {
            return id;
        }
    }
    return defaultId;
}

namespace detail {
inline void refreshLocationComboColor(QComboBox *combo) {
    static const QColor kDefaultBg(223, 240, 216);  // světle zelená
    static const QColor kOtherBg(248, 215, 218);    // světle červená
    const bool isDefault = combo->currentData().toString() == QString(kDownloadsId);
    const QColor &bg = isDefault ? kDefaultBg : kOtherBg;
    combo->setStyleSheet(QString("QComboBox { background-color: rgb(%1, %2, %3); color: black; }")
        .arg(bg.red()).arg(bg.green()).arg(bg.blue()));
}
}  // namespace detail

// Zapojí obarvení otevřeného/zavřeného seznamu (stejná vizuální konvence
// jako ComboBoxStyle::applyComboDefaultHighlight, ale podle id "downloads"
// místo pevného indexu — obsah comba se může kdykoli změnit přidáním
// nebo odebráním vlastního umístění). Volat JEDNOU při vytvoření comba
// (na rozdíl od populateOutputDirCombo, která se volá opakovaně).
inline void installLocationComboHighlighting(QComboBox *combo) {
    if (QAbstractItemView *view = combo->view()) {
        view->setItemDelegate(new ComboItemDelegate(combo));
    }
    QObject::connect(combo, &QComboBox::currentIndexChanged, combo,
                      [combo] { detail::refreshLocationComboColor(combo); });
}

// Naplní roletku aktuálním seznamem umístění (item-data = id) a vybere
// zadané id (pokud už neexistuje, spadne na Downloads). Volat při
// vytvoření stránky i po každém návratu z OutputLocationsDialog / na
// showEvent, ať se změny (přidání/odebrání) projeví ve všech otevřených
// stránkách bez restartu appky.
inline void populateOutputDirCombo(QComboBox *combo, const QString &selectedId) {
    static const QColor kDefaultBg(223, 240, 216);
    static const QColor kOtherBg(248, 215, 218);

    const QSignalBlocker blocker(combo);
    combo->clear();
    int selectedIndex = 0;
    const QList<Location> locations = all();
    for (int i = 0; i < locations.size(); ++i) {
        combo->addItem(locations[i].label, locations[i].id);
        combo->setItemData(i, locations[i].id == QString(kDownloadsId) ? kDefaultBg : kOtherBg,
                            Qt::BackgroundRole);
        if (locations[i].id == selectedId) {
            selectedIndex = i;
        }
    }
    combo->setCurrentIndex(selectedIndex);
    detail::refreshLocationComboColor(combo);  // signál je blokovaný, obarvit ručně
}

}  // namespace OutputLocations
