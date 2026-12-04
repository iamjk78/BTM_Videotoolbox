#include "HWAccelDetector.hpp"
#include <algorithm>

std::vector<AVHWDeviceType> HWAccelDetector::availableTypes() {
    std::vector<AVHWDeviceType> result;

    AVHWDeviceType type = AV_HWDEVICE_TYPE_NONE;
    while ((type = av_hwdevice_iterate_types(type)) != AV_HWDEVICE_TYPE_NONE) {
        // Zkusíme device skutečně vytvořit — jen enumerace typů nezaručuje,
        // že HW je na tomto stroji přítomen a funkční.
        AVBufferRef *deviceCtx = nullptr;
        if (av_hwdevice_ctx_create(&deviceCtx, type, nullptr, nullptr, 0) == 0) {
            result.push_back(type);
            av_buffer_unref(&deviceCtx);
        }
    }
    return result;
}

std::vector<std::string> HWAccelDetector::availableNames() {
    std::vector<std::string> names;
    for (auto type : availableTypes()) {
        names.push_back(typeName(type));
    }
    return names;
}

AVPixelFormat HWAccelDetector::hwPixelFormat(const AVCodec *codec, AVHWDeviceType type) {
    if (!codec) {
        return AV_PIX_FMT_NONE;
    }
    for (int i = 0;; ++i) {
        const AVCodecHWConfig *config = avcodec_get_hw_config(codec, i);
        if (!config) {
            break;
        }
        if ((config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) &&
            config->device_type == type) {
            return config->pix_fmt;
        }
    }
    return AV_PIX_FMT_NONE;
}

AVHWDeviceType HWAccelDetector::bestTypeForCodec(const AVCodec *codec) {
    if (!codec) {
        return AV_HWDEVICE_TYPE_NONE;
    }

    // Dostupnost HW se zjišťuje vytvořením device contextu každého typu (drahé) —
    // stačí jednou za běh appky, ne při každém otevření dekodéru.
    static const std::vector<AVHWDeviceType> available = availableTypes();
    if (available.empty()) {
        return AV_HWDEVICE_TYPE_NONE;
    }

    // Preferenční pořadí — platformně-nativní / nejrychlejší první.
    static const AVHWDeviceType preference[] = {
        AV_HWDEVICE_TYPE_VIDEOTOOLBOX,  // macOS
        AV_HWDEVICE_TYPE_CUDA,          // NVIDIA
        AV_HWDEVICE_TYPE_D3D11VA,       // Windows
        AV_HWDEVICE_TYPE_DXVA2,         // Windows (starší)
        AV_HWDEVICE_TYPE_QSV,           // Intel Quick Sync
        AV_HWDEVICE_TYPE_VAAPI,         // Linux
        AV_HWDEVICE_TYPE_VDPAU,         // Linux (starší)
    };

    for (AVHWDeviceType pref : preference) {
        bool isAvailable = std::find(available.begin(), available.end(), pref) != available.end();
        if (isAvailable && hwPixelFormat(codec, pref) != AV_PIX_FMT_NONE) {
            return pref;
        }
    }

    return AV_HWDEVICE_TYPE_NONE;
}

std::string HWAccelDetector::typeName(AVHWDeviceType type) {
    const char *name = av_hwdevice_get_type_name(type);
    return name ? name : "none";
}
