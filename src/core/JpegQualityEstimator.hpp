#pragma once

#include <string>

// Odhadne JPEG kompresní kvalitu (0-100, stejná stupnice jako libjpeg/
// Photoshop) ze vestavěných kvantizačních tabulek souboru — bez závislosti
// na libjpeg, jen ruční čtení DQT segmentu JPEG hlavičky.
namespace JpegQualityEstimator {

// Vrátí odhad kvality 1-100, nebo -1, pokud soubor není JPEG nebo se
// kvantizační tabulku nepodařilo najít/přečíst.
int estimate(const std::string &filePath);

}  // namespace JpegQualityEstimator
