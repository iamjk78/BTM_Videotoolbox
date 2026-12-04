#pragma once

#include <cstdint>
#include <cstdio>   // snprintf
#include <cmath>    // std::floor, std::abs
#include <string>

struct VideoMetadata {
    std::string filePath;

    // Resolution
    int width = 0;
    int height = 0;

    // Timing
    int64_t durationMs = 0;  // milliseconds
    double fps = 0.0;
    int64_t nbFrames = 0;    // skutečný počet snímků z kontejneru, 0 = neuvedeno

    // Video codec
    std::string videoCodec;
    int videoBitRate = 0;  // bits per second
    std::string pixelFormat;  // RGB, YUV420P, etc.

    // Audio
    std::string audioCodec;
    int audioBitRate = 0;
    int audioSampleRate = 0;
    int audioChannels = 0;

    // Container
    std::string format;  // mp4, mkv, webm, etc.
    int64_t fileSizeBytes = 0;
    int64_t containerBitRate = 0;  // celý soubor (video+audio+režie kontejneru), bits per second

    // Profil/level kodeku — dané přehrávače (levné mediaplayery, Raspberry
    // Pi…) často odmítnou vyšší profil/level, i když je kodek (H.264/H.265)
    // sám o sobě podporovaný.
    std::string videoProfile;  // "High", "Main"… prázdné = nezjištěno
    int videoLevel = 0;        // raw hodnota (41 = level 4.1), 0 = nezjištěno

    // Skutečný nejdelší řetězec B-snímků za sebou — zjištěno rozborem
    // syrového bitstreamu (typ každého snímku), ne z hlavičky souboru
    // (ta bývá zavádějící — deklarovaný "reorder delay" u hierarchických/
    // pyramidových B-snímků zůstává nízký i při vysokém reálném počtu
    // B-snímků v řadě, appka proto tenhle údaj vůbec nezobrazuje).
    // Funguje jen pro H.264/H.265, jen s analyzeExtendedInfo (jeden extra
    // průchod souborem bez dekódování pixelů, viz
    // FFmpegWrapper::analyzeGopAndFrameRate()). -1 = nezjištěno/nepodporovaný kodek.
    int maxConsecutiveBFrames = -1;

    // GOP (interval klíčových snímků) a konstantní/proměnná snímková
    // frekvence — zjišťuje se jedním průchodem přes celý soubor (jen
    // demux, bez dekódování) při načtení, viz FFmpegWrapper::getMetadata().
    bool frameRateAnalyzed = false;
    double avgGopFrames = 0.0;      // průměrný počet snímků mezi klíčovými
    bool isVariableFrameRate = false;

    // "Faststart" — jestli je moov atom (metadata) na začátku souboru
    // (rychlé přehrání/streamování), nebo až za mdat (nutno stáhnout celý
    // soubor). Relevantní jen pro MP4/MOV kontejnery.
    bool fastStartApplicable = false;
    bool hasFastStart = false;

    // Barevný prostor/rozsah — špatná kombinace umí zkreslit barvy na
    // některých displejích.
    std::string colorSpace;  // "bt709", "bt601"… prázdné = nezjištěno
    std::string colorRange;  // "limited"/"full", prázdné = nezjištěno

    // Poměr stran zobrazeného obrazu (přepočtený přes pixel aspect ratio,
    // ne jen prosté width:height — u nesquare pixelů se může lišit).
    std::string displayAspectRatio;  // "16:9"… prázdné = nezjištěno

    // Rotační metadata (běžné u telefonních videí) — appka obraz needit
    // podle nich neotáčí, jen informuje.
    int rotationDegrees = 0;

    // Počet video/audio stop v souboru — appka vždy bere jen tu "nejlepší"
    // (viz FFmpegWrapper::openFile), víc než jedna stopa může sama o sobě
    // dělat problémy některým přehrávačům.
    int videoStreamCount = 0;
    int audioStreamCount = 0;

