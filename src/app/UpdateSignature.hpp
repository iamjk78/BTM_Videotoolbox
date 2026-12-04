#pragma once

#include <array>
#include <cstdint>
#include <string>

// Ověření podpisu instalátoru aktualizace (jen Windows — updater běží jen tam).
// CI podepíše SHA-256 instalátoru soukromým klíčem ECDSA P-256 (secret
// UPDATE_SIGNING_KEY); appka ověří podpis zapečeným veřejným klíčem. Sama
// kontrolní suma ze sdílené složky by nechránila před záměrnou výměnou —
// kdo smí do složky zapisovat, nahraje instalátor i k němu sedící součet.
namespace UpdateSignature {

using Digest = std::array<std::uint8_t, 32>;

// `signatureBase64` je DER podpis (výstup `openssl dgst -sha256 -sign`) v base64.
bool verify(const Digest &digest, const std::string &signatureBase64, std::string *error);

// Totéž s explicitním veřejným klíčem (souřadnice X, Y jako 64 hex znaků) — pro
// samotest v CI; appka sama používá jen verify().
bool verifyWithKey(const Digest &digest, const std::string &signatureBase64,
                   const std::string &publicKeyXHex, const std::string &publicKeyYHex,
                   std::string *error);

}  // namespace UpdateSignature
