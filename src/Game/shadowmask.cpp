#include "shadowmask.h"

#include <math.h>
#include <string.h>

#include <algorithm>

#include "atmosphere.h"
#include "bitmap16.h"
#include "csprite.h"

void TShadowMask::Begin(const SLimitData& area)
{
    m_area = area;
    m_empty = true;
    m_width = std::max(0, area.Width());
    m_mask.assign(static_cast<size_t>(m_width) * std::max(0, area.Height()), 0);
}

void TShadowMask::Cast(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y,
                       bool flipped, i32 ground, float lean, float height, float strength)
{
    if (m_mask.empty() || strength <= 0)
        return;
    // So flat that all of it would lie in one row.
    if (fabsf(height) < 0.06f)
        height = height < 0 ? -0.06f : 0.06f;
    const CSpriteFrame& picture = *const_cast<CSprite&>(sprite).GetFrame(sequence, frame);
    const i32 most = static_cast<i32>(strength * 255);
    // Several rows of the picture fall on one of the shadow. Each gives a part.
    const i32 part = std::max(1, static_cast<i32>(strength * 255 * std::min<float>(1.0f, fabsf(height)) + 0.999f));
    const i32 left = flipped
        ? x + sprite.GetWidth() - picture.GetCroppedX() - picture.GetCroppedWidth()
        : x + picture.GetCroppedX();
    const i32 width = picture.GetCroppedWidth();
    CSpriteFrame::TSpan spans[64];
    for (i32 row = 0; row < picture.GetCroppedHeight(); ++row) {
        const float above = static_cast<float>(ground - (y + picture.GetCroppedY() + row));
        const i32 to = ground - static_cast<i32>(floorf(above * height));
        if (to < m_area.iMinY || to > m_area.iMaxY)
            continue;
        const i32 aside = left + static_cast<i32>(floorf(above * lean)) - m_area.iMinX;
        const i32 count = picture.GetSpans(row, spans, 64);
        u8* const mask = Row(to);
        for (i32 i = 0; i < count; ++i) {
            const i32 first = flipped ? width - spans[i].end : spans[i].first;
            const i32 end = flipped ? width - spans[i].first : spans[i].end;
            const i32 last = std::min(m_width, aside + end);
            for (i32 at = std::max(0, aside + first); at < last; ++at)
                if (mask[at] < most)
                    mask[at] = static_cast<u8>(std::min(most, mask[at] + part));
        }
        m_empty = false;
    }
}

void TShadowMask::Lay(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y,
                      bool flipped, float strength)
{
    if (m_mask.empty() || strength <= 0)
        return;
    const CSpriteFrame& picture = *const_cast<CSprite&>(sprite).GetFrame(sequence, frame);
    const i32 width = picture.GetCroppedWidth();
    const i32 left = (flipped ? x + sprite.GetWidth() - picture.GetCroppedX() - width
                              : x + picture.GetCroppedX()) - m_area.iMinX;
    const i32 top = y + picture.GetCroppedY();
    if (left >= m_width || left + width <= 0)
        return;
    const i32 end = std::min(picture.GetCroppedHeight(), m_area.iMaxY - top + 1);
    CSpriteFrame::TSpan spans[64];
    for (i32 row = std::max(0, m_area.iMinY - top); row < end; ++row) {
        u8* const mask = Row(top + row);
        for (i32 edge = 0; edge < 2; ++edge) {
            const u8 dark = static_cast<u8>(strength * (edge ? 127 : 255));
            const i32 count = picture.GetSpans(
                row, spans, 64, edge ? CSpriteFrame::SPAN_SHADOW_EDGE : CSpriteFrame::SPAN_SHADOW);
            for (i32 i = 0; i < count; ++i) {
                const i32 first = flipped ? width - spans[i].end : spans[i].first;
                const i32 last = flipped ? width - spans[i].first : spans[i].end;
                const i32 stop = std::min(m_width, left + last);
                for (i32 at = std::max(0, left + first); at < stop; ++at)
                    mask[at] = std::max(mask[at], dark);
            }
            if (count)
                m_empty = false;
        }
    }
}

void TShadowMask::Contact(float x, float y, float radiusX, float radiusY, float strength)
{
    if (m_mask.empty() || strength <= 0 || radiusX <= 0 || radiusY <= 0)
        return;
    const i32 top = std::max(m_area.iMinY, static_cast<i32>(ceilf(y - radiusY)));
    const i32 bottom = std::min(m_area.iMaxY, static_cast<i32>(floorf(y + radiusY)));
    const i32 left = std::max(m_area.iMinX, static_cast<i32>(ceilf(x - radiusX)));
    const i32 right = std::min(m_area.iMaxX, static_cast<i32>(floorf(x + radiusX)));
    for (i32 row = top; row <= bottom; ++row) {
        const float dy = (static_cast<float>(row) - y) / radiusY;
        u8* const mask = Row(row) - m_area.iMinX;
        for (i32 column = left; column <= right; ++column) {
            const float dx = (static_cast<float>(column) - x) / radiusX;
            const float rest = 1 - dx * dx - dy * dy;
            if (rest <= 0)
                continue;
            const float dark = strength * std::min<float>(1.0f, rest * 1.6f);
            mask[column] = static_cast<u8>(mask[column] + static_cast<float>(255 - mask[column]) * dark);
        }
    }
    m_empty = false;
}

