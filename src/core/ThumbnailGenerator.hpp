#pragma once

#include "FrameConverter.hpp"
#include <cstdint>
#include <vector>

// Generuje JPEG thumbnaily z dekódovaných frameů přes mjpeg encoder + swscale.
class ThumbnailGenerator {
public:
    // Zakóduje RGBA obraz do JPEG bufferu v paměti (pro zobrazení v GUI).
    static std::vector<uint8_t> encodeJpeg(const FrameConverter::RgbaImage &img,
                                           int quality = 85);
};