    // Volné metadata tagy vložené programem, který soubor vytvořil/
    // exportoval — čistě dobrovolné, žádný standard jejich vyplnění
    // nevynucuje. Prázdný řetězec = tag v souboru chybí; appka pak
    // příslušný řádek v UI vůbec nezobrazí (viz VideoExtraInfoPanel).
    std::string metaEncoder;       // "encoder" / QuickTime "software" — program, který soubor zapsal
    std::string metaCreationTime;  // "creation_time", ISO 8601
    std::string metaDeviceMake;    // "com.apple.quicktime.make" — výrobce zařízení (telefon apod.)
    std::string metaDeviceModel;   // "com.apple.quicktime.model"
    std::string metaAuthor;        // "artist"/"author"
    std::string metaCopyright;     // "copyright"
    std::string metaComment;       // "comment"

    // Derived helpers
    std::string resolutionString() const {
        if (width == 0 || height == 0) return "—";
        return std::to_string(width) + "×" + std::to_string(height);
    }

    // Bitrate v Mbit/s (1 desetinné místo), nebo "—" pokud není znám.
    std::string bitRateMbitString() const {
        if (videoBitRate <= 0) return "—";
        char buf[32];
        snprintf(buf, sizeof(buf), "%.1f Mbit/s", videoBitRate / 1'000'000.0);
        return std::string(buf);
    }

    std::string containerBitRateMbitString() const {
        if (containerBitRate <= 0) return "—";
        char buf[32];
        snprintf(buf, sizeof(buf), "%.1f Mbit/s", containerBitRate / 1'000'000.0);
        return std::string(buf);
    }

    std::string fileSizeString() const {
        if (fileSizeBytes <= 0) return "—";
        const double mb = fileSizeBytes / (1024.0 * 1024.0);
        char buf[32];
        if (mb >= 1024.0) {
            snprintf(buf, sizeof(buf), "%.2f GB", mb / 1024.0);
        } else {
            snprintf(buf, sizeof(buf), "%.1f MB", mb);
        }
        return std::string(buf);
    }

    // Má video zvukovou stopu?
    bool hasAudio() const { return !audioCodec.empty(); }

    // Počet frameů v celém videu — skutečný z kontejneru, jinak odhad z délky × fps
    int64_t frameCount() const {
        if (nbFrames > 0) return nbFrames;
        if (durationMs <= 0 || fps <= 0) return 0;
        return static_cast<int64_t>(durationMs * fps / 1000.0 + 0.5);
    }

    std::string profileLevelString() const {
        if (videoProfile.empty() && videoLevel <= 0) return "—";
        std::string result = videoProfile.empty() ? "—" : videoProfile;
        if (videoLevel > 0) {
            char buf[16];
            snprintf(buf, sizeof(buf), " %.1f", videoLevel / 10.0);
            result += buf;
        }
        return result;
    }

    std::string maxConsecutiveBFramesString() const {
        if (maxConsecutiveBFrames < 0) return "—";
        if (maxConsecutiveBFrames == 0) return "0 (žádné)";
        std::string result = std::to_string(maxConsecutiveBFrames);
        if (maxConsecutiveBFrames > 2) {
            result += " (doporučeno 2)";
        }
        return result;
    }

    std::string gopString() const {
        if (!frameRateAnalyzed || avgGopFrames <= 0) return "—";
        char buf[32];
        snprintf(buf, sizeof(buf), "~%.0f snímků", avgGopFrames);
        return std::string(buf);
    }

    std::string frameRateModeString() const {
        if (!frameRateAnalyzed) return "—";
        return isVariableFrameRate ? "proměnná (VFR)" : "konstantní (CFR)";
    }

    std::string fastStartString() const {
        if (!fastStartApplicable) return "—";
        return hasFastStart ? "ano" : "ne";
    }

    std::string colorInfoString() const {
        if (colorSpace.empty() && colorRange.empty()) return "—";
        std::string result = colorSpace.empty() ? "—" : colorSpace;
        if (!colorRange.empty()) {
            result += " (" + colorRange + ")";
        }
        return result;
    }

    std::string rotationString() const {
        if (rotationDegrees == 0) return "—";
        return std::to_string(rotationDegrees) + "°";
    }

    std::string audioChannelsString() const {
        if (!hasAudio() || audioChannels <= 0) return "—";
        switch (audioChannels) {
            case 1: return "1 (mono)";
            case 2: return "2 (stereo)";
            case 6: return "6 (5.1)";
            case 8: return "8 (7.1)";
            default: return std::to_string(audioChannels);
        }
    }

