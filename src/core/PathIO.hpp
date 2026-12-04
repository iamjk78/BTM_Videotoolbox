#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// UTF-8 bezpečné souborové I/O pro core vrstvu.
//
// Proč nestačí std::ifstream/std::ofstream/std::remove: na Windows berou
// úzké (char*) cesty v ANSI kódové stránce systému, ne v UTF-8. Appka
// přitom nese cesty vnitřně vždy v UTF-8 (QString::toStdString()), takže
// cesta s diakritikou (C:\Users\Jiří\…, Vánoční_spot.mp4) se neotevřela
// ani nesmazala — a selhání bylo tiché: nedokončený výstup po zrušeném
// kódování zůstal na disku, kvalita JPEG se tvářila jako nezjistitelná.
//
// Čtení/zápis jde přes FFmpeg avio, které si převod cesty na Windows dělá
// samo (stejnou cestou, jakou už používají všechny encodery). Mazání avio
// v téhle verzi FFmpegu nenabízí, proto má vlastní platformní větev.
//
// Pozn. pro app vrstvu: tam je k dispozici Qt, které Unicode řeší správně
// samo — workery proto mažou přes QFile::remove(), ne přes tenhle helper.
namespace PathIO {

// false = soubor nešel smazat (neexistuje, nebo chybí práva).
bool removeFile(const std::string &utf8Path);

// Přesune/přejmenuje soubor (nahradí případný existující cíl). false =
// nepodařilo se. Přejmenování napříč různými disky/oddíly (přes které
// obyčejný rename/_wrename selže) řeší záložním kopírováním + smazáním
// zdroje.
bool moveFile(const std::string &fromUtf8Path, const std::string &toUtf8Path);

// Velikost souboru v bajtech, nebo -1, když soubor neexistuje/nejde
// přečíst. Náhrada za std::filesystem::file_size(), které na Windows bere
// úzkou cestu ve výchozí kódové stránce procesu — u UTF-8 cesty s
// diakritikou tak hlásilo chybu i u existujícího souboru.
int64_t fileSize(const std::string &utf8Path);

// Cesta k novému dočasnému souboru v systémovém temp adresáři (fallback
// "."), název `<prefix><jedinečné id><suffix>` je čistě ASCII. Vrací UTF-8
// (ne ANSI stránku jako std::filesystem::path::string() na Windows) —
// přesně to čekají avio i x264/x265 stats. Soubor nevytváří.
std::string makeTempFilePath(const std::string &prefix, const std::string &suffix);

bool writeFile(const std::string &utf8Path, const uint8_t *data, size_t size);

// maxBytes = 0 → celý soubor. Prázdný vektor = nepodařilo se přečíst;
// volající (odhad kvality JPEG, detekce faststart) prázdný a nečitelný
// soubor stejně vyhodnotí shodně, takže rozlišovat je netřeba.
std::vector<uint8_t> readFile(const std::string &utf8Path, size_t maxBytes = 0);

}  // namespace PathIO
