// The maps that scroll by the pixel (mapscroll.h):
//
//     pointer at the edge --+
//     Ctrl and an arrow ----+--> glide --> settle on a square
//     stick, fingers -----------------------^
#include "mapscroll.h"

#include "advmgr.h"
#include "adventuremapwindow.h"
#include "findpath.h"
#include "inputmgr.h"
#include "message.h"
#include "mousemgr.h"
#include "prefs.h"
#include "remote.h"
#include "viewwrld.h"
#include "window.h"

#include <algorithm>
#include <cstdlib>

namespace {

bool isMap(const heroWindow* window)
{
    return gpAdvManager && window && window == gpAdvManager->advWindow;
}

// Input comes more often than pictures are shown. A display that is waited for
// sets the pace; this keeps the others from drawing for nothing.
const i32 kMapPeriod = 8;  // milliseconds
u32 g_mapMoved = 0;

type_point pointedSquare()
{
    i32 x;
    i32 y;
    gpMouseManager->MouseCoords(x, y);
    return type_point(gpAdvManager->map_origin.x + gpAdvManager->ColumnAt(x),
                      gpAdvManager->map_origin.y + gpAdvManager->RowAt(y), gpAdvManager->map_origin.z);
}

// False when the map ends there.
bool moveMap(i32 dx, i32 dy)
{
    g_mapMoved = GameTime::Get();
    const type_point before = pointedSquare();
    const bool moved = gpAdvManager->ScrollByPixels(dx, dy);
    if (pointedSquare() != before)
        gpAdvManager->ForceNewHover();
    return moved;
}

bool moveWorld(TViewWorldWindow& world, i32 dx, i32 dy)
{
    g_mapMoved = GameTime::Get();
    return world.ScrollByPixels(dx, dy);
}

// The original's pace at the edge.
const i32 kEdgePeriod = 70;  // milliseconds
// Held keys repeat 30 times a second. A little slower, the map does not run
// out of steps between two of them.
const i32 kKeyPeriod = 35;
// The time for a whole square after a hand let go. The way is half a one at
// most.
const i32 kSettlePeriod = 200;
// A slow picture does not make the map jump further than this.
const i32 kLongestStep = 100;

// The map goes as far as the original's jumps, in a step for every picture:
//
//     original  |---------------|---------------|   a jump each period
//     here      |--|--|--|--|--|--|--|--|--|--|--|
struct Glide {
    // The squares of a step.
    i32 x = 0;
    i32 y = 0;
    // The time for one, 0 while there is none.
    i32 period = 0;
    u32 last = 0;
    // Parts of a pixel left over, in periods.
    i32 part = 0;
};

bool sameWay(const Glide& glide, i32 x, i32 y)
{
    return glide.period && glide.x == x && glide.y == y;
}

Glide startGlide(i32 x, i32 y, i32 period)
{
    Glide made;
    made.x = x;
    made.y = y;
    made.period = period;
    made.last = GameTime::Get();
    return made;
}

// The pixels that are due, for each square of a step.
i32 pixelsDue(Glide& glide)
{
    const i32 elapsed = GameTime::ElapsedSince(glide.last);
    if (elapsed < kMapPeriod)
        return 0;
    glide.last = GameTime::Get();
    glide.part += ADV_TILE_SIZE * std::min(elapsed, kLongestStep);
    const i32 due = glide.part / glide.period;
    glide.part -= due * glide.period;
    return due;
}

// A map that was scrolled goes on to a whole square, unless it may stay between
// two. After a hand that is the nearest one; after the edge or a key the next
// one ahead, at the same pace:
//
//     squares    |---------------|---------------|
//     hand       |<---- let go here
//     edge       |     left here ---->|
struct Settle {
    // Where the map was going, 0 for the nearest square.
    i32 headingX = 0;
    i32 headingY = 0;
    i32 period = kSettlePeriod;
    Glide glide;
};
Settle g_mapSettle;
Settle g_worldSettle;

Settle settleAfter(const Glide& glide)
{
    Settle made;
    made.headingX = glide.x;
    made.headingY = glide.y;
    made.period = glide.period / std::max(1, std::max(std::abs(glide.x), std::abs(glide.y)));
    return made;
}

// The way to the square along one axis. offset is how far the view stands
// before (> 0) or behind (< 0) its nearest square.
i32 wayToSquare(i32 offset, i32 square, i32 heading)
{
    if (heading > 0 && offset < 0)
        return offset + square;
    if (heading < 0 && offset > 0)
        return offset - square;
    return offset;
}

struct Way {
    i32 x = 0;
    i32 y = 0;
};

// The pixels to go now.
Way settleStep(Settle& settle, i32 offsetX, i32 offsetY, i32 square)
{
    if (StaysBetweenSquares())
        return {};
    if (!offsetX && !offsetY) {
        settle = Settle();
        return {};
    }
    if (!settle.glide.period)
        settle.glide = startGlide(0, 0, settle.period);
    const i32 due = pixelsDue(settle.glide);
    return { std::clamp(wayToSquare(offsetX, square, settle.headingX), -due, due),
             std::clamp(wayToSquare(offsetY, square, settle.headingY), -due, due) };
}

// --- The adventure map ------------------------------------------------------------

Glide g_edge;
// The map's loop has seen the pointer at the edge since the last picture.
bool g_atEdge = false;
bool g_edgeEnds = false;

Glide g_key;
// The pixels the keys still ask for, in each of their directions.
i32 g_keyWay = 0;

void glideMap(bool held)
{
    if (g_keyWay > 0) {
        if (const i32 way = std::min(pixelsDue(g_key), g_keyWay)) {
            g_keyWay -= way;
            g_mapSettle = settleAfter(g_key);
            if (!moveMap(g_key.x * way, g_key.y * way))
                g_keyWay = 0;
        }
    } else if (g_atEdge) {
        g_atEdge = false;
        if (const i32 way = pixelsDue(g_edge)) {
            g_mapSettle = settleAfter(g_edge);
            g_edgeEnds = !moveMap(g_edge.x * way, g_edge.y * way);
        }
    } else {
        g_edge = Glide();
        if (held)
            return;
        const Way way = settleStep(g_mapSettle, gpAdvManager->scrollX, gpAdvManager->scrollY, ADV_TILE_SIZE);
        if (way.x || way.y)
            moveMap(way.x, way.y);
    }
}

bool isScrollKey(const message& msg)
{
    if (msg.id != MESSAGE_KEY_DOWN || !(msg.qualifier & MESSAGE_MODIFIER_CONTROL_KEYS))
        return false;
    switch (msg.codeX) {
    case KEYCODE_UP:
    case KEYCODE_KP_9:
    case KEYCODE_RIGHT:
    case KEYCODE_KP_3:
    case KEYCODE_DOWN:
    case KEYCODE_KP_1:
    case KEYCODE_LEFT:
    case KEYCODE_KP_7:
        return true;
    }
    return false;
}

// What the keys still ask for is dropped when the game answers something else
// or opens a window.
void stopMap()
{
    g_keyWay = 0;
    g_atEdge = false;
    g_edge = Glide();
}

// --- The world view ---------------------------------------------------------------

// It scrolls at the edge of the screen like the adventure map, and also only
// once the pointer was there for a moment.
Glide g_worldEdge;
u32 g_awayFromEdge = 0;

void showScrollPointer(EMapDirection direction)
{
    if (direction != MAP_DIRECTION_NONE)
        gpMouseManager->SetPointer(direction + ADV_SCROLL_POINTER, mouseManager::ADVENTURE_SET);
    else if (gpMouseManager->GetFrame() >= ADV_SCROLL_POINTER
             && gpMouseManager->GetFrame() <= ADV_SCROLL_NORTHWEST)
        gpMouseManager->SetPointer(ADV_ARROW_POINTER, mouseManager::ADVENTURE_SET);
}

void glideWorld(TViewWorldWindow& world, bool rests, bool held)
{
    const EMapDirection direction = rests && !held ? gpAdvManager->PointerEdge() : MAP_DIRECTION_NONE;
    if (direction == MAP_DIRECTION_NONE) {
        g_worldEdge = Glide();
        g_awayFromEdge = GameTime::Get();
        showScrollPointer(MAP_DIRECTION_NONE);
        if (!rests || held)
            return;
        const Way way = settleStep(g_worldSettle, world.OffsetX(), world.OffsetY(), world.TileSize());
        if (way.x || way.y)
            moveWorld(world, way.x, way.y);
        return;
    }
    if (GameTime::ElapsedSince(g_awayFromEdge) < kEdgePeriod)
        return;
    const i32 squares = std::clamp<i32>(gConfig.WindowScrollSpeed, SCROLL_SPEED_SLOW, SCROLL_SPEED_FAST) + 1;
    const i32 x = normalDirTable[direction].m_x * squares;
    const i32 y = normalDirTable[direction].m_y * squares;
    if (!sameWay(g_worldEdge, x, y))
        g_worldEdge = startGlide(x, y, kEdgePeriod);
    if (const i32 way = pixelsDue(g_worldEdge)) {
        g_worldSettle = settleAfter(g_worldEdge);
        showScrollPointer(moveWorld(world, x * way, y * way) ? direction : MAP_DIRECTION_NONE);
    }
}

}

