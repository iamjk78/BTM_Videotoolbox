#pragma once

#include "FrameConverter.hpp"
#include <cstdint>

struct FrameComparisonResult {
    float ssimScore = 0.0f;       // 0-1, 1 = identické
    float histogramSimilarity = 0.0f;  // 0-1, 1 = identické
    int perceptualHashDistance = 0;    // Hamming distance dHash (0 = identické, max 64)
    float overallSimilarity = 0.0f;    // 0-100, vážený průměr

    // Shoda nejhoršího regionu (0-100). Frame se rozdělí do mřížky a bere se
    // nejméně podobný region — zachytí lokální změny (text), které se v celkovém
    // průměru „rozpustí". Nízká hodnota = někde se obsah výrazně změnil.
    float worstRegionSimilarity = 100.0f;

    bool resolutionMismatch = false;

    // Bounding box regionu s rozdíly — pro crop detail view
    int diffRegionX = 0, diffRegionY = 0;
    int diffRegionWidth = 0, diffRegionHeight = 0;
    bool hasDiffRegion = false;
};

// Porovnává dva RGBA framy pomocí SSIM, histogramu a perceptual hashe.
// Vstupy musí mít stejné rozměry (jinak resolutionMismatch = true).
class FrameComparator {
public:
    FrameComparator() = default;

    FrameComparisonResult compare(const FrameConverter::RgbaImage &a,
                                  const FrameConverter::RgbaImage &b);

    // Perceptual hash (dHash) — 64bit. Robustní na kompresi a mírné změny.
    static uint64_t computeDHash(const FrameConverter::RgbaImage &img);
    static int hammingDistance(uint64_t a, uint64_t b);

private:
    // SSIM na luma (grayscale) kanálu.
    static float computeSSIM(const FrameConverter::RgbaImage &a,
                             const FrameConverter::RgbaImage &b);

    // Rozdělí frame do mřížky GRID×GRID regionů, spočítá SSIM v každém regionu
    // a vrátí shodu NEJHORŠÍHO regionu (0-100). Detekuje lokální změny obsahu.
    static float computeWorstRegionSimilarity(const FrameConverter::RgbaImage &a,
                                              const FrameConverter::RgbaImage &b);

    // Histogram similarity (correlation) na 3 RGB kanálech, 64 binů/kanál.
    static float computeHistogramSimilarity(const FrameConverter::RgbaImage &a,
                                            const FrameConverter::RgbaImage &b);

    // Detekce bounding boxu regionu s rozdíly (pixelwise diff)
    static void computeDiffRegion(const FrameConverter::RgbaImage &a,
                                  const FrameConverter::RgbaImage &b,
                                  FrameComparisonResult &result);
};
