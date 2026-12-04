#pragma once

#include <string>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
}

// Detekce hardwarové akcelerace dekódování dostupné v tomto buildu FFmpegu
// a na tomto stroji. Preferuje platformně-nativní backend.
class HWAccelDetector {
public:
    // Všechny HW device typy, které dokáže FFmpeg na tomto stroji inicializovat.
    static std::vector<AVHWDeviceType> availableTypes();

    // Human-readable názvy dostupných akcelerátorů (pro UI/log).
    static std::vector<std::string> availableNames();

    // Nejlepší HW device typ pro daný kodek — musí ho podporovat jak kodek
    // (přes avcodec_get_hw_config), tak stroj. Vrací AV_HWDEVICE_TYPE_NONE,
    // pokud žádná akcelerace není použitelná → volající použije SW dekódování.
    static AVHWDeviceType bestTypeForCodec(const AVCodec *codec);

    // HW pixel formát, který kodek produkuje pro daný device typ
    // (potřebný v get_format callbacku). AV_PIX_FMT_NONE pokud nepodporováno.
    static AVPixelFormat hwPixelFormat(const AVCodec *codec, AVHWDeviceType type);

    static std::string typeName(AVHWDeviceType type);
};
