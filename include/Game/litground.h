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

    struct TBody {
        const CSprite* sprite;
        i32 sequence, frame;
        i32 x, y;
        bool flipped;
        EPart part;
    };

    // These squares of a level of the map.
    void Begin(i32 firstColumn, i32 firstRow, i32 columns, i32 rows, i32 z);
    // A pool of light reaches these places.
    void Reach(float left, float top, float right, float bottom);
    // Cast will be asked for this body.
    void WillCast(const TBody& body);
    // All that stands there, from the back to the front. A square keeps its
    // pieces for as long as the same pictures stand in it, also when the map
    // scrolls away and comes back:
    //
    //     what is in it ---> a number ---> the same as before? its pieces
    //                                 \-> another: draws its outlines anew
    void Build(const std::vector<TBody>& bodies);
    // After Build. The way from the fire to the feet has a length of
    // 1; the shadow ends up in shades, and the rim in rims.
    void Cast(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y, bool flipped,
              float awayX, float awayY, std::vector<TShade>& shades, std::vector<TShade>& rims) const;
    // The shadow of the sun that the figure has in the picture, on the ground.
    void Sun(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y, bool flipped,
             float lean, float height, float strength, std::vector<TShade>& shades) const;

    // The pieces of a square, or NULL if it is all ground.
    const TPiece* Pieces(i32 column, i32 row, i32& count) const;

private:
    u8 At(i32 x, i32 y) const;
    // Goes through the ground in the area. level tells how dark a pixel is, of 255.
    template <class TLevel>
    void Shade(const SLimitData& area, TLevel level, std::vector<TShade>& shades) const;

    struct TSquare {
        TSquare() : column(0), row(0), z(-1), key(0) {}
        i32 column, row, z;     // z is -1 for an unused one
        u64 key;
        std::vector<TPiece> pieces;
    };
    enum { NEEDS_PIECES = 1, NEEDS_PIXELS = 2 };

    TSquare& Kept(i32 column, i32 row);
    void Need(i32 left, i32 top, i32 right, i32 bottom, u8 what);
    void Stand(const TBody& body, i32 row);
    void Cut(TSquare& square, i32 column, i32 row) const;

    i32 m_left, m_top;              // pixels
    i32 m_columns, m_rows, m_z;
    std::vector<u8> m_parts;        // a pixel each; right only where m_drawn is set
    std::vector<u8> m_needs;        // a square each
    std::vector<u8> m_drawn;
    std::vector<u64> m_keys;
    std::vector<i32> m_first;       // the first piece of each square, and the end
    std::vector<TPiece> m_pieces;
};

#endif
