#pragma once

#include "FrameConverter.hpp"
#include <cstdint>
#include <string>

// Otočení obrázku před zmenšením (doleva = proti směru hodinových ručiček).
enum class ImageRotation { None = 0, Left = 1, Right = 2, Rotate180 = 3 };

// Nastavení zmenšení obrázku — stejný postup jako referenční skript
// JPG_picture_size_reduce.py (BTM_VideoRobot), výstup vždy JPEG; navíc
// volitelné otočení zdroje (skript samotný žádné nemá). targetWidth/
// targetHeight je "box", do kterého se obrázek promítne orientační větví
// (viz encode()) — už PO otočení —, ne obecné škálování na přesné rozměry.
struct ImageResizeSettings {
    int targetWidth = 351;
    int targetHeight = 200;
    ImageRotation rotation = ImageRotation::None;
};

// Zmenší statický obrázek (RGBA) na velikost odvozenou od orientace
// zdroje a uloží jako JPEG — stejný algoritmus jako
// JPG_picture_size_reduce.py: NE obecné "vejde se do boxu" (min ze dvou
// škál), ale explicitní větev podle poměru stran (viz encode()), beze
// změny orientace (kromě volitelného otočení, které se dělá předem).
class ImageResizeEncoder {
public:
    // Prázdný string = úspěch, jinak popis chyby. Při chybě je již
    // vytvořený (torzo) výstupní soubor smazán.
    static std::string encode(const FrameConverter::RgbaImage &sourceImage,
                              const ImageResizeSettings &settings,
                              const std::string &outputPath);

    // Vypočítá cílové rozměry stejným vzorcem jako encode() (z rozměrů zdroje
    // PŘED otočením — settings.rotation se zohlední uvnitř) — sdílené
    // mezi core (skutečné škálování) a app vrstvou (živý náhled/upscale
    // varování), ať obě strany počítají to samé.
    static void computeTargetSize(int sourceWidth, int sourceHeight,
                                  const ImageResizeSettings &settings,
                                  int &outWidth, int &outHeight);

    // Ověří vytvořený soubor (platný JPEG, přesně očekávané rozměry —
    // žádná tolerance).
    static std::string verify(const std::string &path, int expectedWidth, int expectedHeight);
};
