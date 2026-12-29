#include "cleartext.h"

#include <string.h>

#include <algorithm>

#include "atmosphere.h"
#include "battlelight.h"
#include "bitmap16.h"
#include "mousemgr.h"
#include "screen.h"
#include "winmgr.h"

namespace clear_text {

namespace {

struct TNoted {
    i32 x, y, width, height;
    std::vector<u16> pixels;
    std::vector<u8> has;
};
TNoted g_noted[PLACES];

void place(TNoted& noted, i32 x, i32 y, i32 width, i32 height)
{
    noted.x = std::max(x, -screenMargin());
    noted.y = std::max(y, 0);
    noted.width = std::max(0, std::min(x + width, SCREEN_WIDTH + screenMargin()) - noted.x);
    noted.height = std::max(0, std::min(y + height, static_cast<i32>(SCREEN_HEIGHT)) - noted.y);
}

size_t sizeOf(const TNoted& noted) { return static_cast<size_t>(noted.width) * noted.height; }

void copyScreen(const TNoted& noted, std::vector<u16>& pixels)
{
    pixels.resize(sizeOf(noted));
    for (i32 row = 0; noted.width && row < noted.height; ++row)
        memcpy(&pixels[static_cast<size_t>(row) * noted.width],
               gpWindowManager->screenBitmap->GetMap(noted.x, noted.y + row),
               noted.width * sizeof(u16));
}

// Pixels side by side become one area, and equal ones below each other too.
void addAreas(const TNoted& noted, const u16* picture, bool shaken, std::vector<RECT>& areas)
{
    const size_t start = areas.size();
    size_t above = start;
    for (i32 row = 0; row < noted.height; ++row) {
        const size_t here = areas.size();
        i32 y = noted.y + row;
        i32 dx = 0;
        i32 dy = 0;
        if (shaken)
            battle_light::RowShift(y, platform::overlayClock(), dx, dy);
        y += dy;
        if (y < 0 || y >= SCREEN_HEIGHT)
            continue;
        const i32 left = noted.x + screenMargin() + dx;
        const u16* const shown = picture + static_cast<ptrdiff_t>(y) * canvasWidth() + left;
        const u16* const pixels = &noted.pixels[static_cast<size_t>(row) * noted.width];
        const u8* const has = &noted.has[static_cast<size_t>(row) * noted.width];
        size_t under = above;
        const i32 end = std::min(noted.width, canvasWidth() - left);
        for (i32 x = std::max(0, -left); x < end; ++x) {
            if (!has[x] || shown[x] != pixels[x])
                continue;
            const i32 first = x;
            while (x < end && has[x] && shown[x] == pixels[x])
                ++x;
            while (under < here && areas[under].left < left + first)
                ++under;
            const RECT area = { left + first, y, left + x, y + 1 };
            areas.push_back(area);
            if (under < here && areas[under].left == area.left && areas[under].right == area.right) {
                // The upper one gives up its rows, and is left empty.
                areas.back().top = areas[under].top;
                areas[under].bottom = areas[under].top;
            }
        }
        above = here;
    }
}

}

TNote::TNote(i32 at, i32 x, i32 y, i32 width, i32 height, bool wanted)
    : m_place(at)
{
    TNoted& noted = g_noted[at];
    m_had.swap(noted.has);
    noted.has.clear();
    if (!wanted || !atmosphere::On()) {
        m_had.clear();
        return;
    }
    const i32 oldX = noted.x;
    const i32 oldY = noted.y;
    const i32 oldWidth = noted.width;
    place(noted, x, y, width, height);
    if (noted.x != oldX || noted.y != oldY || noted.width != oldWidth || m_had.size() != sizeOf(noted))
        m_had.clear();
    copyScreen(noted, m_before);
}

TNote::~TNote()
{
    if (m_before.empty())
        return;
    TNoted& noted = g_noted[m_place];
    // The same text over itself changes nothing, and is still there.
    noted.has.resize(m_before.size());
    for (size_t i = 0; i < m_had.size(); ++i)
        noted.has[i] = m_had[i] && noted.pixels[i] == m_before[i];
    if (m_had.empty())
        std::fill(noted.has.begin(), noted.has.end(), static_cast<u8>(0));
    copyScreen(noted, noted.pixels);
    for (size_t i = 0; i < m_before.size(); ++i)
        noted.has[i] = noted.pixels[i] != m_before[i] || (noted.has[i] != 0);
}

void Note(i32 at, const Bitmap16Bit& picture, i32 x, i32 y, i32 clear)
{
    TNoted& noted = g_noted[at];
    noted.x = x;
    noted.y = y;
    noted.width = picture.GetWidth();
    noted.height = picture.GetHeight();
    noted.pixels.resize(sizeOf(noted));
    noted.has.resize(sizeOf(noted));
    for (i32 row = 0; row < noted.height; ++row) {
        const u16* const from = picture.GetMap(0, row);
        for (i32 column = 0; column < noted.width; ++column) {
            const size_t place = static_cast<size_t>(row) * noted.width + column;
            noted.pixels[place] = from[column];
            noted.has[place] = from[column] != clear;
        }
    }
}

void Forget(i32 at)
{
    g_noted[at].has.clear();
}

void ShowAgain(platform::OverlayPainter& painter, bool shaken)
{
    static std::vector<RECT> areas;
    const POINT pointer = gpMouseManager->GetImagePlace();
    g_noted[POINTER].x = pointer.x;
    g_noted[POINTER].y = pointer.y;
    areas.clear();
    for (const TNoted& noted : g_noted)
        if (!noted.has.empty())
            addAreas(noted, painter.picture(), shaken, areas);
    if (!areas.empty())
        painter.pictureAgain(areas.data(), static_cast<i32>(areas.size()));
}

}
