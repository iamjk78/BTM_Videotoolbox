// Samotest ověření podpisu aktualizací (Windows, spouští ho CI):
//   update_signature_test <soubor> <podpis.sig>                 — se zapečeným klíčem
//   update_signature_test <soubor> <podpis.sig> <X hex> <Y hex> — s daným klíčem
// Návratový kód 0 = podpis platí.
#include "UpdateSignature.hpp"

#include <windows.h>
#include <bcrypt.h>

#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {
bool sha256OfFile(const char *path, UpdateSignature::Digest *digest) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return false;
    bool ok = BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    std::vector<char> buf(1 << 20);
    while (ok && file) {
        file.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const auto n = file.gcount();
        if (n > 0) ok = BCryptHashData(hash, reinterpret_cast<PUCHAR>(buf.data()), static_cast<ULONG>(n), 0) >= 0;
    }
    ok = ok && BCryptFinishHash(hash, digest->data(), static_cast<ULONG>(digest->size()), 0) >= 0;
    if (hash) BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}
}  // namespace

int main(int argc, char **argv) {
    if (argc != 3 && argc != 5) {
        std::cerr << "usage: update_signature_test <file> <sig> [<X hex> <Y hex>]\n";
        return 2;
    }
    UpdateSignature::Digest digest;
    if (!sha256OfFile(argv[1], &digest)) {
        std::cerr << "cannot hash " << argv[1] << "\n";
        return 2;
    }
    std::ifstream sigFile(argv[2], std::ios::binary);
    const std::string signature((std::istreambuf_iterator<char>(sigFile)), std::istreambuf_iterator<char>());
    std::string error;
    const bool ok = argc == 5 ? UpdateSignature::verifyWithKey(digest, signature, argv[3], argv[4], &error)
                              : UpdateSignature::verify(digest, signature, &error);
    std::cout << (ok ? "signature OK" : "signature INVALID: " + error) << "\n";
    return ok ? 0 : 1;
}
