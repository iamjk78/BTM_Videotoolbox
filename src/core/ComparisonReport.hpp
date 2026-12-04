#pragma once

#include "VideoMetadata.hpp"
#include "FrameComparator.hpp"
#include <cstdint>
#include <vector>
#include <string>

struct FrameComparisonData {
    int frameNumber = 0;
    FrameComparisonResult result;
};

struct ComparisonReport {
    VideoMetadata leftMetadata;
    VideoMetadata rightMetadata;

    std::vector<FrameComparisonData> frameComparisons;

    float averageSimilarity = 0.0f;
    float minSimilarity = 100.0f;
    float maxSimilarity = 0.0f;

    // Průměry jednotlivých metrik napříč vzorky.
    float avgSSIM = 0.0f;
    float avgHistogram = 0.0f;
    float avgPerceptualSimilarity = 0.0f;

    // Nejrozdílnější vzorek — index i reálný čas (ms), na který se po
    // porovnání automaticky přesune časová osa obou přehrávačů.
    int mostDifferentFrame = -1;
    int64_t mostDifferentFrameMs = -1;

    // JPEG náhled nejrozdílnějšího frame se zvýrazněnými (blikajícími)
    // rozdíly — zobrazuje se jen jeden náhled, ne pár vedle sebe.
    std::vector<uint8_t> leftThumbnailJpeg;

    // JPEG náhled bez zvýraznění (pro blikání — ukazuje se střídavě se zvýrazněným)
    std::vector<uint8_t> leftThumbnailJpegOriginal;

    // Celý frame pro zoom dialog (s blikajícími diff pixely)
    // Dvě verze: se ŠEDÝMI pixely (skrytý stav) a s ČERVENÝMI pixely (viditelný stav blikání)
    std::vector<uint8_t> leftFullFrameGray;     // Diff pixely šedě
    std::vector<uint8_t> leftFullFrameRed;      // Diff pixely červeně

    // Diff region (oblast s rozdíly) — informativní, již se nepoužívá pro crop
    int diffRegionX = 0, diffRegionY = 0;
    int diffRegionWidth = 0, diffRegionHeight = 0;
    bool hasDiffRegion = false;

    // Detekce velkých rozdílů: pokud je 5 po sobě jdoucích frameů s nízkou shodou
    bool hasSignificantDifference = false;

    // Videa mají znatelně jinou délku (nad toleranci) — porovnávaly se jen
    // v rámci délky kratšího z nich, delší video ale obsahuje navíc obsah,
    // který to druhé nemá. Ze své podstaty proto NEMOHOU být identická, i
    // kdyby byl překrývající se úsek pixel-by-pixel shodný.
    bool durationMismatch = false;
    int64_t durationDiffMs = 0;  // leftMetadata.durationMs - rightMetadata.durationMs

    // Videa mají jiné rozlišení — pixelové porovnání (SSIM, histogram, diff
    // region) mezi framy různé velikosti nedává smysl, natož aby šlo o
    // identická videa. Rozlišení bereme z metadat (konstantní přes celé
    // video), ne z jednotlivých framů.
    bool resolutionMismatch = false;

    // Uživatel porovnávání přerušil (progress callback vrátil false) — report
    // obsahuje jen částečná data a nesmí se prezentovat jako platný výsledek.
    bool cancelled = false;

    bool areIdentical() const {
        if (durationMismatch || resolutionMismatch) {
            return false;
        }
        // Pokud je detekován velký rozdíl, videa jsou VŽDY různá
        if (hasSignificantDifference) {
            return false;
        }
        // Jinak: práh pro identická videa: 96%. Lokální změny (text) řeší
        // hasSignificantDifference (nejhorší region); tento průměrný práh je
        // jen pojistka proti globálně odlišným videím.
        return averageSimilarity >= 96.0f;
    }
};
