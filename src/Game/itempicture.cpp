#include "itempicture.h"

#include <algorithm>

#include "bitmap16.h"
#include "bitmap816.h"
#include "csprite.h"
#include "resourcemanager.h"
#include "wingraph.h"

namespace {

i32 part(u16 pixel, u32 mask)
{
    return mask ? static_cast<i32>((pixel & mask) * 255 / mask) : 0;
}

// Two bitmaps of one size, for a picture drawn on black and on white.
struct TPair {
    TPair(i32 width, i32 height) : black(width, height), white(width, height)
    {
        black.FillRect(0, 0, width, height, 0);
        white.FillRect(0, 0, width, height, static_cast<u16>(RGBto16(255, 255, 255)));
    }
    Bitmap16Bit black;
    Bitmap16Bit white;
};

// Of 32 parts, by the distance from the line, which is the first. As the light
// around the focus (platform::drawLight).
const u8 kLight[TItemPicture::GLOW] = { 31, 19, 14, 10, 6, 4, 2 };
// Less than this is a shadow, or the soft edge of one.
const i32 kSolid = 200;

// Spreads the dots of this value by two to each side and corner, first along the
// rows and then along the columns.
void spread(std::vector<u8>& shape, i32 wide, i32 high, u8 value)
{
    const i32 REACH = 2;
    std::vector<u8> across = shape;
    for (i32 y = 0; y < high; ++y)
        for (i32 x = 0; x < wide; ++x)
            if (shape[y * wide + x] == value)
                for (i32 to = std::max(0, x - REACH); to <= std::min(wide - 1, x + REACH); ++to)
                    across[y * wide + to] = value;
    shape = across;
    for (i32 y = 0; y < high; ++y)
        for (i32 x = 0; x < wide; ++x)
            if (across[y * wide + x] == value)
                for (i32 to = std::max(0, y - REACH); to <= std::min(high - 1, y + REACH); ++to)
                    shape[to * wide + x] = value;
}

void closeGaps(std::vector<u8>& shape, i32 wide, i32 high)
{
    spread(shape, wide, high, 1);
    spread(shape, wide, high, 0);
}

}

TItemPicture TItemPicture::between(const Bitmap16Bit& black, const Bitmap16Bit& white)
{
    TItemPicture made;
    made.m_width = black.GetWidth();
    made.m_height = black.GetHeight();
    made.m_dots.resize(static_cast<size_t>(made.m_width) * made.m_height);
    for (i32 y = 0; y < made.m_height; ++y) {
        for (i32 x = 0; x < made.m_width; ++x) {
            const u16 dark = *black.GetMap(x, y);
            const u16 light = *white.GetMap(x, y);
            TDot& dot = made.m_dots[y * made.m_width + x];
            dot.red = static_cast<u8>(part(dark, PixelFormat.red));
            dot.green = static_cast<u8>(part(dark, PixelFormat.green));
            dot.blue = static_cast<u8>(part(dark, PixelFormat.blue));
            // White shows through what is not solid.
            const i32 through = part(light, PixelFormat.green) - dot.green;
            dot.solid = static_cast<u8>(255 - std::clamp(through, 0, 255));
        }
    }
    return made;
}

TItemPicture TItemPicture::OfIcon(const char* name, i32 frame)
{
    CSprite* const sprite = ResourceManager::GetSprite(name);
    if (!sprite)
        return TItemPicture();
    const i32 width = sprite->GetWidth();
    const i32 height = sprite->GetHeight();
    TPair pair(width, height);
    if (frame >= 0 && frame < sprite->GetNumFrames()) {
        for (Bitmap16Bit* to : { &pair.black, &pair.white })
            sprite->DrawInterface(frame, 0, 0, width, height, to, 0, 0, false);
    }
    ResourceManager::Dispose(sprite);
    return between(pair.black, pair.white);
}

