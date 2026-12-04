#include "OutputPathResolver.hpp"

#include <QDir>
#include <QFileInfo>

namespace OutputPathResolver {
namespace {

// Strop pokusů o nalezení volného názvu — v praxi se využije první nebo
// druhý, tohle je jen pojistka proti nekonečné smyčce. Každý pokus přidá
// další prefix "NEW_" (4 znaky), takže i při vyčerpání zůstane název
// bezpečně pod limitem délky jména souboru (255 bajtů).
constexpr int kMaxRenameAttempts = 20;

// Normalizovaná podoba cesty pro porovnávání. canonicalFilePath() je
// prázdné u souboru, který ještě neexistuje — typicky právě u plánovaného
// výstupu — a tehdy zbývá jen porovnání řetězců. Na macOS/Windows, kde je
// souborový systém necitlivý na velikost písmen, by tak "Spot.mp4" a
// "spot.mp4" vyšly jako různé soubory, přestože na disku míří na jeden;
// dva úkoly ve frontě by si pak tiše přepsaly výsledek navzájem.
// Velikost písmen se proto skládá v OBOU větvích — jinak by se porovnávala
// nesložená kanonická cesta se složenou absolutní a shoda by unikla.
QString canonical(const QString &path) {
    const QFileInfo info(path);
    const QString canonicalPath = info.canonicalFilePath();
    const QString normalized = canonicalPath.isEmpty() ? info.absoluteFilePath() : canonicalPath;
#if defined(Q_OS_WIN) || defined(Q_OS_MAC)
    return normalized.toCaseFolded();
#else
    return normalized;
#endif
}

// Název pro N-tý pokus o přejmenování: každý pokus předsadí další prefix
// "NEW_" (NEW_spot.mp4 → NEW_NEW_spot.mp4 → …). Zavedená a v nápovědě
// popsaná konvence appky — žádné pořadové číslování.
QString renamedCandidate(const QString &fileName, int attempt) {
    const QFileInfo info(fileName);
    const QString base = info.completeBaseName();
    const QString suffix = info.suffix().isEmpty() ? QString() : "." + info.suffix();

    return QString("NEW_").repeated(attempt) + base + suffix;
}

}  // namespace

bool samePath(const QString &a, const QString &b) {
    if (a.isEmpty() || b.isEmpty()) {
        return false;
    }
    return canonical(a) == canonical(b);
}

Result resolve(const Request &request) {
    Result result;
    // Z názvu bereme jen samotné jméno souboru. Stránky sem sice posílají
    // už oříznutý text, ale QDir::filePath() by jinak "../x.mp4" i absolutní
    // cestu poslušně pustilo mimo zvolenou cílovou složku — a tenhle resolver
    // je podle CLAUDE.md povinný pro každou dlaždici včetně budoucích, takže
    // se nesmí spoléhat, že si to každý volající ošetří sám.
    const QString safeFileName = QFileInfo(request.fileName).fileName();

    result.fileName = safeFileName;
    result.path = QDir(request.outputDir).filePath(safeFileName);

    // Kolize se zdrojem (vlastním i cizím ve frontě) je blokující vždy —
    // přepsat vstup rozpracovaného úkolu nelze zachránit přejmenováním
    // výstupu na něco jiného, protože uživatel chtěl právě tenhle název.
    auto conflictsWithAnySource = [&request](const QString &candidatePath) {
        if (samePath(candidatePath, request.sourcePath)) {
            return true;
        }
        for (const QString &protectedSource : request.protectedSources) {
            if (samePath(candidatePath, protectedSource)) {
                return true;
            }
        }
        return false;
    };

    auto isReserved = [&request](const QString &candidatePath) {
        for (const QString &reserved : request.reservedOutputs) {
            if (samePath(candidatePath, reserved)) {
                return true;
            }
        }
        return false;
    };

    const bool sourceConflict = conflictsWithAnySource(result.path);
    // S politikou "Přejmenovat" se kolize se zdrojem řeší stejně jako
    // kolize s libovolným existujícím souborem — automatickým
    // přejmenováním (NEW_ prefix), ne zablokováním. Volba "Přejmenovat"
    // je sama o sobě výslovný souhlas s tím, že appka smí zvolený název
    // upravit, ať kolize vznikla s cizím souborem, nebo se zdrojem.
    // S "Přepsat" zůstává kolize se zdrojem vždy blokující — přepsat
    // vstup by byla nevratná ztráta dat, na kterou není bezpečná
    // automatická záchrana.
    const bool canRenameOutOfSourceConflict = request.policy == ExistingFilePolicy::Rename;

    if (sourceConflict && !canRenameOutOfSourceConflict) {
        result.status = Status::SourceConflict;
        result.message = "Tento název by přepsal zdrojový soubor — zvolte jiný "
                         "název nebo cílovou složku.";
        return result;
    }

    const bool existsOnDisk = QFileInfo::exists(result.path);
    const bool reserved = isReserved(result.path);

    if (!sourceConflict && !existsOnDisk && !reserved) {
        return result;  // Status::Ok
    }

    if (request.policy == ExistingFilePolicy::Overwrite) {
        // Přepsat cizí hotový soubor je uživatelovo rozhodnutí (jen ho na to
        // upozorníme), ale přepsat výstup jiného úkolu ve frontě je vždy
        // chyba — jeden z těch dvou úkolů by po sobě zanechal jen půlku práce.
        if (reserved) {
            result.status = Status::QueueConflict;
            result.message = "Do fronty už je zařazený úkol se stejným výstupním "
                             "souborem — zvolte jiný název nebo cílovou složku.";
            return result;
        }
        result.status = Status::WillOverwrite;
        result.message = "Soubor se stejným názvem již existuje a bude přepsán.";
        return result;
    }

    for (int attempt = 1; attempt <= kMaxRenameAttempts; ++attempt) {
        const QString candidateName = renamedCandidate(safeFileName, attempt);
        const QString candidatePath = QDir(request.outputDir).filePath(candidateName);
        if (QFileInfo::exists(candidatePath) || isReserved(candidatePath) ||
            conflictsWithAnySource(candidatePath)) {
            continue;
        }
        result.status = Status::Renamed;
        result.fileName = candidateName;
        result.path = candidatePath;
        return result;
    }

    result.status = Status::NoFreeName;
    result.message = "Nepodařilo se najít volný název souboru — uvolněte místo "
                     "v cílové složce nebo zvolte jiný název.";
    return result;
}

}  // namespace OutputPathResolver
