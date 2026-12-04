#pragma once

#include <QImage>
#include <QString>

// Délka obrázku použitého jako pozadí nebo spot ve scénáři.
constexpr qint64 kImageDurationMs = 10'000;

// Nejkratší povolený soubor v poolu a scénáři (10 s; s drobnou tolerancí na
// zaokrouhlení délky videa, např. 9,97 s u "desetisekundového" souboru).
constexpr qint64 kMinDurationMs = 9'900;

// Náhled souboru se vejde do čtverce této velikosti (zachovaný poměr stran —
// na šířku 192×108, na výšku 108×192).
constexpr int kProbeThumbBox = 192;

// Údaje o videu nebo obrázku potřebné pro pool médií a scénář.
struct MediaInfo {
    QString summary;  // dva řádky: název, "rozlišení, délka"
    QImage thumbnail;
    int width = 0;
    int height = 0;
    qint64 durationMs = 0;  // u obrázku kImageDurationMs
    bool isVideo = false;
};

// Délka v sekundách: celé číslo bez desetin, jinak jedno desetinné místo
// s čárkou ("80", "80,1").
QString formatSeconds(qint64 ms);

// Přečte rozlišení, délku a náhled souboru (video dekóduje softwarově, první
// snímek). Bezpečné volat i mimo GUI vlákno. Neprázdný `error` = nepodařilo se.
MediaInfo probeMedia(const QString &path, QString &error);
