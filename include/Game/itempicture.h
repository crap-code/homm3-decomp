#ifndef HOMM3_ITEMPICTURE_H
#define HOMM3_ITEMPICTURE_H

#include "Platform/Utf8.h"
#include <vector>

#include "fixed_ints.h"

#include "Platform/PlatformTypes.h"

class Bitmap16Bit;
class CSprite;

// A picture of the game's own art in any smaller size, with its shadow and its
// transparent parts, and a soft gold light around its outline:
//
//       . : : .
//     . +-----+ .      the line goes around what is solid, not around the
//     : |#### | :      picture's box or its shadow
//     : | ####| :
//     . +-----+ .
//       . : : .
class TItemPicture {
public:
    TItemPicture() : m_width(0), m_height(0) {}
    // A frame as the windows draw it, or an object as the map does.
    static TItemPicture OfIcon(utf8::View sprite, i32 frame);
    static TItemPicture OfObject(const CSprite& sprite, i32 frame);
    static TItemPicture OfBitmap(utf8::View bitmap);

    i32 Width() const { return m_width; }
    i32 Height() const { return m_height; }
    bool IsEmpty() const { return !m_width || !m_height; }
    // Without what is empty at its sides.
    TItemPicture Cropped() const;
    // No larger than this, and in the same proportions. It never grows.
    TItemPicture Within(i32 width, i32 height) const;

    void Draw(Bitmap16Bit* to, i32 x, i32 y) const;
    // The light, without the picture, in this part of the bitmap. strength is of 256.
    void DrawGlow(Bitmap16Bit* to, i32 x, i32 y, const RECT& part, i32 strength = 256) const;
    // How far the light reaches.
    enum { GLOW = 7 };

private:
    // The color is that on black.
    struct TDot {
        u8 red;
        u8 green;
        u8 blue;
        u8 solid;
    };
    // From what was drawn on black and on white.
    static TItemPicture between(const Bitmap16Bit& black, const Bitmap16Bit& white);
    const TDot& at(i32 x, i32 y) const { return m_dots[y * m_width + x]; }
    void findGlow() const;

    i32 m_width;
    i32 m_height;
    std::vector<TDot> m_dots;
    // Of 32 parts, GLOW wider on each side. Found when it is first needed.
    mutable std::vector<u8> m_glow;
};

#endif