TItemPicture TItemPicture::OfObject(const CSprite& sprite, i32 frame)
{
    const i32 width = sprite.GetWidth();
    const i32 height = sprite.GetHeight();
    TPair pair(width, height);
    for (Bitmap16Bit* to : { &pair.black, &pair.white }) {
        sprite.DrawAdvObjShadow(frame, 0, 0, width, height, to, 0, 0, false);
        sprite.DrawAdvObj(frame, 0, 0, width, height, to, 0, 0, false);
    }
    return between(pair.black, pair.white);
}

TItemPicture TItemPicture::OfBitmap(const char* name)
{
    Bitmap816* const bitmap = ResourceManager::GetBitmap816(name);
    if (!bitmap)
        return TItemPicture();
    const i32 width = bitmap->GetWidth();
    const i32 height = bitmap->GetHeight();
    TPair pair(width, height);
    for (Bitmap16Bit* to : { &pair.black, &pair.white })
        bitmap->Draw(0, 0, width, height, to, 0, 0, false);
    ResourceManager::Dispose(bitmap);
    return between(pair.black, pair.white);
}

TItemPicture TItemPicture::Cropped() const
{
    i32 left = m_width, top = m_height, right = -1, bottom = -1;
    for (i32 y = 0; y < m_height; ++y) {
        for (i32 x = 0; x < m_width; ++x) {
            if (!at(x, y).solid)
                continue;
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = y;
        }
    }
    TItemPicture made;
    if (right < 0)
        return made;
    made.m_width = right - left + 1;
    made.m_height = bottom - top + 1;
    made.m_dots.reserve(static_cast<size_t>(made.m_width) * made.m_height);
    for (i32 y = top; y <= bottom; ++y)
        for (i32 x = left; x <= right; ++x)
            made.m_dots.push_back(at(x, y));
    return made;
}

// Each dot is the average of those that it covers, also of parts of them.
TItemPicture TItemPicture::Within(i32 width, i32 height) const
{
    if (IsEmpty() || (m_width <= width && m_height <= height))
        return *this;
    const float scale = std::max(static_cast<float>(m_width) / width,
                                 static_cast<float>(m_height) / height);
    TItemPicture made;
    made.m_width = std::clamp(static_cast<i32>(m_width / scale + 0.5f), 1, width);
    made.m_height = std::clamp(static_cast<i32>(m_height / scale + 0.5f), 1, height);
    made.m_dots.resize(static_cast<size_t>(made.m_width) * made.m_height);
    const float stepX = static_cast<float>(m_width) / made.m_width;
    const float stepY = static_cast<float>(m_height) / made.m_height;
    for (i32 y = 0; y < made.m_height; ++y) {
        const float top = y * stepY;
        const float bottom = top + stepY;
        for (i32 x = 0; x < made.m_width; ++x) {
            const float left = x * stepX;
            const float right = left + stepX;
            float red = 0, green = 0, blue = 0, solid = 0, sum = 0;
            for (i32 fromY = static_cast<i32>(top); fromY < m_height && fromY < bottom; ++fromY) {
                const float high = std::min<float>(bottom, fromY + 1) - std::max<float>(top, fromY);
                for (i32 fromX = static_cast<i32>(left); fromX < m_width && fromX < right; ++fromX) {
                    const float share
                        = high * (std::min<float>(right, fromX + 1) - std::max<float>(left, fromX));
                    const TDot& dot = at(fromX, fromY);
                    red += dot.red * share;
                    green += dot.green * share;
                    blue += dot.blue * share;
                    solid += dot.solid * share;
                    sum += share;
                }
            }
            if (sum <= 0)
                continue;
            TDot& dot = made.m_dots[y * made.m_width + x];
            dot.red = static_cast<u8>(red / sum + 0.5f);
            dot.green = static_cast<u8>(green / sum + 0.5f);
            dot.blue = static_cast<u8>(blue / sum + 0.5f);
            dot.solid = static_cast<u8>(solid / sum + 0.5f);
        }
    }
    return made;
}

