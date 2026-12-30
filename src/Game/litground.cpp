#include "litground.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include <algorithm>

#include "advmgr.h"
#include "csprite.h"

namespace {

const i32 SIZE = ADV_TILE_SIZE;
// How far a shadow reaches to the side for each pixel of height.
const float SHADOW_REACH = 0.7f;
const i32 SHADE_STEPS = 16;

i32 squareOf(float pixel, i32 from)
{
    return static_cast<i32>(floorf((pixel - static_cast<float>(from)) / static_cast<float>(SIZE)));
}

// The solid pixels of a line of a picture, in places of the map.
i32 solidSpans(const CSpriteFrame& picture, i32 row, i32 left, bool flipped,
               CSpriteFrame::TSpan (&spans)[64])
{
    const i32 width = picture.GetCroppedWidth();
    const i32 count = picture.GetSpans(row, spans, 64);
    for (i32 i = 0; i < count; ++i) {
        const CSpriteFrame::TSpan span = spans[i];
        spans[i].first = left + (flipped ? width - span.end : span.first);
        spans[i].end = left + (flipped ? width - span.first : span.end);
    }
    return count;
}

i32 leftOf(const CSprite& sprite, const CSpriteFrame& picture, i32 x, bool flipped)
{
    return flipped ? x + sprite.GetWidth() - picture.GetCroppedX() - picture.GetCroppedWidth()
                   : x + picture.GetCroppedX();
}

}

void TLitGround::Begin(i32 firstColumn, i32 firstRow, i32 columns, i32 rows, i32 z)
{
    m_left = firstColumn * SIZE;
    m_top = firstRow * SIZE;
    m_columns = std::max(0, columns);
    m_rows = std::max(0, rows);
    m_z = z;
    const size_t squares = static_cast<size_t>(m_columns) * m_rows;
    m_parts.resize(squares * SIZE * SIZE);
    m_needs.assign(squares, 0);
    m_drawn.assign(squares, 0);
    m_keys.assign(squares, 1);
    m_first.clear();
    m_pieces.clear();
}

void TLitGround::Need(i32 left, i32 top, i32 right, i32 bottom, u8 what)
{
    const i32 lastRow = std::min(m_rows - 1, squareOf(static_cast<float>(bottom), m_top));
    const i32 lastColumn = std::min(m_columns - 1, squareOf(static_cast<float>(right), m_left));
    for (i32 row = std::max(0, squareOf(static_cast<float>(top), m_top)); row <= lastRow; ++row)
        for (i32 column = std::max(0, squareOf(static_cast<float>(left), m_left)); column <= lastColumn; ++column)
            m_needs[row * m_columns + column] |= what;
}

void TLitGround::Reach(float left, float top, float right, float bottom)
{
    Need(static_cast<i32>(floorf(left)), static_cast<i32>(floorf(top)), static_cast<i32>(floorf(right)),
         static_cast<i32>(floorf(bottom)), NEEDS_PIECES);
}

void TLitGround::WillCast(const TBody& body)
{
    // Its shadow falls to any side.
    const i32 aside = static_cast<i32>(static_cast<float>(body.sprite->GetHeight()) * SHADOW_REACH) + 4;
    Need(body.x - aside, body.y - 4, body.x + body.sprite->GetWidth() + aside,
         body.y + body.sprite->GetHeight() + body.sprite->GetHeight() / 2, NEEDS_PIXELS);
}

