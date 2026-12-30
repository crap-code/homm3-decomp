#ifndef HOMM3_LITGROUND_H
#define HOMM3_LITGROUND_H

#include <vector>

#include "fixed_ints.h"
#include "shadowmask.h"

class CSprite;

// Where the light of fires falls on the map, in pixels of the map. A pool of
// light lies on the ground. What stands in it keeps its own colors, and a hero
// throws a shadow away from the fire:
//
//        o            o  |        a thin warm rim on the side of the fire
//       /#\   *      /#\ |  *
//     --------+--  ::---------    :: the shadow
//        light        light
//
// It works with rectangles: a square of the map that nothing stands in is one,
// and any other is as many as the outlines of the pictures need.
class TLitGround {
public:
    enum EPart {
        PART_GROUND,
        PART_OBJECT,
        PART_FIGURE,    // a hero, a boat or a creature
        PART_SOURCE,    // what the light comes from
        PARTS
    };
    struct TPiece {
        i32 left, top, right, bottom;
        u8 part;
    };
    // Of a figure's shadow or rim, 0 to 255.
    struct TShade {
        i32 left, right, y;
        u8 level;
    };

    // The squares from this pixel on. Forgets what there was.
    void Begin(i32 left, i32 top, i32 columns, i32 rows);
    // A pool of light reaches these places. All of them before anything stands.
    void Reach(float left, float top, float right, float bottom);
    // What is nearer to the front comes later.
    void Stand(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y, bool flipped,
               EPart part);
    // After all that stands. The way from the fire to the feet has a length of
    // 1; the shadow ends up in shades, and the rim in rims.
    void Cast(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y, bool flipped,
              float awayX, float awayY, std::vector<TShade>& shades, std::vector<TShade>& rims) const;
    // The shadow of the sun that the figure has in the picture, on the ground.
    void Sun(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y, bool flipped,
             float lean, float height, float strength, std::vector<TShade>& shades) const;
    void Finish();

    // The pieces of a square, or NULL if it is all ground.
    const TPiece* Pieces(i32 column, i32 row, i32& count) const;

private:
    u8 At(i32 x, i32 y) const;
    // Goes through the ground in the area. level tells how dark a pixel is, of 255.
    template <class TLevel>
    void Shade(const SLimitData& area, TLevel level, std::vector<TShade>& shades) const;

    i32 m_left, m_top;
    i32 m_columns, m_rows;
    std::vector<u8> m_parts;        // a pixel each
    std::vector<u8> m_reached;      // a square each
    std::vector<i32> m_first;       // the first piece of each square, and the end
    std::vector<TPiece> m_pieces;
};

#endif