// 1 2 1 in both directions.
void TShadowMask::Soften()
{
    const i32 height = m_area.Height();
    if (m_empty || m_width < 3 || height < 3)
        return;
    static std::vector<u8> before;  // keeps its room
    before = m_mask;
    for (i32 y = 1; y + 1 < height; ++y) {
        const u8* const row = &before[static_cast<size_t>(y) * m_width];
        const u8* const above = row - m_width;
        const u8* const below = row + m_width;
        u8* const to = &m_mask[static_cast<size_t>(y) * m_width];
        i32 left = above[0] + 2 * row[0] + below[0];
        i32 middle = above[1] + 2 * row[1] + below[1];
        for (i32 x = 1; x + 1 < m_width; ++x) {
            const i32 right = above[x + 1] + 2 * row[x + 1] + below[x + 1];
            to[x] = static_cast<u8>((left + 2 * middle + right + 8) / 16);
            left = middle;
            middle = right;
        }
    }
}

void TShadowMask::Paste(const TShadowMask& from, SLimitData part, i32 dx, i32 dy)
{
    if (from.m_empty || m_mask.empty())
        return;
    part.Clip(from.m_area);
    part.Clip(SLimitData(m_area.iMinX - dx, m_area.iMinY - dy, m_area.iMaxX - dx, m_area.iMaxY - dy));
    if (part.iMinX > part.iMaxX || part.iMinY > part.iMaxY)
        return;
    for (i32 y = part.iMinY; y <= part.iMaxY; ++y)
        memcpy(Row(y + dy) + part.iMinX + dx - m_area.iMinX,
               &from.m_mask[static_cast<size_t>(y - from.m_area.iMinY) * from.m_width]
                   + part.iMinX - from.m_area.iMinX,
               part.iMaxX - part.iMinX + 1);
    m_empty = false;
}

namespace {

const i32 LANES = 16;

// A loop of one length without a branch, which compilers turn into vector
// instructions. Where the mask is empty the pixels stay as they are.
void blendLanes(u16* pixels, const u8* mask, u16 color)
{
    u16 under[LANES];
    u8 dark[LANES];
    memcpy(under, pixels, sizeof(under));
    memcpy(dark, mask, sizeof(dark));
    for (i32 i = 0; i < LANES; ++i)
        under[i] = atmosphere::Blend(under[i], color, dark[i]);
    memcpy(pixels, under, sizeof(under));
}

}

void TShadowMask::Blend(Bitmap16Bit* bitmap, u16 color, SLimitData part) const
{
    if (m_empty || m_mask.empty())
        return;
    part.Clip(m_area);
    const i32 last = part.iMaxX - m_area.iMinX;
    for (i32 y = part.iMinY; y <= part.iMaxY; ++y) {
        const u8* const mask = &m_mask[static_cast<size_t>(y - m_area.iMinY) * m_width];
        u16* const pixels = bitmap->GetMap(m_area.iMinX, y);
        i32 x = part.iMinX - m_area.iMinX;
        for (; x + LANES - 1 <= last; x += LANES) {
            // Much of the ground has no shadow.
            u64 any[2];
            memcpy(any, mask + x, sizeof(any));
            if (any[0] | any[1])
                blendLanes(pixels + x, mask + x, color);
        }
        for (; x <= last; ++x)
            if (mask[x])
                pixels[x] = atmosphere::Blend(pixels[x], color, mask[x]);
    }
}

SLimitData TShadowMask::Bounds(const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y,
                               bool flipped, i32 ground, float lean, float height)
{
    const i32 width = sprite.GetCroppedWidth(sequence, frame);
    const i32 left = flipped ? x + sprite.GetWidth() - sprite.GetCroppedX(sequence, frame) - width
                             : x + sprite.GetCroppedX(sequence, frame);
    const i32 top = y + sprite.GetCroppedY(sequence, frame);
    const float high = static_cast<float>(ground - top);
    const float low = high - static_cast<float>(sprite.GetCroppedHeight(sequence, frame));
    const float a = high * lean;
    const float b = low * lean;
    const float c = high * height;
    const float d = low * height;
    return SLimitData(left + static_cast<i32>(floorf(std::min<float>(a, b))) - 1,
                      ground - static_cast<i32>(ceilf(std::max<float>(c, d))) - 1,
                      left + width + static_cast<i32>(ceilf(std::max<float>(a, b))) + 1,
                      ground - static_cast<i32>(floorf(std::min<float>(c, d))) + 1);
}
