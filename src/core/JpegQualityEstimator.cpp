#include "JpegQualityEstimator.hpp"
#include "PathIO.hpp"
#include <vector>
#include <cstdint>
#include <cmath>
#include <algorithm>

namespace {

// Standardní IJG luminanční kvantizační tabulka pro kvalitu 50 (přirozené,
// řádkové pořadí) — reference, ke které se porovnávají tabulky ze souboru.
constexpr int kStdLuminanceTable[64] = {
    16, 11, 10, 16, 24, 40, 51, 61,
    12, 12, 14, 19, 26, 58, 60, 55,
    14, 13, 16, 24, 40, 57, 69, 56,
    14, 17, 22, 29, 51, 87, 80, 62,
    18, 22, 37, 56, 68, 109, 103, 77,
    24, 35, 55, 64, 81, 104, 113, 92,
    49, 64, 78, 87, 103, 121, 120, 101,
    72, 92, 95, 98, 112, 100, 103, 99,
};

// Zig-zag pozice → přirozený (řádkový) index — JPEG ukládá kvantizační
// tabulky v souboru v zig-zag pořadí, ne řádkově.
constexpr int kZigZagToNatural[64] = {
     0,  1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63,
};

}  // namespace

int JpegQualityEstimator::estimate(const std::string &filePath) {
    // Kvantizační tabulky (DQT) leží v hlavičce, ne v obrazových datech —
    // stačí načíst začátek souboru. Dřív se načítal celý (u velkého TIFF/PSD
    // klidně stovky MB do RAM jen proto, aby se vzápětí zjistilo, že to
    // vůbec není JPEG). Čte se přes PathIO, ne std::ifstream — ten by na
    // Windows u cesty s diakritikou tiše selhal (viz PathIO.hpp).
    constexpr size_t kMaxHeaderBytes = 1024 * 1024;

    const std::vector<uint8_t> data = PathIO::readFile(filePath, kMaxHeaderBytes);
    if (data.size() < 4 || data[0] != 0xFF || data[1] != 0xD8) {
        return -1;  // nečitelný soubor nebo chybí JPEG SOI marker
    }

    std::vector<int> luminanceTable;  // v zig-zag pořadí, jak je v souboru

    size_t pos = 2;
    while (pos + 4 <= data.size() && luminanceTable.empty()) {
        if (data[pos] != 0xFF) {
            ++pos;
            continue;
        }
        uint8_t marker = data[pos + 1];

        // Markery bez datového segmentu (SOI, RST0-7, výplňový 0x01).
        if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
            pos += 2;
            continue;
        }
        if (marker == 0xD9) {
            break;  // EOI
        }
        if (pos + 4 > data.size()) {
            break;
        }

        const int segLen = (data[pos + 2] << 8) | data[pos + 3];
        if (segLen < 2 || pos + 2 + static_cast<size_t>(segLen) > data.size()) {
            break;
        }

        if (marker == 0xDB) {  // DQT — může obsahovat víc tabulek za sebou
            size_t p = pos + 4;
            const size_t segEnd = pos + 2 + segLen;
            while (p < segEnd) {
                const uint8_t pqTq = data[p++];
                const int precision = pqTq >> 4;
                const int tableId = pqTq & 0x0F;

                std::vector<int> table;
                table.reserve(64);
                for (int i = 0; i < 64 && p < segEnd; ++i) {
                    if (precision == 0) {
                        table.push_back(data[p++]);
                    } else {
                        if (p + 1 >= segEnd) break;
                        table.push_back((data[p] << 8) | data[p + 1]);
                        p += 2;
                    }
                }

                // Luminanční tabulka má konvenčně ID 0 — bereme první takovou.
                if (tableId == 0 && table.size() == 64) {
                    luminanceTable = std::move(table);
                }
            }
        }

        if (marker == 0xDA) {
            break;  // SOS — dál už následují obrazová data
        }
        pos += 2 + segLen;
    }

    if (luminanceTable.size() != 64) {
        return -1;
    }

    // Průměrný poměr mezi tabulkou ze souboru a standardní tabulkou pro
    // kvalitu 50 — ze standardního IJG vzorce pro škálování tabulky podle
    // kvality lze tenhle poměr obrátit zpátky na odhad kvality.
    double sumRatio = 0.0;
    int count = 0;
    for (int z = 0; z < 64; ++z) {
        const int natural = kZigZagToNatural[z];
        const int base = kStdLuminanceTable[natural];
        if (base > 0 && luminanceTable[z] > 0) {
            sumRatio += static_cast<double>(luminanceTable[z]) / base;
            ++count;
        }
    }
    if (count == 0) {
        return -1;
    }

    const double scale = (sumRatio / count) * 100.0;
    const double quality = (scale <= 100.0) ? (200.0 - scale) / 2.0 : 5000.0 / scale;

    return std::clamp(static_cast<int>(std::lround(quality)), 1, 100);
}