i32 MapScrollStep(i32 square)
{
    return ScrollsByPixel() ? 1 : square;
}

bool ScrollMapWindow(heroWindow& window, i32 columns, i32 rows)
{
    TViewWorldWindow* world = dynamic_cast<TViewWorldWindow*>(&window);
    if ((!world && !isMap(&window)) || (ScrollsByPixel() && GameTime::ElapsedSince(g_mapMoved) < kMapPeriod))
        return false;
    if (world) {
        const i32 step = MapScrollStep(world->TileSize());
        g_worldSettle = Settle();
        moveWorld(*world, columns * step, rows * step);
    } else if (ScrollsByPixel()) {
        g_mapSettle = Settle();
        moveMap(columns, rows);
    } else {
        gpAdvManager->MoveMapOrigin(gpAdvManager->map_origin.x + columns, gpAdvManager->map_origin.y + rows);
        gpAdvManager->ForceNewHover();
    }
    return true;
}

bool ScrollMapAtEdge(const tilePoint& direction, i32 squares)
{
    const i32 x = direction.m_x * squares;
    const i32 y = direction.m_y * squares;
    if (!sameWay(g_edge, x, y)) {
        g_edge = startGlide(x, y, kEdgePeriod);
        g_edgeEnds = false;
    }
    g_atEdge = true;
    return !g_edgeEnds;
}

void ScrollMapByKey(const tilePoint& direction, i32 squares)
{
    const i32 x = direction.m_x * squares;
    const i32 y = direction.m_y * squares;
    if (g_keyWay == 0 || !sameWay(g_key, x, y)) {
        g_key = startGlide(x, y, kKeyPeriod);
        g_keyWay = 0;
    }
    // Two steps at most wait, so that the map stops soon after the key. Only
    // whole ones are added, so that it stops on a square.
    if (g_keyWay <= ADV_TILE_SIZE)
        g_keyWay += ADV_TILE_SIZE;
}

void MoveMapsOn(heroWindow* top, bool held)
{
    if (!ScrollsByPixel())
        return;
    const message next = gpInputManager->PeekEvent();
    const bool rests = next.id == MESSAGE_NONE || next.id == MESSAGE_MOUSE_MOVE;
    if (isMap(top) && (rests || (g_keyWay > 0 && (next.id == MESSAGE_KEY_UP || isScrollKey(next)))))
        glideMap(held);
    else
        stopMap();
    if (TViewWorldWindow* world = dynamic_cast<TViewWorldWindow*>(top))
        glideWorld(*world, rests, held);
}
