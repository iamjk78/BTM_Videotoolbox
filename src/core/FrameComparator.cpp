#include "FrameComparator.hpp"
#include <cmath>
#include <algorithm>
#include <array>

namespace {

inline float lumaAt(const FrameConverter::RgbaImage &img, int x, int y) {
    const uint8_t *p = &img.pixels[(static_cast<size_t>(y) * img.width + x) * 4];
    // Rec. 601 luma
    return 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
}

// SSIM jednoho 8×8 bloku s počátkem (bx, by). Vrací hodnotu 0-1.
inline double ssimBlock(const FrameConverter::RgbaImage &a,
                        const FrameConverter::RgbaImage &b,
                        int bx, int by) {
    constexpr int B = 8;
    constexpr float C1 = 6.5025f;    // (0.01*255)^2
    constexpr float C2 = 58.5225f;   // (0.03*255)^2

    double sumA = 0, sumB = 0, sumAA = 0, sumBB = 0, sumAB = 0;
    const int n = B * B;

    for (int y = 0; y < B; ++y) {
        for (int x = 0; x < B; ++x) {
            float la = lumaAt(a, bx + x, by + y);
            float lb = lumaAt(b, bx + x, by + y);
            sumA += la;
            sumB += lb;
            sumAA += la * la;
            sumBB += lb * lb;
            sumAB += la * lb;
        }
    }

    double muA = sumA / n;
    double muB = sumB / n;
    double varA = sumAA / n - muA * muA;
    double varB = sumBB / n - muB * muB;
    double covAB = sumAB / n - muA * muB;

    return ((2 * muA * muB + C1) * (2 * covAB + C2)) /
           ((muA * muA + muB * muB + C1) * (varA + varB + C2));
}

}  // namespace

FrameComparisonResult FrameComparator::compare(const FrameConverter::RgbaImage &a,
                                                const FrameConverter::RgbaImage &b) {
    FrameComparisonResult result;

    if (!a.isValid() || !b.isValid()) {
        return result;
    }

    if (a.width != b.width || a.height != b.height) {
        result.resolutionMismatch = true;
        // I při jiném rozlišení dokážeme porovnat perceptual hash (scale-invariant).
        result.perceptualHashDistance = hammingDistance(computeDHash(a), computeDHash(b));
        float phashSim = 1.0f - (result.perceptualHashDistance / 64.0f);
        result.overallSimilarity = phashSim * 100.0f * 0.5f;  // penalizace za rozdílné rozlišení
        return result;
    }

    result.ssimScore = computeSSIM(a, b);
    result.histogramSimilarity = computeHistogramSimilarity(a, b);
    result.perceptualHashDistance = hammingDistance(computeDHash(a), computeDHash(b));

    float phashSim = 1.0f - (result.perceptualHashDistance / 64.0f);

    // Vážený průměr pro detekci rozdílů v OBSAHU (ne v kompresi):
    // 40 % SSIM, 20 % histogram, 40 % perceptual hash
    // (dHash ignoruje kvalitu komprese, detekuje jen změnu obsahu)
    result.overallSimilarity = (result.ssimScore * 0.4f +
                                result.histogramSimilarity * 0.2f +
                                phashSim * 0.4f) * 100.0f;

    // Regionální shoda: nejhorší region v mřížce. Zachytí lokální změny (text),
    // které se v celkovém průměru rozpustí.
    result.worstRegionSimilarity = computeWorstRegionSimilarity(a, b);

    // Detekce regionu s rozdíly pro crop detail view
    computeDiffRegion(a, b, result);

    return result;
}

float FrameComparator::computeSSIM(const FrameConverter::RgbaImage &a,
                                    const FrameConverter::RgbaImage &b) {
    // Block-based SSIM na 8×8 blocích, průměr přes všechny bloky.
    constexpr int B = 8;
    const int w = a.width;
    const int h = a.height;

    double ssimSum = 0.0;
    int blockCount = 0;

    for (int by = 0; by + B <= h; by += B) {
        for (int bx = 0; bx + B <= w; bx += B) {
            ssimSum += ssimBlock(a, b, bx, by);
            blockCount++;
        }
    }

    if (blockCount == 0) {
        return 0.0f;
    }
    return static_cast<float>(std::clamp(ssimSum / blockCount, 0.0, 1.0));
}

float FrameComparator::computeWorstRegionSimilarity(const FrameConverter::RgbaImage &a,
                                                    const FrameConverter::RgbaImage &b) {
    // Frame rozdělíme do GRID×GRID regionů. V každém regionu spočítáme průměrné
    // SSIM z 8×8 bloků a vezmeme nejhorší region. Lokální změna (text) tak
    // srazí jeden region, i když je zbytek obrazu identický.
    constexpr int B = 8;
    constexpr int GRID = 8;

    const int w = a.width;
    const int h = a.height;
    if (w < B || h < B) {
        return computeSSIM(a, b) * 100.0f;  // příliš malý obraz na mřížku
    }

    double worst = 1.0;

    for (int gy = 0; gy < GRID; ++gy) {
        // Hranice regionu, zarovnané na násobky B (aby bloky nevyčnívaly).
        int y0 = (gy * h / GRID) / B * B;
        int y1 = ((gy + 1) * h / GRID) / B * B;
        for (int gx = 0; gx < GRID; ++gx) {
            int x0 = (gx * w / GRID) / B * B;
            int x1 = ((gx + 1) * w / GRID) / B * B;

            double sum = 0.0;
            int count = 0;
            for (int by = y0; by + B <= y1; by += B) {
                for (int bx = x0; bx + B <= x1; bx += B) {
                    sum += ssimBlock(a, b, bx, by);
                    count++;
                }
            }
            if (count > 0) {
                double regionSsim = sum / count;
                worst = std::min(worst, regionSsim);
            }
        }
    }

    return static_cast<float>(std::clamp(worst, 0.0, 1.0)) * 100.0f;
}

