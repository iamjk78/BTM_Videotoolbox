#include "UpdateSignature.hpp"

#include <windows.h>
#include <bcrypt.h>

#include <cstring>
#include <vector>

namespace {

// Veřejný klíč podepisující aktualizace (ECDSA P-256, nezávislý na secretu —
// soukromá část žije jen v GitHub secretu UPDATE_SIGNING_KEY).
constexpr const char *kPublicKeyX = "a24e775366cff9b5ebb9998bdc5d4cc86cab937e51985eba58f2a5458bb1fb4c";
constexpr const char *kPublicKeyY = "934c4190584e5e38217c645a7c12c58b6066af2519535d2de9ade3c735366874";

bool decodeHex(const std::string &hex, std::vector<std::uint8_t> *out) {
    if (hex.size() % 2 != 0) return false;
    out->clear();
    for (size_t i = 0; i < hex.size(); i += 2) {
        auto nibble = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        const int hi = nibble(hex[i]), lo = nibble(hex[i + 1]);
        if (hi < 0 || lo < 0) return false;
        out->push_back(static_cast<std::uint8_t>(hi * 16 + lo));
    }
    return true;
}

bool decodeBase64(const std::string &text, std::vector<std::uint8_t> *out) {
    out->clear();
    std::uint32_t acc = 0;
    int bits = 0;
    for (char c : text) {
        int v;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '+') v = 62;
        else if (c == '/') v = 63;
        else if (c == '=' || c == '\n' || c == '\r' || c == ' ') continue;
        else return false;
        acc = (acc << 6) | static_cast<std::uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out->push_back(static_cast<std::uint8_t>((acc >> bits) & 0xFF));
        }
    }
    return !out->empty();
}

// DER SEQUENCE { INTEGER r, INTEGER s } → surové r||s (2×32 bajtů), jak ho chce CNG.
bool derToRaw(const std::vector<std::uint8_t> &der, std::uint8_t raw[64]) {
    size_t pos = 0;
    auto readLength = [&](size_t *len) {
        if (pos >= der.size()) return false;
        std::uint8_t b = der[pos++];
        if (b < 0x80) { *len = b; return true; }
        if (b != 0x81 || pos >= der.size()) return false;  // podpis P-256 má délky < 256
        *len = der[pos++];
        return true;
    };
    size_t seqLen;
    if (pos >= der.size() || der[pos++] != 0x30 || !readLength(&seqLen) || pos + seqLen != der.size()) return false;
    std::memset(raw, 0, 64);
    for (int part = 0; part < 2; ++part) {
        size_t intLen;
        if (pos >= der.size() || der[pos++] != 0x02 || !readLength(&intLen) || pos + intLen > der.size()) return false;
        const std::uint8_t *p = der.data() + pos;
        while (intLen > 0 && *p == 0) { ++p; --intLen; }  // vedoucí nuly (znaménkový bajt)
        if (intLen > 32) return false;
        std::memcpy(raw + part * 32 + (32 - intLen), p, intLen);
        pos += (p - (der.data() + pos)) + intLen;
    }
    return pos == der.size();
}

}  // namespace

namespace UpdateSignature {

bool verify(const Digest &digest, const std::string &signatureBase64, std::string *error) {
    return verifyWithKey(digest, signatureBase64, kPublicKeyX, kPublicKeyY, error);
}

bool verifyWithKey(const Digest &digest, const std::string &signatureBase64,
                   const std::string &publicKeyXHex, const std::string &publicKeyYHex,
                   std::string *error) {
    auto fail = [&](const char *message) {
        if (error) *error = message;
        return false;
    };

    std::vector<std::uint8_t> x, y, der;
    if (!decodeHex(publicKeyXHex, &x) || !decodeHex(publicKeyYHex, &y) || x.size() != 32 || y.size() != 32) {
        return fail("neplatný veřejný klíč");
    }
    std::uint8_t signature[64];
    if (!decodeBase64(signatureBase64, &der) || !derToRaw(der, signature)) {
        return fail("neplatný formát podpisu");
    }

    std::vector<std::uint8_t> blob(sizeof(BCRYPT_ECCKEY_BLOB) + 64);
    auto *header = reinterpret_cast<BCRYPT_ECCKEY_BLOB *>(blob.data());
    header->dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
    header->cbKey = 32;
    std::memcpy(blob.data() + sizeof(BCRYPT_ECCKEY_BLOB), x.data(), 32);
    std::memcpy(blob.data() + sizeof(BCRYPT_ECCKEY_BLOB) + 32, y.data(), 32);

    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) < 0) {
        return fail("ověření podpisu není v systému dostupné");
    }
    BCRYPT_KEY_HANDLE key = nullptr;
    const NTSTATUS imported = BCryptImportKeyPair(algorithm, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key,
                                                  blob.data(), static_cast<ULONG>(blob.size()), 0);
    bool valid = false;
    if (imported >= 0) {
        valid = BCryptVerifySignature(key, nullptr, const_cast<PUCHAR>(digest.data()),
                                      static_cast<ULONG>(digest.size()), signature, sizeof(signature), 0) >= 0;
        BCryptDestroyKey(key);
    }
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (imported < 0) return fail("veřejný klíč se nepodařilo načíst");
    return valid || fail("podpis nesouhlasí");
}

}  // namespace UpdateSignature
