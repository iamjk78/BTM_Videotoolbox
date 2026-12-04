#include "PathIO.hpp"

extern "C" {
#include <libavformat/avio.h>
}

#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <cstdio>
#include <filesystem>

#if defined(_WIN32)
// NOMINMAX — jinak <windows.h> zavede makra min/max, která rozbijí
// std::min()/std::max() volání níž (MSVC: "error C2589: '(': illegal
// token on right side of '::'", protože se `min`/`max` nahradí makrem
// ještě před tím, než se dostanou k šabloně std::).
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace PathIO {
namespace {

constexpr size_t kReadChunkBytes = 64 * 1024;

}  // namespace

std::string makeTempFilePath(const std::string &prefix, const std::string &suffix) {
    static std::atomic<uint64_t> counter{0};
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    const uint64_t id = (static_cast<uint64_t>(now) << 8) ^ counter.fetch_add(1);
    std::error_code ec;
    std::filesystem::path dir = std::filesystem::temp_directory_path(ec);
    if (ec) dir = ".";
    dir /= prefix + std::to_string(id) + suffix;
    const std::u8string u8 = dir.u8string();
    return std::string(reinterpret_cast<const char *>(u8.data()), u8.size());
}

bool removeFile(const std::string &utf8Path) {
#if defined(_WIN32)
    // Převod na UTF-16 — úzké _remove()/std::remove() by cestu vzalo
    // v ANSI kódové stránce a soubor s diakritikou nenašlo.
    const int wideLen = MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, nullptr, 0);
    if (wideLen <= 0) {
        return false;
    }
    std::wstring widePath(static_cast<size_t>(wideLen), L'\0');
    if (MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, widePath.data(), wideLen) <= 0) {
        return false;
    }
    return _wremove(widePath.c_str()) == 0;
#else
    return std::remove(utf8Path.c_str()) == 0;
#endif
}

namespace {

#if defined(_WIN32)
// Prázdný wstring = konverze selhala (volající to pozná podle .empty()
// jen když vstup nebyl prázdný — cesty appka nikdy prázdné nepředává).
std::wstring toWide(const std::string &utf8Path) {
    const int wideLen = MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, nullptr, 0);
    if (wideLen <= 0) return {};
    std::wstring wide(static_cast<size_t>(wideLen), L'\0');
    if (MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, wide.data(), wideLen) <= 0) return {};
    return wide;
}
#endif

// Atomické přejmenování s nahrazením existujícího cíle.
bool renameReplace(const std::string &fromUtf8Path, const std::string &toUtf8Path) {
#if defined(_WIN32)
    const std::wstring from = toWide(fromUtf8Path);
    const std::wstring to = toWide(toUtf8Path);
    if (from.empty() || to.empty()) return false;
    return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return std::rename(fromUtf8Path.c_str(), toUtf8Path.c_str()) == 0;
#endif
}

}  // namespace

bool moveFile(const std::string &fromUtf8Path, const std::string &toUtf8Path) {
    if (renameReplace(fromUtf8Path, toUtf8Path)) return true;
    // rename přes hranici disku/oddílu selhává (EXDEV) — záložně zkopírovat
    // po blocích a zdroj smazat. Stejný avio mechanismus jako readFile/
    // writeFile výš, ať to funguje shodně na Windows i jinde.
    const std::vector<uint8_t> data = readFile(fromUtf8Path);
    // Částečné čtení (chyba uprostřed souboru) nesmí nahradit cíl neúplnými daty
    // a smazat zdroj.
    const int64_t expectedSize = fileSize(fromUtf8Path);
    if (expectedSize < 0 || data.size() != static_cast<size_t>(expectedSize)) return false;
    if (!writeFile(toUtf8Path, data.data(), data.size())) return false;
    removeFile(fromUtf8Path);
    return true;
}

int64_t fileSize(const std::string &utf8Path) {
    AVIOContext *ctx = nullptr;
    if (avio_open(&ctx, utf8Path.c_str(), AVIO_FLAG_READ) < 0) {
        return -1;
    }
    const int64_t size = avio_size(ctx);
    avio_closep(&ctx);
    return size < 0 ? -1 : size;
}

bool writeFile(const std::string &utf8Path, const uint8_t *data, size_t size) {
    if (!data && size > 0) {
        return false;
    }

    // Zápis do sousedního dočasného souboru + atomická výměna — při chybě
    // uprostřed (plný disk, výpadek sdílené složky) zůstane původní cíl nedotčený.
    const std::string tmpPath = utf8Path + "." +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp";

    AVIOContext *ctx = nullptr;
    if (avio_open(&ctx, tmpPath.c_str(), AVIO_FLAG_WRITE) < 0) {
        return false;
    }

    // avio_write() bere délku jako int — u větších dat se zapisuje po částech.
    size_t written = 0;
    while (written < size) {
        const int chunk = static_cast<int>(std::min<size_t>(size - written, INT_MAX));
        avio_write(ctx, data + written, chunk);
        written += static_cast<size_t>(chunk);
    }

    // avio_write() sám chybu nevrací — projeví se v ctx->error, případně až
    // při zavření (doteče se zbytek bufferu), proto se hlídá obojí.
    const int writeError = ctx->error;
    const int closeRet = avio_closep(&ctx);
    if (writeError < 0 || closeRet < 0 || !renameReplace(tmpPath, utf8Path)) {
        removeFile(tmpPath);
        return false;
    }
    return true;
}

std::vector<uint8_t> readFile(const std::string &utf8Path, size_t maxBytes) {
    std::vector<uint8_t> out;

    AVIOContext *ctx = nullptr;
    if (avio_open(&ctx, utf8Path.c_str(), AVIO_FLAG_READ) < 0) {
        return out;
    }

    // limit == 0 → čte se do konce souboru. Když je velikost známá, použije
    // se jako strop i pro rezervaci (žádné opakované realokace).
    size_t limit = maxBytes;
    const int64_t fileSize = avio_size(ctx);
    if (fileSize > 0) {
        const size_t total = static_cast<size_t>(fileSize);
        limit = (maxBytes == 0) ? total : std::min(maxBytes, total);
        out.reserve(limit);
    }

    uint8_t buffer[kReadChunkBytes];
    while (limit == 0 || out.size() < limit) {
        const size_t want = (limit == 0)
            ? kReadChunkBytes
            : std::min(kReadChunkBytes, limit - out.size());
        const int got = avio_read(ctx, buffer, static_cast<int>(want));
        if (got <= 0) {
            break;  // konec souboru nebo chyba čtení
        }
        out.insert(out.end(), buffer, buffer + got);
    }

    avio_closep(&ctx);
    return out;
}

}  // namespace PathIO
