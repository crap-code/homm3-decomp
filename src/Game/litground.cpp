#include "litground.h"

#include <math.h>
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

void TLitGround::Begin(i32 left, i32 top, i32 columns, i32 rows)
{
    m_left = left;
    m_top = top;
    m_columns = std::max(0, columns);
    m_rows = std::max(0, rows);
    const size_t squares = static_cast<size_t>(m_columns) * m_rows;
    m_parts.assign(squares * SIZE * SIZE, PART_GROUND);
    m_reached.assign(squares, 0);
    m_first.clear();
    m_pieces.clear();
}

void TLitGround::Reach(float left, float top, float right, float bottom)
{
    const i32 lastRow = std::min(m_rows - 1, squareOf(bottom, m_top));
    const i32 lastColumn = std::min(m_columns - 1, squareOf(right, m_left));
    for (i32 row = std::max(0, squareOf(top, m_top)); row <= lastRow; ++row)
        for (i32 column = std::max(0, squareOf(left, m_left)); column <= lastColumn; ++column)
            m_reached[row * m_columns + column] = 1;
}

void TLitGround::Stand(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y, bool flipped,
                       EPart part)
{
    const CSpriteFrame& picture = *const_cast<CSprite&>(sprite).GetFrame(sequence, frame);
    const i32 left = leftOf(sprite, picture, x, flipped);
    const i32 right = left + picture.GetCroppedWidth();
    const i32 top = y + picture.GetCroppedY();
    const i32 bottom = top + picture.GetCroppedHeight();
    const i32 firstColumn = std::max(0, squareOf(static_cast<float>(left), m_left));
    const i32 lastColumn = std::min(m_columns - 1, squareOf(static_cast<float>(right - 1), m_left));
    const i32 firstRow = std::max(0, squareOf(static_cast<float>(top), m_top));
    const i32 lastRow = std::min(m_rows - 1, squareOf(static_cast<float>(bottom - 1), m_top));
    bool reached = false;
    for (i32 row = firstRow; row <= lastRow && !reached; ++row)
        for (i32 column = firstColumn; column <= lastColumn && !reached; ++column)
            reached = m_reached[row * m_columns + column] != 0;
    if (!reached)
        return;
    const i32 width = m_columns * SIZE;
    CSpriteFrame::TSpan spans[64];
    for (i32 line = std::max(top, m_top); line < std::min(bottom, m_top + m_rows * SIZE); ++line) {
        u8* const to = &m_parts[static_cast<size_t>(line - m_top) * width];
        const i32 count = solidSpans(picture, line - top, left, flipped, spans);
        for (i32 i = 0; i < count; ++i) {
            const i32 first = std::max(0, spans[i].first - m_left);
            const i32 end = std::min(width, spans[i].end - m_left);
            if (first < end)
                memset(to + first, part, static_cast<size_t>(end - first));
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

void TLitGround::Finish()
{
    const i32 width = m_columns * SIZE;
    m_first.clear();
    static std::vector<TPiece> open;    // pieces that may go on in the next line
    static std::vector<TPiece> line;
    for (i32 row = 0; row < m_rows; ++row) {
        for (i32 column = 0; column < m_columns; ++column) {
            m_first.push_back(static_cast<i32>(m_pieces.size()));
            if (!m_reached[row * m_columns + column])
                continue;
            open.clear();
            for (i32 y = 0; y < SIZE; ++y) {
                const u8* const parts = &m_parts[static_cast<size_t>(row * SIZE + y) * width + column * SIZE];
                const i32 left = m_left + column * SIZE;
                const i32 top = m_top + row * SIZE + y;
                line.clear();
                for (i32 x = 0; x < SIZE;) {
                    i32 end = x + 1;
                    while (end < SIZE && parts[end] == parts[x])
                        ++end;
                    TPiece piece = { left + x, top, left + end, top + 1, parts[x] };
                    for (TPiece& above : open) {
                        if (above.left == piece.left && above.right == piece.right
                            && above.part == piece.part) {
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
                        m_pieces.push_back(above);
                open.swap(line);
            }
            m_pieces.insert(m_pieces.end(), open.begin(), open.end());
            if (static_cast<i32>(m_pieces.size()) == m_first.back() + 1
                && m_pieces.back().part == PART_GROUND)
                m_pieces.pop_back();
        }
    }
    m_first.push_back(static_cast<i32>(m_pieces.size()));
    // Only the pieces are of use from here on.
    m_parts.clear();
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