void TItemPicture::Draw(Bitmap16Bit* to, i32 x, i32 y) const
{
    for (i32 row = std::max(0, -y); row < m_height && y + row < to->GetHeight(); ++row) {
        for (i32 column = 0; column < m_width; ++column) {
            const i32 toX = x + column;
            if (toX < -to->GetMargin() || toX >= to->GetWidth() + to->GetMargin())
                continue;
            const TDot& dot = at(column, row);
            if (!dot.solid)
                continue;
            u16& pixel = *to->GetMap(toX, y + row);
            const i32 through = 255 - dot.solid;
            pixel = static_cast<u16>(RGBto16(
                std::min(255, dot.red + part(pixel, PixelFormat.red) * through / 255),
                std::min(255, dot.green + part(pixel, PixelFormat.green) * through / 255),
                std::min(255, dot.blue + part(pixel, PixelFormat.blue) * through / 255)));
        }
    }
}

// Distances grow from the outline, a step to the sides and in every second round
// to the corners too. Small gaps in the picture, as between the poles of a fence,
// are closed first, so that the line does not run into them.
void TItemPicture::findGlow() const
{
    const i32 wide = m_width + 2 * GLOW;
    const i32 high = m_height + 2 * GLOW;
    std::vector<u8> shape(static_cast<size_t>(wide) * high);
    for (i32 y = 0; y < m_height; ++y)
        for (i32 x = 0; x < m_width; ++x)
            shape[(y + GLOW) * wide + x + GLOW] = at(x, y).solid >= kSolid;
    closeGaps(shape, wide, high);

    m_glow.assign(shape.size(), 0);
    // Only what the last round added can reach something new.
    std::vector<i32> edge;
    std::vector<i32> next;
    for (i32 dot = 0; dot < wide * high; ++dot)
        if (shape[dot])
            edge.push_back(dot);
    for (i32 step = 0; step < GLOW; ++step) {
        const bool corners = step == 0 || step % 2 == 1;
        next.clear();
        for (const i32 dot : edge) {
            const i32 x = dot % wide;
            const i32 y = dot / wide;
            for (i32 dy = -1; dy <= 1; ++dy) {
                for (i32 dx = -1; dx <= 1; ++dx) {
                    if ((dx && dy && !corners) || x + dx < 0 || x + dx >= wide || y + dy < 0
                        || y + dy >= high)
                        continue;
                    const i32 reached = dot + dy * wide + dx;
                    if (shape[reached])
                        continue;
                    shape[reached] = 1;
                    m_glow[reached] = kLight[step];
                    next.push_back(reached);
                }
            }
        }
        edge.swap(next);
    }
}

void TItemPicture::DrawGlow(Bitmap16Bit* to, i32 x, i32 y, const RECT& area, i32 strength) const
{
    if (IsEmpty() || strength <= 0)
        return;
    if (m_glow.empty())
        findGlow();
    const i32 wide = m_width + 2 * GLOW;
    const i32 left = std::max<i32>(area.left, -to->GetMargin());
    const i32 right = std::min<i32>(area.right, to->GetWidth() + to->GetMargin());
    const i32 top = std::max<i32>(area.top, 0);
    const i32 bottom = std::min<i32>(area.bottom, to->GetHeight());
    for (i32 row = std::max(top, y - GLOW); row < std::min(bottom, y + m_height + GLOW); ++row) {
        for (i32 column = std::max(left, x - GLOW); column < std::min(right, x + m_width + GLOW);
             ++column) {
            const i32 light = m_glow[(row - y + GLOW) * wide + column - x + GLOW] * strength / 256;
            if (!light)
                continue;
            u16& pixel = *to->GetMap(column, row);
            const auto mix = [light](i32 from, i32 wanted) { return from + (wanted - from) * light / 32; };
            pixel = static_cast<u16>(RGBto16(mix(part(pixel, PixelFormat.red), 255),
                                             mix(part(pixel, PixelFormat.green), 232),
                                             mix(part(pixel, PixelFormat.blue), 148)));
        }
    }
}