void TLitGround::Build(const std::vector<TBody>& bodies)
{
    if (m_needs.empty()) {
        m_first.assign(1, 0);
        return;
    }
    struct TPlace {
        i32 firstColumn, lastColumn, firstRow, lastRow;
    };
    static std::vector<TPlace> places;
    places.clear();
    for (const TBody& body : bodies) {
        const CSpriteFrame& picture = *const_cast<CSprite*>(body.sprite)->GetFrame(body.sequence, body.frame);
        const i32 left = leftOf(*body.sprite, picture, body.x, body.flipped);
        const i32 top = body.y + picture.GetCroppedY();
        const TPlace place = {
            std::max(0, squareOf(static_cast<float>(left), m_left)),
            std::min(m_columns - 1, squareOf(static_cast<float>(left + picture.GetCroppedWidth() - 1), m_left)),
            std::max(0, squareOf(static_cast<float>(top), m_top)),
            std::min(m_rows - 1, squareOf(static_cast<float>(top + picture.GetCroppedHeight() - 1), m_top))
        };
        places.push_back(place);
        u64 key = 1469598103934665603ULL;
        const u64 parts[] = { static_cast<u64>(reinterpret_cast<uintptr_t>(&picture)),
                              static_cast<u64>(static_cast<u32>(body.x)), static_cast<u64>(static_cast<u32>(body.y)),
                              static_cast<u64>(body.part * 2 + body.flipped) };
        for (u64 part : parts)
            key = (key ^ part) * 1099511628211ULL;
        for (i32 row = place.firstRow; row <= place.lastRow; ++row)
            for (i32 column = place.firstColumn; column <= place.lastColumn; ++column) {
                u64& all = m_keys[row * m_columns + column];
                all = (all ^ key) * 1099511628211ULL;
            }
    }
    for (i32 row = 0; row < m_rows; ++row) {
        for (i32 column = 0; column < m_columns; ++column) {
            const i32 at = row * m_columns + column;
            if (!m_needs[at])
                continue;
            bool draws = (m_needs[at] & NEEDS_PIXELS) != 0;
            if (m_needs[at] & NEEDS_PIECES) {
                const TSquare& kept = Kept(column, row);
                draws |= kept.z != m_z || kept.key != m_keys[at] || kept.column != m_left / SIZE + column
                    || kept.row != m_top / SIZE + row;
            }
            if (!draws)
                continue;
            m_drawn[at] = 1;
            for (i32 y = 0; y < SIZE; ++y)
                memset(&m_parts[static_cast<size_t>(row * SIZE + y) * m_columns * SIZE + column * SIZE],
                       PART_GROUND, SIZE);
        }
    }
    for (size_t i = 0; i < bodies.size(); ++i) {
        for (i32 row = places[i].firstRow; row <= places[i].lastRow; ++row) {
            const u8* const drawn = &m_drawn[static_cast<size_t>(row) * m_columns];
            for (i32 column = places[i].firstColumn; column <= places[i].lastColumn; ++column) {
                if (!drawn[column])
                    continue;
                Stand(bodies[i], row);
                break;
            }
        }
    }
    for (i32 row = 0; row < m_rows; ++row) {
        for (i32 column = 0; column < m_columns; ++column) {
            const i32 at = row * m_columns + column;
            m_first.push_back(static_cast<i32>(m_pieces.size()));
            if (!(m_needs[at] & NEEDS_PIECES))
                continue;
            TSquare& square = Kept(column, row);
            if (m_drawn[at]) {
                square.column = m_left / SIZE + column;
                square.row = m_top / SIZE + row;
                square.z = m_z;
                square.key = m_keys[at];
                Cut(square, column, row);
            }
            m_pieces.insert(m_pieces.end(), square.pieces.begin(), square.pieces.end());
        }
    }
    m_first.push_back(static_cast<i32>(m_pieces.size()));
}

// One place for all squares of the map that lie so far apart.
TLitGround::TSquare& TLitGround::Kept(i32 column, i32 row)
{
    const i32 ACROSS = 128;
    const i32 DOWN = 64;
    static std::vector<TSquare> kept(ACROSS * DOWN);
    return kept[static_cast<size_t>(((m_top / SIZE + row) & (DOWN - 1)) * ACROSS
                                    + ((m_left / SIZE + column) & (ACROSS - 1)))];
}