float FrameComparator::computeHistogramSimilarity(const FrameConverter::RgbaImage &a,
                                                   const FrameConverter::RgbaImage &b) {
    // 64 binů na kanál (R, G, B), histogram intersection.
    constexpr int BINS = 64;
    constexpr int SHIFT = 2;  // 256 / 64 = 4 → >> 2

    std::array<int, BINS> histA_R{}, histA_G{}, histA_B{};
    std::array<int, BINS> histB_R{}, histB_G{}, histB_B{};

    const size_t pixelCountA = static_cast<size_t>(a.width) * a.height;
    const size_t pixelCountB = static_cast<size_t>(b.width) * b.height;

    for (size_t i = 0; i < pixelCountA; ++i) {
        const uint8_t *p = &a.pixels[i * 4];
        histA_R[p[0] >> SHIFT]++;
        histA_G[p[1] >> SHIFT]++;
        histA_B[p[2] >> SHIFT]++;
    }
    for (size_t i = 0; i < pixelCountB; ++i) {
        const uint8_t *p = &b.pixels[i * 4];
        histB_R[p[0] >> SHIFT]++;
        histB_G[p[1] >> SHIFT]++;
        histB_B[p[2] >> SHIFT]++;
    }

    auto intersection = [](const std::array<int, BINS> &ha, size_t na,
                           const std::array<int, BINS> &hb, size_t nb) -> double {
        if (na == 0 || nb == 0) return 0.0;
        double sum = 0.0;
        for (int i = 0; i < BINS; ++i) {
            double fa = static_cast<double>(ha[i]) / na;
            double fb = static_cast<double>(hb[i]) / nb;
            sum += std::min(fa, fb);
        }
        return sum;  // 0-1
    };

    double simR = intersection(histA_R, pixelCountA, histB_R, pixelCountB);
    double simG = intersection(histA_G, pixelCountA, histB_G, pixelCountB);
    double simB = intersection(histA_B, pixelCountA, histB_B, pixelCountB);

    return static_cast<float>((simR + simG + simB) / 3.0);
}

uint64_t FrameComparator::computeDHash(const FrameConverter::RgbaImage &img) {
    // dHash: downsample na 9×8 grayscale (nearest), porovnej sousední pixely horizontálně.
    constexpr int DW = 9;
    constexpr int DH = 8;

    if (!img.isValid()) return 0;

    float gray[DH][DW];
    for (int y = 0; y < DH; ++y) {
        int srcY = (y * img.height) / DH;
        for (int x = 0; x < DW; ++x) {
            int srcX = (x * img.width) / DW;
            gray[y][x] = lumaAt(img, srcX, srcY);
        }
    }

    uint64_t hash = 0;
    int bit = 0;
    for (int y = 0; y < DH; ++y) {
        for (int x = 0; x < DW - 1; ++x) {
            if (gray[y][x] < gray[y][x + 1]) {
                hash |= (uint64_t(1) << bit);
            }
            bit++;
        }
    }
    return hash;
}

int FrameComparator::hammingDistance(uint64_t a, uint64_t b) {
#ifdef _MSC_VER
    // MSVC — popcount64
    return static_cast<int>(__popcnt64(a ^ b));
#else
    // GCC/Clang
    return __builtin_popcountll(a ^ b);
#endif
}

void FrameComparator::computeDiffRegion(const FrameConverter::RgbaImage &a,
                                        const FrameConverter::RgbaImage &b,
                                        FrameComparisonResult &result) {
    // Detekce pixelů s rozdílem > threshold, výpočet bounding box
    if (!a.isValid() || !b.isValid() || a.width != b.width || a.height != b.height) {
        return;
    }

    constexpr int DIFF_THRESHOLD = 20;  // Rozdíl v RGB > 20 se považuje za rozdíl
    constexpr int DIFF_THRESHOLD_SQ = DIFF_THRESHOLD * DIFF_THRESHOLD;  // Vyhnout se sqrt
    constexpr int MARGIN = 10;          // Margin kolem diff regionu

    int minX = a.width, minY = a.height, maxX = -1, maxY = -1;
    bool foundDiff = false;

    for (int y = 0; y < a.height; ++y) {
        for (int x = 0; x < a.width; ++x) {
            const uint8_t *pA = &a.pixels[(static_cast<size_t>(y) * a.width + x) * 4];
            const uint8_t *pB = &b.pixels[(static_cast<size_t>(y) * b.width + x) * 4];

            // Euklidovská squared vzdálenost v RGB (ignorujeme alpha)
            // Vyhneme se sqrt pro výrazné zrychlení
            int dr = static_cast<int>(pA[0]) - static_cast<int>(pB[0]);
            int dg = static_cast<int>(pA[1]) - static_cast<int>(pB[1]);
            int db = static_cast<int>(pA[2]) - static_cast<int>(pB[2]);

            int distSq = dr * dr + dg * dg + db * db;

            if (distSq > DIFF_THRESHOLD_SQ) {
                foundDiff = true;
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        }
    }

    if (foundDiff) {
        // Aplikuj margin
        minX = std::max(0, minX - MARGIN);
        minY = std::max(0, minY - MARGIN);
        maxX = std::min(a.width - 1, maxX + MARGIN);
        maxY = std::min(a.height - 1, maxY + MARGIN);

        result.hasDiffRegion = true;
        result.diffRegionX = minX;
        result.diffRegionY = minY;
        result.diffRegionWidth = maxX - minX + 1;
        result.diffRegionHeight = maxY - minY + 1;
    }
}
