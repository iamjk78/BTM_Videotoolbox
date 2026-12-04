#pragma once

#include "MediaProbe.hpp"
#include <QImage>
#include <QJsonArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QThreadPool>
#include <atomic>
#include <vector>

class QWidget;

// Jeden soubor v poolu médií. Pro nedostupný soubor (`missing`) zůstává
// původní popisek (název, rozlišení, délka), ze kterého se dá poznat, o jaký
// soubor šlo — náhled se u něj nezobrazuje.
struct MediaPoolEntry {
    QString path;
    QString summary;  // dva řádky: název, "rozlišení, délka"
    QImage thumbnail;
    bool missing = false;
    bool loading = false;  // soubor se ještě kontroluje (náhled se načítá na pozadí)
    QString error;         // důvod nedostupnosti (platný, když je missing)
    bool permissionDenied = false;  // systém aplikaci do souboru nepustil (na macOS ochrana složek)
    // Údaje o souboru (platné, když není missing/loading) — scénář je potřebuje
    // při přetažení z poolu (rozlišení pozadí, délky).
    int width = 0;
    int height = 0;
    qint64 durationMs = 0;  // u obrázku se bere jako 10 s (viz kImageDurationMs)
    bool isVideo = false;
};


// Společný seznam zdrojových souborů (pool médií) pro všechny karty záložky
// Tvorba obsahu — drží ho stránka jednou a karty ho jen zobrazují. Pamatuje
// se mezi spuštěními appky (QSettings); soubor, který při načtení neexistuje
// (třeba odpojený síťový disk), v poolu zůstává označený jako nedostupný,
// dokud ho uživatel ručně neodebere.
class MediaPoolStore : public QObject {
    Q_OBJECT

public:
    // Konstruktor jen načte uložený seznam (rychlé, bez práce se soubory) —
    // položky mají stav `loading`. Samotná kontrola existence a načtení
    // náhledů běží až po startLoading(), na pozadí, položku po položce.
    MediaPoolStore(const QString &settingsKey, QObject *parent = nullptr);
    ~MediaPoolStore() override;

    // Spustí kontrolu uložených souborů na pozadí (jednou; další volání se
    // ignorují). Každá hotová položka vyvolá entryUpdated().
    void startLoading();

    const std::vector<MediaPoolEntry> &entries() const { return m_entries; }
    // Položka podle cesty (nullptr, když v poolu není).
    const MediaPoolEntry *find(const QString &path) const;

    // Přidá soubory (duplicity přeskočí); nečitelné nahlásí dialogem nad
    // `dialogParent`.
    void addFiles(const QStringList &paths, QWidget *dialogParent);
    void removePaths(const QStringList &paths);
    // Vyprázdní celý pool (soubory na disku zůstávají).
    void clear();
    // Přesune vybrané soubory (jejich vzájemné pořadí zůstane) před pozici
    // `beforeIndex` (v současném pořadí; entries().size() = na konec).
    void moveEntries(const QStringList &paths, int beforeIndex);
    // Seřadí pool podle názvu souboru (bez ohledu na velikost písmen, čísla
    // přirozeně), vzestupně A–Z nebo sestupně Z–A.
    void sortByName(bool ascending);

    // Uložení/načtení celého poolu (soubor s nastavením Tvorby obsahu). Načtení
    // seznam nahradí a soubory znovu zkontroluje na pozadí.
    // Prázdný řetězec = soubor je v pořádku; jinak popis chyby.
    static QString validateJson(const QJsonArray &array);
    QJsonArray toJson() const;
    void replaceFromJson(const QJsonArray &array);

    // Popis nedostupných souborů (název, rozlišení/délka, cesta) — pro
    // upozornění po spuštění; prázdné, když jsou dostupné všechny.
    QStringList missingDescriptions() const;
    // Je některý nedostupný soubor zamítnutý oprávněním systému?
    bool hasPermissionDenied() const;
    // Návod, jak přístup povolit (podle platformy); prázdný, když pro ni nic neplatí.
    static QString permissionHint();

    // Znovu zkontroluje nedostupné soubory. Před načtením se z nich přečte
    // začátek — soubor, který je jen zástupný (OneDrive "Files On-Demand"),
    // se tím stáhne z cloudu stejně, jako kdyby ho uživatel otevřel ručně.
    // Dialog o nedostupných souborech se po tomhle průchodu nezobrazuje.
    void recheckMissing();

signals:
    // Seznam se změnil přidáním/odebráním — pohledy ho překreslí celý.
    void changed();
    // Kontrola jedné položky skončila (načtená nebo nedostupná).
    void entryUpdated(const QString &path);
    // Kontrola všech uložených souborů doběhla.
    void loadingFinished();

private:
    void load();
    void save() const;
    // Zkontroluje soubory na pozadí; výsledky chodí přes entryUpdated().
    void probePaths(const std::vector<QString> &paths);

    QString m_settingsKey;
    std::vector<MediaPoolEntry> m_entries;
    // Před poolem (členy zanikají opačně): destruktor QThreadPool čeká i na úlohy ve frontě,
    // takže se jim příznakem řekne, ať skončí hned bez práce se soubory.
    std::atomic<quint64> m_generation{0};  // zvyšuje se při nahrazení poolu — zahodí staré kontroly
    std::atomic<bool> m_stopping{false};
    QThreadPool m_loadPool;  // jedno vlákno — kontrola nesmí zahltit procesor
    bool m_loadingStarted = false;
    bool m_silentBatch = false;  // dávka z recheckMissing() — bez loadingFinished()
    int m_pendingLoads = 0;
};