// In a row of squares. Whole lines, also beyond the squares that are drawn: At
// is asked only there.
void TLitGround::Stand(const TBody& body, i32 row)
{
    const CSpriteFrame& picture = *const_cast<CSprite*>(body.sprite)->GetFrame(body.sequence, body.frame);
    const i32 left = leftOf(*body.sprite, picture, body.x, body.flipped);
    const i32 top = body.y + picture.GetCroppedY();
    const i32 bottom = top + picture.GetCroppedHeight();
    const i32 width = m_columns * SIZE;
    CSpriteFrame::TSpan spans[64];
    const i32 first = std::max(top, m_top + row * SIZE);
    const i32 end = std::min(bottom, m_top + (row + 1) * SIZE);
    for (i32 line = first; line < end; ++line) {
        u8* const to = &m_parts[static_cast<size_t>(line - m_top) * width];
        const i32 count = solidSpans(picture, line - top, left, body.flipped, spans);
        for (i32 i = 0; i < count; ++i) {
            const i32 from = std::max(0, spans[i].first - m_left);
            const i32 until = std::min(width, spans[i].end - m_left);
            if (from < until)
                memset(to + from, body.part, static_cast<size_t>(until - from));
        }
    }
}

u8 TLitGround::At(i32 x, i32 y) const
{
    x -= m_left;
    y -= m_top;
    if (x < 0 || y < 0 || x >= m_columns * SIZE || y >= m_rows * SIZE)
        return PARTS;
    return m_parts[static_cast<size_t>(y) * m_columns * SIZE + x];
}

template <class TLevel>
void TLitGround::Shade(const SLimitData& area, TLevel level, std::vector<TShade>& shades) const
{
    for (i32 line = area.iMinY; line <= area.iMaxY; ++line) {
        TShade run = { 0, 0, line, 0 };
        for (i32 at = area.iMinX; at <= area.iMaxX + 1; ++at) {
            u8 here = 0;
            if (at <= area.iMaxX && At(at, line) == PART_GROUND)
                here = static_cast<u8>(static_cast<i32>(level(at, line) * SHADE_STEPS / 255 + 0.5f)
                                       * 255 / SHADE_STEPS);
            if (here == run.level)
                continue;
            run.right = at;
            if (run.level)
                shades.push_back(run);
            run.left = at;
            run.level = here;
        }
    }
}

void TLitGround::Sun(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y, bool flipped,
                     float lean, float height, float strength, std::vector<TShade>& shades) const
{
    const CSpriteFrame& picture = *const_cast<CSprite&>(sprite).GetFrame(sequence, frame);
    const i32 ground = y + picture.GetCroppedY() + picture.GetCroppedHeight() - 2;
    const SLimitData area =
        TShadowMask::Bounds(sprite, sequence, frame, x, y, flipped, ground, lean, height);
    static TShadowMask mask;
    mask.Begin(area);
    mask.Cast(sprite, sequence, frame, x, y, flipped, ground, lean, height, strength);
    Shade(area, [](i32 at, i32 line) { return static_cast<float>(mask.At(at, line)); }, shades);
}