    // Texty doporučení pro odchylky od standardu
    std::string resolutionWarning() const {
        if (width == 1920 && height == 1080) return "";
        return " (default 1920 x 1080 px)";
    }

    std::string fpsWarning() const {
        // Zaokrouhlení na 2 des. místa pro porovnání
        double rounded = std::floor(fps * 100 + 0.5) / 100.0;
        if (std::abs(rounded - 30.0) < 0.01) return "";
        return " (má být 30 FPS)";
    }

    std::string codecWarning() const {
        if (videoCodec == "h264") return "";
        return " (má být H264)";
    }

    std::string bitrateWarning() const {
        if (videoBitRate <= 0 || videoBitRate <= 10'000'000) return "";
        return " (má být do 6 Mbit/s)";
    }

    std::string audioWarning() const {
        if (!hasAudio()) return "";
        return " (má být bez zvuku)";
    }

    // Standard spotu: přesně 10 s a 30 fps × 10 s = 300 snímků.
    static constexpr int64_t kExpectedDurationMs = 10000;
    static constexpr int64_t kExpectedFrames = 300;

    // Bez tolerance — durationMs je v celých milisekundách, takže odchylka
    // se pozná už při rozdílu 1 ms (a jeden snímek u počtu snímků).
    bool durationDeviates() const {
        return durationMs > 0 && durationMs != kExpectedDurationMs;
    }

    bool frameCountDeviates() const {
        const int64_t frames = frameCount();
        return frames > 0 && frames != kExpectedFrames;
    }

    std::string durationWarning() const {
        return durationDeviates() ? " (má být 10 sekund)" : "";
    }

    std::string frameCountWarning() const {
        if (!frameCountDeviates()) return "";
        const int64_t diff = frameCount() - kExpectedFrames;
        return " (má být " + std::to_string(kExpectedFrames) + " snímků, o " +
               std::to_string(std::abs(diff)) + (diff > 0 ? " víc)" : " méně)");
    }

    // Víc než jedna video/audio stopa může dělat problémy některým
    // přehrávačům — appka si vždy vybere jen tu "nejlepší".
    std::string streamCountWarning() const {
        if (videoStreamCount <= 1 && audioStreamCount <= 1) return "";
        return " (více stop v souboru)";
    }

    // "2023-06-15T14:32:10.000000Z" -> "2023-06-15 14:32" — bez závislosti
    // na knihovně pro práci s datem, jen jednoduchá úprava podřetězce.
    std::string creationTimeString() const {
        if (metaCreationTime.empty()) return "";
        const size_t tPos = metaCreationTime.find('T');
        if (tPos != std::string::npos && metaCreationTime.size() >= tPos + 6) {
            return metaCreationTime.substr(0, tPos) + " " + metaCreationTime.substr(tPos + 1, 5);
        }
        return metaCreationTime;
    }

    // Skutečná délka v sekundách bez zbytečných nul: celé číslo ("10 s"),
    // jinak jen potřebná desetinná místa až na tisíciny ("10.5 s", "10.04 s",
    // "10.016 s"). Jednotka je ms, takže nic nezaokrouhlujeme.
    std::string durationSecondsString() const {
        const int64_t seconds = durationMs / 1000;
        const int64_t millis = durationMs % 1000;
        char buf[40];
        if (millis == 0) {
            snprintf(buf, sizeof(buf), "%lld s", static_cast<long long>(seconds));
            return std::string(buf);
        }
        snprintf(buf, sizeof(buf), "%lld.%03lld", static_cast<long long>(seconds),
                 static_cast<long long>(millis));
        std::string result(buf);
        while (result.back() == '0') result.pop_back();
        return result + " s";
    }

    std::string durationString() const {
        int totalSeconds = durationMs / 1000;
        int hours = totalSeconds / 3600;
        int minutes = (totalSeconds % 3600) / 60;
        int seconds = totalSeconds % 60;

        char buf[32];
        if (hours > 0) {
            snprintf(buf, sizeof(buf), "%d:%02d:%02d", hours, minutes, seconds);
        } else {
            snprintf(buf, sizeof(buf), "%d:%02d", minutes, seconds);
        }
        return std::string(buf);
    }
};
