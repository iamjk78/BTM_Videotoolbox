#pragma once

#include "ComparisonReport.hpp"
#include <string>
#include <functional>

// Porovná dvě videa: v mřížce po `sampleIntervalMs` (default 100 ms = 0.1 s)
// odebírá časově zarovnané framy z obou videí a porovná odpovídající páry.
// Videa se dekódují sekvenčně jen jednou (bez seeku na každý vzorek),
// takže husté vzorkování je rychlé a paměťově nenáročné.
class ComparisonEngine {
public:
    // Callback pro průběh (0-100 %). Vrací false pro zrušení.
    using ProgressCallback = std::function<bool(int percent, const std::string &status)>;

    explicit ComparisonEngine(int sampleIntervalMs = 100);

    ComparisonReport compare(const std::string &leftPath,
                             const std::string &rightPath,
                             ProgressCallback progress = nullptr);

private:
    int m_sampleIntervalMs;

    // Pojistka proti extrémně dlouhým videům — nad tento počet vzorků se
    // interval automaticky zvětší (aby porovnání netrvalo neúměrně dlouho).
    static constexpr int kMaxSamples = 3000;
};
