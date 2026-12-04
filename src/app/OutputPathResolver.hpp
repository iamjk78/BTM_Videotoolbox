#pragma once

#include <QString>
#include <QStringList>

// Jediné místo, které rozhoduje, kam se zapíše výstupní soubor.
//
// Dřív tohle rozhodování žilo jen v živé kontrole UI (updateExistingFileCheck),
// zatímco sestavení úkolu si pak jen přečetlo text z pole — politika
// "Přepsat/Přejmenovat" se tak dala obejít a dva úkoly ve frontě mohly tiše
// mířit na stejný soubor. Proto sem: obě cesty (živá kontrola i sestavení
// úkolu) volají stejnou funkci se stejnými vstupy a dostanou stejný výsledek.
namespace OutputPathResolver {

enum class ExistingFilePolicy {
    Overwrite,  // roletka "Přepsat"
    Rename,     // roletka "Přejmenovat"
};

enum class Status {
    Ok,              // cesta je volná, nic se nemuselo řešit
    WillOverwrite,   // soubor existuje a politika je Přepsat (jen varování)
    Renamed,         // soubor/rezervace existovaly, název byl změněn
    SourceConflict,  // kolize se zdrojovým souborem — blokující
    QueueConflict,   // kolize s výstupem jiného úkolu ve frontě — blokující
    NoFreeName,      // ani po mnoha pokusech se nenašel volný název
};

struct Request {
    QString outputDir;
    QString fileName;  // jen jméno souboru, bez cesty (volající si ho ořízne)
    ExistingFilePolicy policy = ExistingFilePolicy::Rename;

    // Zdroj právě sestavovaného úkolu — výstup ho nikdy nesmí přepsat.
    // Prázdné u nástrojů, které zdrojový soubor při kódování už nečtou
    // (Obrázek na video drží obrázek v paměti).
    QString sourcePath;

    // Výstupy úkolů, které už čekají ve frontě — chovají se jako "soubor
    // už existuje" (ještě nevznikly na disku, ale vzniknou).
    QStringList reservedOutputs;

    // Zdroje úkolů čekajících ve frontě — výstup je nesmí přepsat, jinak by
    // se dřív zpracovaný úkol podřízl tomu pozdějšímu.
    QStringList protectedSources;
};

struct Result {
    Status status = Status::Ok;
    QString path;      // výsledná plná cesta
    QString fileName;  // výsledné jméno (po případném přejmenování)
    QString message;   // hotový text pro UI; prázdný, když není co hlásit

    // Blokující stavy nesmí vést ke spuštění kódování.
    bool isBlocking() const {
        return status == Status::SourceConflict || status == Status::QueueConflict ||
               status == Status::NoFreeName;
    }
};

Result resolve(const Request &request);

// Ukazují obě cesty na tentýž soubor? Porovnává kanonické cesty (řeší
// symlinky i velikost písmen na case-insensitive discích); u souboru, který
// ještě neexistuje, spadne zpět na absolutní cestu.
bool samePath(const QString &a, const QString &b);

}  // namespace OutputPathResolver