void TLitGround::Cast(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y, bool flipped,
                      float awayX, float awayY, std::vector<TShade>& shades,
                      std::vector<TShade>& rims) const
{
    const CSpriteFrame& picture = *const_cast<CSprite&>(sprite).GetFrame(sequence, frame);
    const i32 left = leftOf(sprite, picture, x, flipped);
    const i32 top = y + picture.GetCroppedY();
    const i32 ground = top + picture.GetCroppedHeight() - 2;

    // Laid down away from the fire. From one at the side it falls somewhat to
    // the front: flatter it would be a mere line.
    const float lean = awayX * SHADOW_REACH;
    const float height = awayY < -0.3f ? 0.18f - awayY * 0.15f
                                       : -(0.22f + 0.14f * std::max<float>(0.0f, awayY));
    SLimitData area = TShadowMask::Bounds(sprite, sequence, frame, x, y, flipped, ground, lean, height);
    const i32 SOFT = 2;
    area = SLimitData(area.iMinX - SOFT, area.iMinY - SOFT, area.iMaxX + SOFT, area.iMaxY + SOFT);
    static TShadowMask mask;
    mask.Begin(area);
    mask.Cast(sprite, sequence, frame, x, y, flipped, ground, lean, height, 1);
    for (i32 i = 0; i < SOFT; ++i)
        mask.Soften();
    const float middle = static_cast<float>(left) + static_cast<float>(picture.GetCroppedWidth()) / 2;
    Shade(area, [&](i32 at, i32 line) {
        // Weaker away from the feet.
        const float dx = static_cast<float>(at) - middle;
        const float dy = static_cast<float>(line - ground) * 1.4f;
        const float far = (sqrtf(dx * dx + dy * dy) - 14) / 75;
        const float rest = 1 - 0.5f * std::max<float>(0.0f, std::min<float>(1.0f, far));
        return static_cast<float>(mask.At(at, line)) * rest;
    }, shades);

    // The outermost pixels on the side of the fire, and the next ones weaker.
    const i32 stepX = awayX > 0 ? -1 : 1;
    const i32 stepY = awayY > 0 ? -1 : 1;
    CSpriteFrame::TSpan spans[64];
    for (i32 row = 0; row < picture.GetCroppedHeight(); ++row) {
        const i32 line = top + row;
        const i32 count = solidSpans(picture, row, left, flipped, spans);
        for (i32 i = 0; i < count; ++i) {
            for (i32 at = spans[i].first; at < spans[i].end; ++at) {
                if (At(at, line) != PART_FIGURE)
                    continue;
                const auto open = [&](i32 dx, i32 dy) {
                    return At(at + dx, line + dy) != PART_FIGURE ? 1.0f
                         : At(at + 2 * dx, line + 2 * dy) != PART_FIGURE ? 0.5f : 0.0f;
                };
                const float light = std::max(open(stepX, 0) * fabsf(awayX), open(0, stepY) * fabsf(awayY));
                const TShade rim = { at, at + 1, line, static_cast<u8>(std::min<float>(1.0f, light) * 255) };
                if (rim.level > 24)
                    rims.push_back(rim);
            }
        }
    }
}

// Next to a figure exactly. The leaves of a tree in blocks of 4 pixels, as
// there are so many of them.
void TLitGround::Cut(TSquare& square, i32 column, i32 row) const
{
    static std::vector<TPiece> open;    // pieces that may go on in the next line
    static std::vector<TPiece> line;
    const size_t width = static_cast<size_t>(m_columns) * SIZE;
    const u8* const from = &m_parts[static_cast<size_t>(row) * SIZE * width + column * SIZE];
    const i32 left = m_left + column * SIZE;
    const i32 top = m_top + row * SIZE;
    bool figure = false;
    for (i32 y = 0; y < SIZE && !figure; ++y)
        figure = memchr(from + y * width, PART_FIGURE, SIZE) != NULL;
    const i32 block = figure ? 1 : 4;
    square.pieces.clear();
    open.clear();
    for (i32 y = 0; y < SIZE; y += block) {
        const u8* const parts = from + y * width;
        line.clear();
        for (i32 x = 0; x < SIZE;) {
            i32 end = x + block;
            while (end < SIZE && parts[end] == parts[x])
                end += block;
            TPiece piece = { left + x, top + y, left + end, top + y + block, parts[x] };
            for (TPiece& above : open) {
                if (above.left == piece.left && above.right == piece.right && above.part == piece.part) {
                    piece.top = above.top;
                    above.part = PARTS;     // goes on
                    break;
                }
            }
            line.push_back(piece);
            x = end;
        }
        for (const TPiece& above : open)
            if (above.part != PARTS)
                square.pieces.push_back(above);
        open.swap(line);
    }
    square.pieces.insert(square.pieces.end(), open.begin(), open.end());
    if (square.pieces.size() == 1 && square.pieces[0].part == PART_GROUND)
        square.pieces.clear();
}

const TLitGround::TPiece* TLitGround::Pieces(i32 column, i32 row, i32& count) const
{
    count = 0;
    if (column < 0 || row < 0 || column >= m_columns || row >= m_rows || m_first.empty())
        return NULL;
    const size_t square = static_cast<size_t>(row) * m_columns + column;
    count = m_first[square + 1] - m_first[square];
    return count ? &m_pieces[static_cast<size_t>(m_first[square])] : NULL;
}
