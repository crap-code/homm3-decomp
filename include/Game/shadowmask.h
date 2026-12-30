#ifndef HOMM3_SHADOWMASK_H
#define HOMM3_SHADOWMASK_H

#include <vector>

#include "fixed_ints.h"
#include "struct.h"

class CSprite;
class Bitmap16Bit;

// The shadows of a part of the screen, gathered before any of them darkens it:
// where two lie on each other it is no darker than under one.
//
//          ##                 the picture, laid down behind the feet:
//         ####     ::::       a pixel h above the ground falls at
//          ##  :::::              x + lean * h,  ground - height * h
//     _____##:::__________ ground
//
// height below 0 throws it to the front.
class TShadowMask {
public:
    // Forgets the last part. Nothing outside the area is kept.
    void Begin(const SLimitData& area);
    void Cast(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y, bool flipped,
              i32 ground, float lean, float height, float strength);
    // The shadow that is part of the picture, where it is.
    void Lay(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y, bool flipped,
             float strength);
    // A soft oval under something that stands.
    void Contact(float x, float y, float radiusX, float radiusY, float strength);
    // Blurs what there is by a pixel. The outermost pixels of the area stay.
    void Soften();
    // Takes over a part of another mask, given in the other's places, and moves
    // it by this much. Nothing may be there yet.
    void Paste(const TShadowMask& from, SLimitData part, i32 dx, i32 dy);
    // Darkens this part of the area in a bitmap, toward this color.
    void Blend(Bitmap16Bit* bitmap, u16 color, SLimitData part) const;

    // How dark a pixel of the area is.
    u8 At(i32 x, i32 y) const
    {
        return m_mask[static_cast<size_t>(y - m_area.iMinY) * m_width + x - m_area.iMinX];
    }

    // What Cast covers.
    static SLimitData Bounds(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y,
                             bool flipped, i32 ground, float lean, float height);

private:
    u8* Row(i32 y) { return &m_mask[static_cast<size_t>(y - m_area.iMinY) * m_width]; }

    SLimitData m_area;
    i32 m_width;
    bool m_empty;
    std::vector<u8> m_mask;  // keeps its room
};

#endif
