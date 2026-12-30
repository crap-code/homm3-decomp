#include "maplight.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "advmgr.h"
#include "layers.h"
#include "atmosphere.h"
#include "csprite.h"
#include "dayhour.h"
#include "game.h"
#include "hero.h"
#include "lightbatch.h"
#include "litground.h"
#include "mapcell.h"
#include "particles.h"
#include "shadowmask.h"
#include "wingraph.h"
#include "winmgr.h"

using atmosphere::config;

namespace map_light {

namespace {

// The map's own pictures have the sun at the lower right.
const float LEAN = -0.55f;
const float HEIGHT = 0.30f;
const u16 SHADOW = 0x0844;  // indigo, nearly black

// An object is up to 8 squares wide and 6 high, and its shadow reaches less
// than 4 squares to the left of it.
const i32 REACH_LEFT = 1;
const i32 REACH_RIGHT = 4;
const i32 REACH_UP = 1;
const i32 REACH_DOWN = 3;

bool seen(i32 x, i32 y, i32 z)
{
    return x >= 0 && y >= 0 && x < MAP_WIDTH && y < MAP_HEIGHT
        && (GetMapExtra(x, y, z) & giCurWatchPlayerBit);
}

bool objectSeen(const CObject& object, const CObjectType& type)
{
    for (i32 y = 0; y < type.Height; ++y)
        for (i32 x = 0; x < type.Width; ++x)
            if (seen(object.x - x, object.y - y, object.z))
                return true;
    return false;
}

// Goes over the objects that have a square in the part of the map, each once.
template <class TVisit>
void eachObject(i32 left, i32 top, i32 right, i32 bottom, i32 z, TVisit visit)
{
    static std::vector<u32> visited;
    static u32 round = 0;
    NewfullMap& map = *gpAdvManager->map;
    if (visited.size() < map.Objects.size())
        visited.resize(map.Objects.size(), 0);
    ++round;
    for (i32 y = std::max(0, top); y <= std::min(MAP_HEIGHT - 1, bottom); ++y) {
        for (i32 x = std::max(0, left); x <= std::min(MAP_WIDTH - 1, right); ++x) {
            const NewmapCell& cell = *gpAdvManager->GetCell(x, y, z);
            for (const NewmapCell::TObjectCell& part : cell.ObjectCellList) {
                if (visited[part.ObjectIndex] == round)
                    continue;
                visited[part.ObjectIndex] = round;
                const CObject& object = map.Objects[part.ObjectIndex];
                visit(part.ObjectIndex, object, map.ObjectTypes[object.TypeID]);
            }
        }
    }
}

enum ESpot {
    SPOT_FIRE,      // a flickering pool of light
    SPOT_LAMP,      // a steady one
    SPOT_VOLCANO,   // light, embers and smoke
    SPOT_VENT,      // smoke
    SPOT_LAVA,      // a square of the ground
    SPOT_SHORE,     // foam
    SPOT_WATER,     // glitter
    SPOT_EDGE,      // next to the unknown
    SPOT_KINDS
};

struct TSpot {
    ESpot kind;
    float x, y;     // pixels of the map
    float radius;
    float alpha;
    u32 rgb;
    float phase;
};

const u32 RGB_LAVA = 0xff5018;
const u32 RGB_FIELDS = 0xff6020;
const u32 RGB_LITH = 0x9098ff;
const u32 RGB_SPRING = 0x70c8ff;
const u32 RGB_SHRINE = 0xa8b8ff;
const u32 RGB_FAERIE = 0x98f0a0;

// The same place always has the same phase.
TSpot makeSpot(ESpot kind, float x, float y, float radius = 0, float alpha = 0, u32 rgb = 0)
{
    const TSpot spot = { kind, x, y, radius, alpha, rgb, fmodf(x * 0.731f + y * 1.177f, 6.283f) };
    return spot;
}

// The light of an object, if it has any.
bool lightOf(const CObject& object, const CObjectType& type, TSpot& spot)
{
    const float width = static_cast<float>(type.Width * ADV_TILE_SIZE);
    const float height = static_cast<float>(type.Height * ADV_TILE_SIZE);
    const float right = static_cast<float>((object.x + 1) * ADV_TILE_SIZE);
    const float bottom = static_cast<float>((object.y + 1) * ADV_TILE_SIZE);
    const float x = right - width / 2;
    const float y = bottom - height / 2;
    float doorX = x;
    float doorY = bottom - 12;
    if (type.TriggerMask.any()) {
        i32 column;
        i32 row;
        object.FindTrigger(column, row);
        doorX = static_cast<float>(column * ADV_TILE_SIZE + ADV_TILE_SIZE / 2);
        doorY = static_cast<float>(row * ADV_TILE_SIZE + ADV_TILE_SIZE / 2);
    }
    switch (type.Type) {
    case CAMPFIRE:
        spot = makeSpot(SPOT_FIRE, doorX, doorY, 92, 0.42f, 0xff9038);
        return true;
    case PILLAR_OF_FIRE:
        spot = makeSpot(SPOT_FIRE, x, bottom - 40, 120, 0.45f, 0xff7a28);
        return true;
    case TOWN:
        spot = makeSpot(SPOT_FIRE, doorX, doorY - 8, 118, 0.34f, 0xffb058);
        return true;
    case MINE:
    case GARRISON:
    case GARRISON2:
        spot = makeSpot(SPOT_LAMP, doorX, doorY - 8, 62, 0.22f, 0xffb868);
        return true;
    case TAVERN:
        spot = makeSpot(SPOT_LAMP, doorX, doorY - 10, 74, 0.28f, 0xffb058);
        return true;
    case LIGHTHOUSE:
        spot = makeSpot(SPOT_LAMP, x, bottom - height + 24, 110, 0.34f, 0xffe0a0);
        return true;
    case FIERY_FIELDS:
        spot = makeSpot(SPOT_FIRE, x, y, width * 0.6f + 20, 0.24f, RGB_FIELDS);
        return true;
    case TERRAIN_LAVA_FLOW:
    case TERRAIN_LAVA_FLOW_2:
    case TERRAIN_LAVA_LAKE:
    case TERRAIN_LAVA_LAKE_2:
        spot = makeSpot(SPOT_FIRE, x, y, std::max<float>(width, height) * 0.6f + 34, 0.36f, RGB_LAVA);
        return true;
    case TERRAIN_VOLCANO:
    case TERRAIN_VOLCANO_2:
        spot = makeSpot(SPOT_VOLCANO, x, bottom - height + 26, 104, 0.40f, 0xff5820);
        return true;
    case TERRAIN_VOLCANIC_VENT:
    case TERRAIN_VOLCANIC_VENT_2:
        spot = makeSpot(SPOT_VENT, x, y, 44, 0.18f, 0xff6828);
        return true;
    case LITH_ONEWAY_ENTRANCE:
    case LITH_ONEWAY_EXIT:
    case LITH_TWOWAY:
        spot = makeSpot(SPOT_LAMP, x, bottom - 26, 66, 0.30f, RGB_LITH);
        return true;
    case MAGIC_SPRING:
    case MAGIC_WELL:
    case FOUNTAIN_OF_YOUTH:
    case FOUNTAIN_OF_FORTUNE:
        spot = makeSpot(SPOT_LAMP, x, bottom - 20, 60, 0.24f, RGB_SPRING);
        return true;
    case SHRINE1:
    case SHRINE2:
    case SHRINE3:
    case GARDEN_OF_REVELATION:
    case MAGIC_SCHOOL:
        spot = makeSpot(SPOT_LAMP, doorX, doorY - 10, 58, 0.22f, RGB_SHRINE);
        return true;
    case FAERIE_RING:
    case WITCH_HUT:
        spot = makeSpot(SPOT_LAMP, x, bottom - 24, 62, 0.22f, RGB_FAERIE);
        return true;
    case UNDERGROUND_GATE:
    case ALTAR_OF_SACRIFICE:
        spot = makeSpot(SPOT_FIRE, doorX, doorY - 6, 70, 0.26f, 0xff9048);
        return true;
    case SANCTUARY:
    case TEMPLE:
    case STABLES:
    case TRADING_POST:
    case HILL_FORT:
    case WINDMILL:
    case WATER_WHEEL:
    case SEER:
    case HUT_OF_MAGI:
    case REFUGEE_CAMP:
    case MERC_CAMP:
    case CREATURE_GENERATOR_1:
    case CREATURE_GENERATOR_4:
        spot = makeSpot(SPOT_LAMP, doorX, doorY - 10, 54, 0.18f, 0xffc078);
        return true;
    default:
        return false;
    }
}

// Lava and magic shine by day as well, weakly.
const float BY_DAY = 0.35f;

bool burnsByDay(const TSpot& spot)
{
    if (spot.kind == SPOT_VOLCANO || spot.kind == SPOT_VENT)
        return true;
    switch (spot.rgb) {
    case RGB_LAVA:
    case RGB_FIELDS:
    case RGB_LITH:
    case RGB_SPRING:
    case RGB_SHRINE:
    case RGB_FAERIE:
        return true;
    default:
        return false;
    }
}

// A pool of light is flatter than wide.
const float POOL_FLAT = 0.72f;

// The fire that throws the shadow of a figure: the nearest one, if it is near
// enough. One alone, for many shadows are none.
struct TFire {
    TSpot spot;
    float awayX, awayY;     // from it to the feet, 1 long
    float share;            // less at the rim of its light
};

bool nearestFire(float x, float feet, i32 z, TFire& fire)
{
    const i32 REACH = 6;
    const i32 column = static_cast<i32>(x) / ADV_TILE_SIZE;
    const i32 row = static_cast<i32>(feet) / ADV_TILE_SIZE;
    float nearest = 1;
    eachObject(column - REACH, row - REACH, column + REACH, row + REACH, z,
               [&](i32, const CObject& object, const CObjectType& type) {
        TSpot spot;
        if (!lightOf(object, type, spot) || spot.kind != SPOT_FIRE || burnsByDay(spot)
            || !objectSeen(object, type))
            return;
        const float dx = x - spot.x;
        const float dy = feet - spot.y;
        const float flat = dy / POOL_FLAT;
        const float far = sqrtf(dx * dx + flat * flat) / spot.radius;
        if (far >= nearest)
            return;
        nearest = far;
        const float length = sqrtf(dx * dx + dy * dy * 1.96f);
        fire.spot = spot;
        fire.awayX = length < 4 ? 0 : dx / length;
        fire.awayY = length < 4 ? 1 : dy * 1.4f / length;
        fire.share = std::min<float>(1.0f, (1 - far) * 3);
    });
    return nearest < 1;
}

// Something of the map that stands on the ground, in pixels of the map.
struct TStanding {
    i32 index, x, y;
    const CSprite* sprite;
    bool still;             // its picture never changes
    SLimitData bounds;      // of the picture and its shadow

    bool operator==(const TStanding& other) const
    {
        return index == other.index && x == other.x && y == other.y && sprite == other.sprite
            && still == other.still;
    }
};

// The shadows of what stands still, kept for the next pictures: a map that
// scrolls shows nearly the same ones again. They are kept in blocks of the map:
//
//     what stands there now == what stood there ---> the block as it is
//                           \-> another object, or one newly seen or gone
//                                               ---> the block anew
//
// So nothing that changes the map has to tell.
struct TBlock {
    i32 x, y, z;            // in blocks; z is -1 for an unused one
    u32 used;               // the last picture that had it
    std::vector<TStanding> standing;
    TShadowMask mask;
};
const i32 BLOCK_SIZE = 4 * ADV_TILE_SIZE;
const size_t KEPT_BLOCKS = 256;     // of 16 KB; the largest screen shows about 130
std::vector<TBlock> g_blocks;
float g_blocksDark;                 // the strength that they were made with
u32 g_picture;

SLimitData blockArea(i32 x, i32 y)
{
    return SLimitData(x * BLOCK_SIZE, y * BLOCK_SIZE, (x + 1) * BLOCK_SIZE - 1,
                      (y + 1) * BLOCK_SIZE - 1);
}

// The block at this place, or the one that was not shown for the longest time.
TBlock& findBlock(i32 x, i32 y, i32 z)
{
    TBlock* oldest = nullptr;
    for (TBlock& block : g_blocks) {
        if (block.x == x && block.y == y && block.z == z)
            return block;
        if (!oldest || block.used < oldest->used)
            oldest = &block;
    }
    if (g_blocks.size() < KEPT_BLOCKS || oldest->used == g_picture) {
        g_blocks.emplace_back();
        oldest = &g_blocks.back();
    }
    oldest->z = -1;
    return *oldest;
}

const TShadowMask& keptShadows(i32 x, i32 y, i32 z, const std::vector<TStanding>& standing)
{
    // What is blurred reaches a pixel farther.
    const SLimitData inside = blockArea(x, y);
    const SLimitData area(inside.iMinX - 1, inside.iMinY - 1, inside.iMaxX + 1, inside.iMaxY + 1);
    static std::vector<TStanding> here;
    here.clear();
    for (const TStanding& at : standing)
        if (at.bounds.Intersects(area))
            here.push_back(at);
    TBlock& block = findBlock(x, y, z);
    block.used = g_picture;
    if (block.z == z && block.standing == here)
        return block.mask;
    block.x = x;
    block.y = y;
    block.z = z;
    block.standing = here;
    block.mask.Begin(area);
    for (const TStanding& at : here) {
        const i32 ground = at.y + at.sprite->GetCroppedY(0, 0) + at.sprite->GetCroppedHeight(0, 0) - 2;
        block.mask.Cast(*at.sprite, 0, 0, at.x, at.y, false, ground, LEAN, HEIGHT, config.mapShadow);
    }
    // Only what is cast: what is soft reaches a pixel farther, and a picture
    // that moves is drawn again only in its own squares.
    block.mask.Soften();
    for (const TStanding& at : here)
        if (at.still)
            block.mask.Lay(*at.sprite, 0, 0, at.x, at.y, false, 0.5f);
    return block.mask;
}

// A figure on the map: 3 squares wide and 2 high, standing in the middle one
// of the lower row.
struct TFigure {
    const CSprite* sprite;
    i32 sequence, frame;
    i32 x, y;               // pixels of the map
    bool flipped;
    bool isHero;

    float Middle() const { return static_cast<float>(x) + static_cast<float>(sprite->GetWidth()) / 2; }
    i32 Ground() const
    {
        return y + sprite->GetCroppedY(sequence, frame) + sprite->GetCroppedHeight(sequence, frame) - 2;
    }
};

// The heroes and boats in these squares that the player sees, and last the one
// that walks. The screen's place of the map's first pixel is mapX, mapY.
template <class TVisit>
void eachFigure(i32 left, i32 top, i32 right, i32 bottom, i32 z, i32 mapX, i32 mapY, TVisit visit)
{
    advManager& adventure = *gpAdvManager;
    for (i32 y = std::max(0, top); y <= std::min(MAP_HEIGHT - 1, bottom); ++y) {
        for (i32 x = std::max(0, left); x <= std::min(MAP_WIDTH - 1, right); ++x) {
            NewmapCell& cell = *adventure.GetCell(x, y, z);
            if (!cell.is_trigger || cell.extraInfo == ~0U || !seen(x, y, z))
                continue;
            const i32 figureX = (x - 1) * ADV_TILE_SIZE;
            const i32 figureY = (y - 1) * ADV_TILE_SIZE;
            if (cell.type == HERO) {
                hero& who = *gpGame->GetHero(cell.GetHeroId());
                if (who.playerOwner < 0 || who.playerOwner >= kNumPlayers)
                    continue;
                const CSprite* sprite = who.flags & hero::HERO_FLAG_IN_BOAT
                    ? adventure.boatIcons[gpGame->GetHeroBoat(who.id, true)->type]
                    : adventure.cursorIcons[who.hero_class];
                const i32 sequence = who.GetStandSequence();
                const TFigure figure = { sprite, sequence,
                                         adventure.animCtr % sprite->GetNumFrames(hs_stand_n),
                                         figureX, figureY, who.GetHflip(), true };
                visit(figure);
            } else if (cell.type == BOAT) {
                boat& ship = *gpGame->GetBoat(cell.extraInfo);
                const CSprite* sprite = adventure.boatIcons[ship.type];
                const TFigure figure = { sprite, ship.GetStandSequence(),
                                         adventure.animCtr % sprite->GetNumFrames(hs_stand_n),
                                         figureX, figureY, ship.GetHflip(), false };
                visit(figure);
            }
        }
    }

    hero* const walking = gpGame->GetCurrHero();
    if (adventure.cursorVisible && bShowIt && !bSpecialHideCursor && walking) {
        const CSprite* sprite = walking->flags & hero::HERO_FLAG_IN_BOAT
            ? adventure.boatIcons[gpGame->GetHeroBoat(walking->id, true)->type]
            : adventure.cursorIcons[walking->hero_class];
        const TFigure figure = { sprite, adventure.cursorSequence, adventure.cursorFrameCount,
                                 advManager::cursorDestX0() * ADV_TILE_SIZE + mapViewOrigin() - mapX,
                                 advManager::CURSOR_DEST_Y0 * ADV_TILE_SIZE + ADVENTURE_VIEW_TOP - mapY,
                                 walking->GetHflip(), true };
        visit(figure);
    }
}

void castFigure(TShadowMask& mask, const TFigure& figure, i32 mapX, i32 mapY)
{
    const i32 x = figure.x + mapX;
    const i32 y = figure.y + mapY;
    mask.Lay(*figure.sprite, figure.sequence, figure.frame, x, y, figure.flipped, 0.5f);
    mask.Cast(*figure.sprite, figure.sequence, figure.frame, x, y, figure.flipped,
              figure.Ground() + mapY, LEAN, HEIGHT, config.mapShadow);
}

}

bool CastsShadows()
{
    return atmosphere::On() && config.mapShadow > 0 && !gbDrawingPuzzle && !gbAllBlack;
}

void ForgetShadows()
{
    g_blocks.clear();
}

// An animated object casts the shadow of its first picture: beyond its own
// squares nothing is drawn again when it moves on.
void DrawShadows(i32 start_x, i32 start_y, i32 z, const RECT& part)
{
    static TShadowMask mask;
    advManager& adventure = *gpAdvManager;
    const SLimitData whole(part.left, part.top + ADVENTURE_VIEW_TOP, part.right - 1,
                           part.bottom - 1 + ADVENTURE_VIEW_TOP);
    // A pixel around it is known too, for soft edges.
    const SLimitData area(whole.iMinX - 1, whole.iMinY - 1, whole.iMaxX + 1, whole.iMaxY + 1);
    mask.Begin(area);
    // The screen's place of the map's first pixel.
    const i32 mapX = mapViewOrigin() + adventure.scrollX - start_x * ADV_TILE_SIZE;
    const i32 mapY = ADVENTURE_VIEW_TOP + adventure.scrollY - start_y * ADV_TILE_SIZE;
    // Rounded down, also left of the map.
    const auto square = [](i32 pixel) { return (pixel + 64 * ADV_TILE_SIZE) / ADV_TILE_SIZE - 64; };
    const i32 left = square(area.iMinX - mapX) - REACH_LEFT;
    const i32 right = square(area.iMaxX - mapX) + REACH_RIGHT;
    const i32 top = square(area.iMinY - mapY) - REACH_UP;
    const i32 bottom = square(area.iMaxY - mapY) + REACH_DOWN;

    // The blocks of the map in this part, and what stands in them or next to them.
    if (g_blocksDark != config.mapShadow)
        ForgetShadows();
    g_blocksDark = config.mapShadow;
    ++g_picture;
    const i32 firstX = std::max(0, whole.iMinX - mapX) / BLOCK_SIZE;
    const i32 firstY = std::max(0, whole.iMinY - mapY) / BLOCK_SIZE;
    const i32 endX = std::min(MAP_WIDTH * ADV_TILE_SIZE, whole.iMaxX - mapX + 1);
    const i32 endY = std::min(MAP_HEIGHT * ADV_TILE_SIZE, whole.iMaxY - mapY + 1);
    const i32 squares = BLOCK_SIZE / ADV_TILE_SIZE;
    const i32 lastX = (endX + BLOCK_SIZE - 1) / BLOCK_SIZE;
    const i32 lastY = (endY + BLOCK_SIZE - 1) / BLOCK_SIZE;
    static std::vector<TStanding> standing;
    standing.clear();
    eachObject(firstX * squares - 1 - REACH_LEFT, firstY * squares - 1 - REACH_UP,
               lastX * squares + REACH_RIGHT, lastY * squares + REACH_DOWN, z,
               [&](i32 index, const CObject& object, const CObjectType& type) {
        // What has no shadow of its own lies flat.
        if (type.IsUnderlay || type.ShadowMask.none() || !objectSeen(object, type))
            return;
        const CSprite* sprite = adventure.map->Sprites[object.TypeID];
        const i32 x = (object.x - type.Width + 1) * ADV_TILE_SIZE;
        const i32 y = (object.y - type.Height + 1) * ADV_TILE_SIZE;
        const i32 low = y + sprite->GetCroppedY(0, 0) + sprite->GetCroppedHeight(0, 0) - 2;
        SLimitData bounds = TShadowMask::Bounds(*sprite, 0, 0, x, y, false, low, LEAN, HEIGHT);
        bounds.iMinX = std::min(bounds.iMinX, x);
        bounds.iMinY = std::min(bounds.iMinY, y);
        bounds.iMaxX = std::max(bounds.iMaxX, x + sprite->GetWidth() - 1);
        bounds.iMaxY = std::max(bounds.iMaxY, y + sprite->GetHeight() - 1);
        const bool still = index != adventure.monAttackObjIndex && sprite->GetNumFrames() == 1;
        const TStanding stands = { index, x, y, sprite, still, bounds };
        standing.push_back(stands);
    });
    // In one order from everywhere.
    std::sort(standing.begin(), standing.end(),
              [](const TStanding& a, const TStanding& b) { return a.index < b.index; });
    for (i32 y = firstY; y < lastY; ++y)
        for (i32 x = firstX; x < lastX; ++x)
            mask.Paste(keptShadows(x, y, z, standing), blockArea(x, y), mapX, mapY);
    // What moves goes over them.
    for (const TStanding& at : standing) {
        if (at.still)
            continue;
        if (at.index == adventure.monAttackObjIndex)
            mask.Lay(*adventure.monAttackSprites, 0,
                     adventure.monAttackSpriteIndex * 2 + adventure.monAttackFlip, mapX + at.x,
                     mapY + at.y, false, 0.5f);
        else
            mask.Lay(*at.sprite, 0,
                     (adventure.map->Objects[at.index].frameOffset + adventure.animCtr)
                         % at.sprite->GetNumFrames(),
                     mapX + at.x, mapY + at.y, false, 0.5f);
    }

    eachFigure(left, top, right, bottom, z, mapX, mapY, [&](const TFigure& figure) {
        castFigure(mask, figure, mapX, mapY);
    });
    // The frame around the map is no ground.
    SLimitData ground(mapX, mapY, mapX + MAP_WIDTH * ADV_TILE_SIZE - 1,
                      mapY + MAP_HEIGHT * ADV_TILE_SIZE - 1);
    ground.Clip(whole);
    mask.Blend(gpWindowManager->screenBitmap, SHADOW, ground);
}

namespace {

const i32 MOST_SPOTS = 640;
const i32 MOST_COLUMNS = 72;
const i32 MOST_ROWS = 24;
const i32 DEEP = 3;

// The map as it was drawn.
struct TMapView {
    bool any;
    bool fresh;
    i32 z;
    float left, top;            // the map's pixel at the screen's 0, 0
    i32 firstColumn, firstRow;  // the first square in known
    i32 columns, rows;
    bool known[MOST_ROWS][MOST_COLUMNS];
    // How much of the water's surface shows; and how many squares it is to the
    // shore, up to DEEP.
    float open[MOST_ROWS][MOST_COLUMNS];
    u8 depth[MOST_ROWS][MOST_COLUMNS];
    i32 openSquares;
    i32 spots;
    i32 count[SPOT_KINDS];
    TSpot spot[MOST_SPOTS];
    TLitGround ground;
    // The shadows and rims of the heroes next to a fire, one after the other.
    struct TCast {
        TFire fire;
        size_t shades, rims, suns;  // where they end
    };
    std::vector<TCast> casts;
    std::vector<TLitGround::TShade> shades;
    std::vector<TLitGround::TShade> rims;
    std::vector<TLitGround::TShade> suns;   // their shadows in the picture
    // The outlines of the figures that sparks may fly past, a byte for a pixel.
    struct TOutline {
        i32 left, top, width, height;
        size_t first;           // in solid
    };
    std::vector<TOutline> outlines;
    std::vector<u8> solid;
};
TMapView g_drawn;
TMapView g_shown;
// How far the picture went since the particles were last moved.
float g_movedX = 0;
float g_movedY = 0;
bool g_elsewhere = false;

void addSpot(const TSpot& spot)
{
    if (g_drawn.spots == MOST_SPOTS)
        return;
    g_drawn.spot[g_drawn.spots++] = spot;
    ++g_drawn.count[spot.kind];
}

bool known(i32 column, i32 row)
{
    return column >= 0 && row >= 0 && column < g_shown.columns && row < g_shown.rows
        && g_shown.known[row][column];
}

u32 scaled(u32 rgb, float strength)
{
    const float by = std::max<float>(0.0f, std::min<float>(1.0f, strength));
    u32 result = 0;
    for (i32 shift = 0; shift < 24; shift += 8)
        result |= static_cast<u32>(static_cast<float>((rgb >> shift) & 0xff) * by) << shift;
    return result;
}

bool solidAt(float x, float y)
{
    const i32 mapX = static_cast<i32>(floorf(x + g_shown.left));
    const i32 mapY = static_cast<i32>(floorf(y + g_shown.top));
    for (const TMapView::TOutline& at : g_shown.outlines) {
        const i32 column = mapX - at.left;
        const i32 row = mapY - at.top;
        if (column >= 0 && row >= 0 && column < at.width && row < at.height
            && g_shown.solid[at.first + static_cast<size_t>(row) * at.width + column])
            return true;
    }
    return false;
}

float flicker(const TSpot& spot, float time)
{
    if (spot.kind == SPOT_LAMP)
        return 0.94f + 0.06f * sinf(time * 1.7f + spot.phase);
    return 0.86f + 0.09f * sinf(time * 7.3f + spot.phase) + 0.05f * sinf(time * 17.9f + spot.phase * 3);
}

// How much of a pool of light falls on each TLitGround::EPart, first of its
// colors and then of the glow in the air.
const float PART_LIGHT[2][TLitGround::PARTS] = {
    { 1, 0.5f, 0.28f, 0.6f },
    { 1, 0.35f, 0.17f, 0.45f }
};

// A pool of light on the ground, square by square, so that it fades before the
// unknown: a corner that touches a square nobody has seen stays dark. The
// squares at the rim end where the light does, and one that something stands in
// goes in pieces.
void paintPool(TLightBatch& batch, const TSpot& spot, float strength, bool multiplies)
{
    const float size = static_cast<float>(ADV_TILE_SIZE);
    const float flat = spot.radius * POOL_FLAT;
    const float spotLeft = spot.x - spot.radius;
    const float spotTop = spot.y - flat;
    const i32 left = static_cast<i32>(floorf(spotLeft / size));
    const i32 right = static_cast<i32>(floorf((spot.x + spot.radius) / size));
    const i32 top = static_cast<i32>(floorf(spotTop / size));
    const i32 bottom = static_cast<i32>(floorf((spot.y + flat) / size));
    const auto lit = [](i32 column, i32 row) {
        const i32 c = column - g_shown.firstColumn;
        const i32 r = row - g_shown.firstRow;
        return known(c, r) && known(c - 1, r) && known(c, r - 1) && known(c - 1, r - 1) ? 1.0f : 0.0f;
    };
    // All pieces of a part have one color where no unknown square is near.
    u32 colors[TLitGround::PARTS];
    for (i32 part = 0; part < TLitGround::PARTS; ++part) {
        const float here = strength * PART_LIGHT[multiplies ? 0 : 1][part];
        colors[part] = multiplies ? scaled(spot.rgb, here) : lightColor(spot.rgb, here);
    }
    const float perX = 1 / (2 * spot.radius);
    const float perY = 1 / (2 * flat);
    const auto plain = [&](float fromX, float fromY, float toX, float toY, u32 color) {
        fromX = fromX < spotLeft ? spotLeft : fromX;
        fromY = fromY < spotTop ? spotTop : fromY;
        toX = toX > spotLeft + 2 * spot.radius ? spotLeft + 2 * spot.radius : toX;
        toY = toY > spotTop + 2 * flat ? spotTop + 2 * flat : toY;
        if (fromX >= toX || fromY >= toY)
            return;
        const float x0 = fromX - g_shown.left;
        const float x1 = toX - g_shown.left;
        const float y0 = fromY - g_shown.top;
        const float y1 = toY - g_shown.top;
        const float u0 = (fromX - spotLeft) * perX;
        const float u1 = (toX - spotLeft) * perX;
        const float v0 = (fromY - spotTop) * perY;
        const float v1 = (toY - spotTop) * perY;
        const platform::OverlayPoint corners[4] = {
            { x0, y0, u0, v0, color }, { x1, y0, u1, v0, color },
            { x0, y1, u0, v1, color }, { x1, y1, u1, v1, color }
        };
        batch.Quad(corners);
    };
    for (i32 row = top; row <= bottom; ++row) {
        for (i32 column = left; column <= right; ++column) {
            const float cellX = static_cast<float>(column) * size;
            const float cellY = static_cast<float>(row) * size;
            const float light[4] = { lit(column, row), lit(column + 1, row),
                                     lit(column, row + 1), lit(column + 1, row + 1) };
            if (light[0] + light[1] + light[2] + light[3] <= 0)
                continue;
            const auto paint = [&](float fromX, float fromY, float toX, float toY, float share) {
                fromX = std::max<float>(fromX, spotLeft);
                fromY = std::max<float>(fromY, spotTop);
                toX = std::min<float>(toX, spot.x + spot.radius);
                toY = std::min<float>(toY, spot.y + flat);
                if (fromX >= toX || fromY >= toY)
                    return;
                platform::OverlayPoint corners[4];
                for (i32 i = 0; i < 4; ++i) {
                    const float x = i & 1 ? toX : fromX;
                    const float y = i & 2 ? toY : fromY;
                    const float along = (x - cellX) / size;
                    const float down = (y - cellY) / size;
                    const float here = strength * share
                        * ((light[0] * (1 - along) + light[1] * along) * (1 - down)
                           + (light[2] * (1 - along) + light[3] * along) * down);
                    corners[i].x = x - g_shown.left;
                    corners[i].y = y - g_shown.top;
                    corners[i].u = (x - spotLeft) / (2 * spot.radius);
                    corners[i].v = (y - spotTop) / (2 * flat);
                    corners[i].color = multiplies ? scaled(spot.rgb, here) : lightColor(spot.rgb, here);
                }
                batch.Quad(corners);
            };
            i32 count;
            const TLitGround::TPiece* const pieces = g_shown.ground.Pieces(
                column - g_shown.firstColumn, row - g_shown.firstRow, count);
            // At the faint rim nobody sees what stands in the light.
            const float asideX = std::max<float>(0.0f, fabsf(static_cast<float>(cellX + size / 2 - spot.x)) - size / 2);
            const float asideY = std::max<float>(0.0f, fabsf(static_cast<float>(cellY + size / 2 - spot.y)) - size / 2);
            const float nearX = asideX / spot.radius;
            const float nearY = asideY / flat;
            const bool rim = nearX * nearX + nearY * nearY > 0.7f;
            const bool allLit = light[0] + light[1] + light[2] + light[3] >= 4;
            if (!pieces || rim) {
                if (allLit)
                    plain(cellX, cellY, cellX + size, cellY + size,
                          colors[pieces ? TLitGround::PART_OBJECT : TLitGround::PART_GROUND]);
                else
                    paint(cellX, cellY, cellX + size, cellY + size, pieces ? 0.5f : 1.0f);
                continue;
            }
            if (allLit) {
                for (i32 i = 0; i < count; ++i)
                    plain(static_cast<float>(pieces[i].left), static_cast<float>(pieces[i].top),
                          static_cast<float>(pieces[i].right), static_cast<float>(pieces[i].bottom),
                          colors[pieces[i].part]);
                continue;
            }
            for (i32 i = 0; i < count; ++i)
                paint(static_cast<float>(pieces[i].left), static_cast<float>(pieces[i].top),
                      static_cast<float>(pieces[i].right), static_cast<float>(pieces[i].bottom),
                      PART_LIGHT[multiplies ? 0 : 1][pieces[i].part]);
        }
    }
}

// What the fires do to the heroes next to them.
void paintCasts(TLightBatch& batch, float strength, float time)
{
    const auto rect = [&batch](const TLitGround::TShade& at, u32 color) {
        const float left = static_cast<float>(at.left) - g_shown.left;
        const float top = static_cast<float>(at.y) - g_shown.top;
        batch.Rect(left, top, left + static_cast<float>(at.right - at.left), top + 1, color, color);
    };
    batch.Use(LIGHT_PLAIN, platform::overlayMultiplies);
    size_t i = 0;
    // The shadow of the sun gives way. It is in the picture, so the ground gets
    // back a part of what it took.
    for (const TMapView::TCast& cast : g_shown.casts) {
        for (; i < cast.suns; ++i) {
            const float took = std::min<float>(0.7f, static_cast<float>(g_shown.suns[i].level) / 255);
            const float left = 1 - 0.65f * strength * cast.fire.share;
            rect(g_shown.suns[i], scaled(0xffffff, (1 - took * left) / (1 - took) - 1));
        }
    }
    i = 0;
    for (const TMapView::TCast& cast : g_shown.casts) {
        const float dark = 0.7f * strength * cast.fire.share * (0.5f + 0.5f * flicker(cast.fire.spot, time));
        for (; i < cast.shades; ++i)
            rect(g_shown.shades[i], lightColor(0, dark * g_shown.shades[i].level / 255));
    }
    batch.Use(LIGHT_PLAIN, platform::overlayAdds);
    i = 0;
    for (const TMapView::TCast& cast : g_shown.casts) {
        const float light = 0.24f * strength * cast.fire.share * flicker(cast.fire.spot, time);
        for (; i < cast.rims; ++i)
            rect(g_shown.rims[i], lightColor(cast.fire.spot.rgb, light * g_shown.rims[i].level / 255));
    }
}

// The surface of the water: darker far from the shore, and two nets of light
// that move through each other. It fades toward land, toward ships and
// toward the unknown.
void paintWater(TLightBatch& batch, float strength, float time)
{
    if (!g_shown.openSquares)
        return;
    const float size = static_cast<float>(ADV_TILE_SIZE);
    const auto depthAt = [](i32 column, i32 row) {
        return std::min(std::min(g_shown.depth[row][column], g_shown.depth[row][column - 1]),
                        std::min(g_shown.depth[row - 1][column], g_shown.depth[row - 1][column - 1]));
    };
    const auto openAt = [](i32 column, i32 row) {
        return std::min(std::min(g_shown.open[row][column], g_shown.open[row][column - 1]),
                        std::min(g_shown.open[row - 1][column], g_shown.open[row - 1][column - 1]));
    };
    struct TNet {
        float scale, vx, vy, alpha;
        u32 rgb;
    };
    static const TNet nets[] = { { 1.0f / 118, 0.024f, 0.016f, 0.17f, 0x90d0ff },
                                 { 1.0f / 83, -0.029f, 0.019f, 0.13f, 0xb8e4ff } };
    for (i32 layer = -1; layer < 2; ++layer) {
        if (layer < 0)
            batch.Use(LIGHT_PLAIN, platform::overlayBlends);
        else
            batch.Use(LIGHT_WAVES, platform::overlayAdds);
        for (i32 row = 1; row + 1 < g_shown.rows; ++row) {
            for (i32 column = 1; column + 1 < g_shown.columns; ++column) {
                if (g_shown.open[row][column] <= 0)
                    continue;
                platform::OverlayPoint corners[4];
                bool any = false;
                for (i32 i = 0; i < 4; ++i) {
                    const i32 c = column + (i & 1);
                    const i32 r = row + (i >> 1);
                    const float x = static_cast<float>(g_shown.firstColumn + c) * size;
                    const float y = static_cast<float>(g_shown.firstRow + r) * size;
                    float alpha = 0;
                    corners[i].x = x - g_shown.left;
                    corners[i].y = y - g_shown.top;
                    corners[i].u = corners[i].v = 0;
                    if (layer < 0) {
                        if (openAt(c, r) > 0)
                            alpha = 0.10f * static_cast<float>(depthAt(c, r)) * strength;
                        corners[i].color = lightColor(0x061034, alpha);
                    } else {
                        const TNet& net = nets[layer];
                        alpha = net.alpha * strength * openAt(c, r)
                              * (depthAt(c, r) >= DEEP ? 0.75f : 1);
                        // A slow swell goes over it.
                        alpha *= 0.75f + 0.25f * sinf(x * 0.013f + y * 0.019f - time * 0.7f);
                        const float turns = 64;
                        corners[i].u = fmodf(x * net.scale + time * net.vx, turns);
                        corners[i].v = fmodf(y * net.scale * 1.5f + time * net.vy, turns);
                        corners[i].color = lightColor(net.rgb, alpha);
                    }
                    any = any || corners[i].color >> 24;
                }
                if (any)
                    batch.Quad(corners);
            }
        }
    }
}

// Two clouds go over the map, and begin anew far to the left of the view.
//
//     |<------------- PERIOD ------------->|
//     |  cloud ->     [ view ]             |
void paintClouds(TLightBatch& batch, float strength, float time)
{
    struct TCloud {
        float x, y, vx, vy, halfWidth, halfHeight;
    };
    static const TCloud clouds[] = {
        { 300, 200, 15, 5, 470, 290 }, { 1500, 900, 11, 3.5f, 380, 240 }
    };
    const float PERIOD_X = 2600;
    const float PERIOD_Y = 1700;
    batch.Use(LIGHT_CLOUD, platform::overlayBlends);
    for (const TCloud& cloud : clouds) {
        const auto wrap = [](float value, float period) {
            return value - floorf(value / period) * period;
        };
        const float x = wrap(cloud.x + cloud.vx * time - g_shown.left + 700, PERIOD_X) - 700;
        const float y = wrap(cloud.y + cloud.vy * time - g_shown.top + 500, PERIOD_Y) - 500;
        batch.Glow(x, y, cloud.halfWidth, cloud.halfHeight,
                   lightColor(0x0a0a24, config.mapClouds * strength));
    }
}

const TSpot* pick(ESpot kind)
{
    if (!g_shown.count[kind])
        return NULL;
    i32 left = static_cast<i32>(atmosphere::Chance() * static_cast<float>(g_shown.count[kind]));
    for (i32 i = 0; i < g_shown.spots; ++i)
        if (g_shown.spot[i].kind == kind && left-- <= 0)
            return &g_shown.spot[i];
    return NULL;
}

// A shore that the player has not seen makes no water shallow.
void noteWater(i32 z)
{
    g_drawn.openSquares = 0;
    for (i32 row = 0; row < g_drawn.rows; ++row) {
        for (i32 column = 0; column < g_drawn.columns; ++column) {
            g_drawn.open[row][column] = 0;
            g_drawn.depth[row][column] = DEEP;
            if (!g_drawn.known[row][column])
                continue;
            const NewmapCell& cell = *gpAdvManager->GetCell(g_drawn.firstColumn + column,
                                                           g_drawn.firstRow + row, z);
            if (cell.GroundSet != eTerrainWater) {
                g_drawn.depth[row][column] = 0;
            } else if (cell.type != HERO && cell.type != BOAT) {
                g_drawn.open[row][column] = cell.ObjectCellList.empty() ? 1.0f : 0.4f;
                ++g_drawn.openSquares;
            }
        }
    }
    for (i32 pass = 1; pass < DEEP && g_drawn.openSquares; ++pass) {
        for (i32 row = 1; row + 1 < g_drawn.rows; ++row) {
            for (i32 column = 1; column + 1 < g_drawn.columns; ++column) {
                u8& depth = g_drawn.depth[row][column];
                for (i32 dy = -1; dy <= 1; ++dy)
                    for (i32 dx = -1; dx <= 1; ++dx)
                        if (g_drawn.depth[row + dy][column + dx] == pass - 1 && depth > pass)
                            depth = static_cast<u8>(pass);
            }
        }
    }
}

bool isCreature(i32 type)
{
    return type == MONSTER || (type >= RANDOM_MONSTER && type <= RANDOM_MONSTER_4)
        || (type >= RANDOM_MONSTER_5 && type <= RANDOM_MONSTER_7);
}

struct TBody {
    i32 row;
    TFigure figure;
    TLitGround::EPart part;

    bool operator==(const TBody& other) const
    {
        const TFigure& a = figure;
        const TFigure& b = other.figure;
        return row == other.row && part == other.part && a.sprite == b.sprite
            && a.sequence == b.sequence && a.frame == b.frame && a.x == b.x && a.y == b.y
            && a.flipped == b.flipped && a.isHero == b.isHero;
    }
};

// What the last ground was made from. A map that scrolls shows the same one for
// some steps, until another row of squares comes in or a picture moves on.
struct TGroundFrom {
    i32 column, row, z;
    std::vector<TSpot> lights;
    std::vector<TBody> bodies;
};

// What stands in the light of the fires.
void noteGround(i32 z)
{
    static TGroundFrom from;
    static TGroundFrom last;
    from.column = g_drawn.firstColumn;
    from.row = g_drawn.firstRow;
    from.z = z;
    from.lights.clear();
    from.bodies.clear();
    const bool lamps = day_hour::Lamps(config.mapDusk) > 0 || day_hour::Lamps(config.mapDusk, true) > 0;
    for (i32 i = 0; i < g_drawn.spots && config.mapLight > 0; ++i)
        if (g_drawn.spot[i].kind <= SPOT_VENT && (lamps || burnsByDay(g_drawn.spot[i])))
            from.lights.push_back(g_drawn.spot[i]);
    const auto reached = [](const TFigure& figure) {
        const float left = static_cast<float>(figure.x);
        const float top = static_cast<float>(figure.y);
        const float right = left + static_cast<float>(figure.sprite->GetWidth());
        const float bottom = top + static_cast<float>(figure.sprite->GetHeight());
        // Whole squares of a pool count.
        const float more = static_cast<float>(ADV_TILE_SIZE);
        for (const TSpot& spot : from.lights) {
            const float wide = spot.radius + more;
            const float flat = spot.radius * POOL_FLAT + more;
            if (left < spot.x + wide && right > spot.x - wide && top < spot.y + flat
                && bottom > spot.y - flat)
                return true;
        }
        return false;
    };
    const advManager& adventure = *gpAdvManager;
    const i32 right = g_drawn.firstColumn + g_drawn.columns;
    const i32 bottom = g_drawn.firstRow + g_drawn.rows;
    if (!from.lights.empty())
        eachObject(g_drawn.firstColumn, g_drawn.firstRow, right + REACH_RIGHT, bottom + REACH_DOWN, z,
               [&](i32 index, const CObject& object, const CObjectType& type) {
        if (type.IsUnderlay || type.ShadowMask.none() || !objectSeen(object, type))
            return;
        const CSprite* sprite = adventure.map->Sprites[object.TypeID];
        // The outline of a windmill or a town hardly changes: its first picture
        // does, and what is known of its squares stays right.
        i32 frame = isCreature(type.Type) ? (object.frameOffset + adventure.animCtr) % sprite->GetNumFrames() : 0;
        if (index == adventure.monAttackObjIndex) {
            sprite = adventure.monAttackSprites;
            frame = adventure.monAttackSpriteIndex * 2 + adventure.monAttackFlip;
        }
        TSpot spot;
        const TBody body = {
            object.y,
            { sprite, 0, frame, (object.x - type.Width + 1) * ADV_TILE_SIZE,
              (object.y - type.Height + 1) * ADV_TILE_SIZE, false, false },
            lightOf(object, type, spot) ? TLitGround::PART_SOURCE
                : isCreature(type.Type) ? TLitGround::PART_FIGURE : TLitGround::PART_OBJECT
        };
        if (reached(body.figure))
            from.bodies.push_back(body);
    });
    const i32 mapX = -static_cast<i32>(g_drawn.left);
    const i32 mapY = -static_cast<i32>(g_drawn.top);
    if (!from.lights.empty())
        eachFigure(g_drawn.firstColumn, g_drawn.firstRow, right, bottom, z, mapX, mapY,
               [&](const TFigure& figure) {
        const TBody body = { figure.y / ADV_TILE_SIZE + 1, figure, TLitGround::PART_FIGURE };
        if (reached(figure))
            from.bodies.push_back(body);
    });
    std::stable_sort(from.bodies.begin(), from.bodies.end(),
                     [](const TBody& a, const TBody& b) { return a.row < b.row; });
    if (from.column == last.column && from.row == last.row && z == last.z && from.bodies == last.bodies
        && std::equal(from.lights.begin(), from.lights.end(), last.lights.begin(), last.lights.end(),
                      [](const TSpot& a, const TSpot& b) {
                          return a.x == b.x && a.y == b.y && a.radius == b.radius && a.rgb == b.rgb;
                      }))
        return;
    std::swap(from, last);

    g_drawn.casts.clear();
    g_drawn.shades.clear();
    g_drawn.rims.clear();
    g_drawn.suns.clear();
    const bool any = !last.lights.empty();
    g_drawn.ground.Begin(g_drawn.firstColumn, g_drawn.firstRow, any ? g_drawn.columns : 0,
                         any ? g_drawn.rows : 0, z);
    for (const TSpot& spot : last.lights) {
        const float flat = spot.radius * POOL_FLAT;
        g_drawn.ground.Reach(spot.x - spot.radius, spot.y - flat, spot.x + spot.radius, spot.y + flat);
    }
    static std::vector<TLitGround::TBody> stands;
    struct THeroFire {
        TFigure figure;
        TFire fire;
    };
    static std::vector<THeroFire> casts;
    stands.clear();
    casts.clear();
    for (const TBody& body : last.bodies) {
        const TFigure& figure = body.figure;
        const TLitGround::TBody at = { figure.sprite, figure.sequence, figure.frame, figure.x, figure.y,
                                       figure.flipped, body.part };
        stands.push_back(at);
        THeroFire hot;
        hot.figure = figure;
        if (!figure.isHero
            || !nearestFire(figure.Middle(), static_cast<float>(figure.Ground()), z, hot.fire))
            continue;
        casts.push_back(hot);
        g_drawn.ground.WillCast(at);
    }
    g_drawn.ground.Build(stands);
    for (const THeroFire& hot : casts) {
        const TFigure& figure = hot.figure;
        TMapView::TCast cast;
        cast.fire = hot.fire;
        g_drawn.ground.Cast(*figure.sprite, figure.sequence, figure.frame, figure.x, figure.y,
                            figure.flipped, cast.fire.awayX, cast.fire.awayY, g_drawn.shades, g_drawn.rims);
        cast.shades = g_drawn.shades.size();
        cast.rims = g_drawn.rims.size();
        if (config.mapShadow > 0)
            g_drawn.ground.Sun(*figure.sprite, figure.sequence, figure.frame, figure.x, figure.y,
                               figure.flipped, LEAN, HEIGHT, config.mapShadow, g_drawn.suns);
        cast.suns = g_drawn.suns.size();
        g_drawn.casts.push_back(cast);
    }
}

void addOutline(const TFigure& figure)
{
    // Embers rise about three squares.
    const float x = figure.Middle();
    const float y = static_cast<float>(figure.Ground());
    bool near = false;
    for (i32 i = 0; i < g_drawn.spots && !near; ++i) {
        const TSpot& spot = g_drawn.spot[i];
        near = (spot.kind == SPOT_FIRE || spot.kind == SPOT_VOLCANO || spot.kind == SPOT_LAVA)
            && fabs(x - spot.x) < spot.radius + 64 && y > spot.y - 150 && y < spot.y + 90;
    }
    if (!near)
        return;
    const CSpriteFrame& picture =
        *const_cast<CSprite*>(figure.sprite)->GetFrame(figure.sequence, figure.frame);
    const i32 width = picture.GetCroppedWidth();
    const TMapView::TOutline outline = {
        figure.flipped ? figure.x + figure.sprite->GetWidth() - picture.GetCroppedX() - width
                       : figure.x + picture.GetCroppedX(),
        figure.y + picture.GetCroppedY(), width, picture.GetCroppedHeight(), g_drawn.solid.size()
    };
    g_drawn.outlines.push_back(outline);
    g_drawn.solid.resize(outline.first + static_cast<size_t>(width) * outline.height, 0);
    CSpriteFrame::TSpan spans[64];
    for (i32 row = 0; row < outline.height; ++row) {
        u8* const to = &g_drawn.solid[outline.first + static_cast<size_t>(row) * width];
        const i32 count = picture.GetSpans(row, spans, 64);
        for (i32 i = 0; i < count; ++i)
            memset(to + (figure.flipped ? width - spans[i].end : spans[i].first), 1,
                   static_cast<size_t>(spans[i].end - spans[i].first));
    }
}

// Sparks fly by day as well, so this does not depend on the hour.
void noteOutlines(i32 z)
{
    g_drawn.outlines.clear();
    g_drawn.solid.clear();
    if (!g_drawn.count[SPOT_FIRE] && !g_drawn.count[SPOT_VOLCANO] && !g_drawn.count[SPOT_LAVA])
        return;
    const advManager& adventure = *gpAdvManager;
    const i32 right = g_drawn.firstColumn + g_drawn.columns;
    const i32 bottom = g_drawn.firstRow + g_drawn.rows;
    eachObject(g_drawn.firstColumn, g_drawn.firstRow, right, bottom, z,
               [&](i32 index, const CObject& object, const CObjectType& type) {
        if (!isCreature(type.Type) || !objectSeen(object, type))
            return;
        const bool attacks = index == adventure.monAttackObjIndex;
        const CSprite* sprite =
            attacks ? adventure.monAttackSprites : adventure.map->Sprites[object.TypeID];
        const TFigure figure = {
            sprite, 0,
            attacks ? adventure.monAttackSpriteIndex * 2 + adventure.monAttackFlip
                    : (object.frameOffset + adventure.animCtr) % sprite->GetNumFrames(),
            (object.x - type.Width + 1) * ADV_TILE_SIZE, (object.y - type.Height + 1) * ADV_TILE_SIZE,
            false, false
        };
        addOutline(figure);
    });
    eachFigure(g_drawn.firstColumn, g_drawn.firstRow, right, bottom, z, -static_cast<i32>(g_drawn.left),
               -static_cast<i32>(g_drawn.top), addOutline);
}

// How many begin now, for a number that begin in a second.
i32 births(float each)
{
    const float whole = floorf(each);
    return static_cast<i32>(whole) + (atmosphere::Chance() < each - whole);
}

}

void MapDrawn()
{
    if (!gbDrawingPuzzle)
        layers::PlaceDrawn(ATMOSPHERE_MAP, atmosphere::PlaceOf(ATMOSPHERE_MAP));
    if (!atmosphere::On() || gbDrawingPuzzle || !gpAdvManager || !gpAdvManager->map)
        return;
    const advManager& adventure = *gpAdvManager;
    const i32 originX = adventure.map_origin.x;
    const i32 originY = adventure.map_origin.y;
    const i32 z = adventure.map_origin.z;
    g_drawn.any = !gbAllBlack;
    g_drawn.fresh = true;
    g_drawn.z = z;
    g_drawn.left = static_cast<float>(originX * ADV_TILE_SIZE - adventure.scrollX - mapViewOrigin());
    g_drawn.top = static_cast<float>(originY * ADV_TILE_SIZE - adventure.scrollY - ADVENTURE_VIEW_TOP);
    g_drawn.firstColumn = originX - 2;
    g_drawn.firstRow = originY - 2;
    g_drawn.columns = std::min(MOST_COLUMNS, mapViewColumns() + 4);
    g_drawn.rows = std::min(MOST_ROWS, static_cast<i32>(ADV_TILE_ROWS) + 4);
    g_drawn.spots = 0;
    memset(g_drawn.count, 0, sizeof(g_drawn.count));
    if (!g_drawn.any)
        return;
    for (i32 row = 0; row < g_drawn.rows; ++row)
        for (i32 column = 0; column < g_drawn.columns; ++column)
            g_drawn.known[row][column] = seen(g_drawn.firstColumn + column, g_drawn.firstRow + row, z);

    eachObject(g_drawn.firstColumn - 1, g_drawn.firstRow - 1, g_drawn.firstColumn + g_drawn.columns,
               g_drawn.firstRow + g_drawn.rows, z,
               [](i32, const CObject& object, const CObjectType& type) {
        TSpot spot;
        if (objectSeen(object, type) && lightOf(object, type, spot))
            addSpot(spot);
    });
    noteGround(z);

    noteWater(z);
    for (i32 row = 1; row + 1 < g_drawn.rows; ++row) {
        for (i32 column = 1; column + 1 < g_drawn.columns; ++column) {
            if (!g_drawn.known[row][column])
                continue;
            const i32 x = g_drawn.firstColumn + column;
            const i32 y = g_drawn.firstRow + row;
            const float middleX = static_cast<float>(x * ADV_TILE_SIZE + ADV_TILE_SIZE / 2);
            const float middleY = static_cast<float>(y * ADV_TILE_SIZE + ADV_TILE_SIZE / 2);
            bool edge = false;
            bool shore = false;
            const bool water = gpAdvManager->GetCell(x, y, z)->GroundSet == eTerrainWater;
            for (i32 dy = -1; dy <= 1; ++dy) {
                for (i32 dx = -1; dx <= 1; ++dx) {
                    if (x + dx < 0 || y + dy < 0 || x + dx >= MAP_WIDTH || y + dy >= MAP_HEIGHT)
                        continue;
                    if (!g_drawn.known[row + dy][column + dx])
                        edge = true;
                    else if (water
                             && gpAdvManager->GetCell(x + dx, y + dy, z)->GroundSet != eTerrainWater)
                        shore = true;
                }
            }
            if (edge)
                addSpot(makeSpot(SPOT_EDGE, middleX, middleY));
            else if (shore)
                addSpot(makeSpot(SPOT_SHORE, middleX, middleY));
            else if (water)
                addSpot(makeSpot(SPOT_WATER, middleX, middleY));
            else if (gpAdvManager->GetCell(x, y, z)->GroundSet == eTerrainLava)
                addSpot(makeSpot(SPOT_LAVA, middleX, middleY));
        }
    }
    noteOutlines(z);
}

void ScreenShown(bool whole)
{
    if (!g_drawn.fresh)
        return;
    // A text or a button is shown before the map that has moved.
    if (!whole && g_shown.any
        && (g_shown.z != g_drawn.z || g_shown.left != g_drawn.left || g_shown.top != g_drawn.top))
        return;
    g_drawn.fresh = false;
    if (g_shown.z != g_drawn.z || !g_shown.any || !g_drawn.any) {
        g_elsewhere = true;
    } else {
        g_movedX += g_shown.left - g_drawn.left;
        g_movedY += g_shown.top - g_drawn.top;
    }
    g_shown = g_drawn;
}

void Emit(TParticles& particles, float seconds)
{
    // Another place, not another part of the same one.
    if (g_elsewhere || fabsf(g_movedX) > 400 || fabsf(g_movedY) > 400)
        particles.Clear();
    else if (g_movedX != 0 || g_movedY != 0)
        particles.Move(g_movedX, g_movedY);
    g_movedX = g_movedY = 0;
    g_elsewhere = false;
    if (!g_shown.any)
        return;

    using atmosphere::Between;
    const float often = config.particles * seconds;
    const auto rate = [often](ESpot kind, float each, float most) {
        return births(std::min<float>(most, each * static_cast<float>(g_shown.count[kind])) * often);
    };
    for (i32 i = rate(SPOT_FIRE, 0.4f + 1.2f * day_hour::Lamps(config.mapDusk), 20); i > 0; --i) {
        const TSpot& at = *pick(SPOT_FIRE);
        particles.Add(PARTICLE_EMBER, at.x - g_shown.left + Between(-0.2f, 0.2f) * at.radius,
                      at.y - g_shown.top + Between(-10, 4), Between(-5, 5), Between(-34, -16),
                      Between(1.1f, 2.0f), 0xff8c30, 0.85f, Between(1.0f, 2.0f));
    }
    for (i32 i = rate(SPOT_LAVA, 0.12f, 12); i > 0; --i) {
        const TSpot& at = *pick(SPOT_LAVA);
        particles.Add(PARTICLE_EMBER, at.x - g_shown.left + Between(-16, 16),
                      at.y - g_shown.top + Between(-16, 16), Between(-6, 6), Between(-26, -10),
                      Between(1.0f, 1.8f), 0xff6a20, 0.8f, Between(1.4f, 2.8f));
    }
    if (config.mapWater > 0) {
        const float shine = config.mapWater;
        for (i32 i = births(std::min<float>(34.0f, 0.30f * static_cast<float>(
                 g_shown.count[SPOT_WATER] + g_shown.count[SPOT_SHORE])) * often * shine); i > 0; --i) {
            const TSpot* at = pick(atmosphere::Chance() < 0.6f ? SPOT_WATER : SPOT_SHORE);
            if (!at)
                continue;
            particles.Add(PARTICLE_GLINT, at->x - g_shown.left + Between(-16, 16),
                          at->y - g_shown.top + Between(-16, 16), 0, 0, Between(1.0f, 1.9f), 0xc8e8ff,
                          0.6f, Between(0.5f, 1.1f));
        }
    }
    if (config.mapSmoke <= 0)
        return;
    const auto smoke = [&](ESpot kind, float each, float most, float size, u32 rgb, float alpha,
                           float rise) {
        for (i32 i = rate(kind, each, most); i > 0; --i) {
            const TSpot& at = *pick(kind);
            particles.Add(PARTICLE_SMOKE, at.x - g_shown.left + Between(-8, 8),
                          at.y - g_shown.top + Between(-6, 6), Between(3, 11), -rise * Between(0.6f, 1),
                          size * Between(0.8f, 1.3f), rgb,
                          std::min<float>(0.7f, alpha * config.mapSmoke), Between(3, 5));
        }
    };
    smoke(SPOT_VOLCANO, 2.2f, 12, 15, 0x2c2830, 0.5f, 20);
    smoke(SPOT_VENT, 1.2f, 10, 9, 0x58545c, 0.4f, 15);
    smoke(SPOT_LAVA, 0.03f, 4, 14, 0x2a2428, 0.26f, 11);
    smoke(SPOT_EDGE, 0.11f, 9, 25, 0x8890ac, 0.26f, 2);
    for (i32 i = rate(SPOT_VOLCANO, 2.5f, 12); i > 0; --i) {
        const TSpot& at = *pick(SPOT_VOLCANO);
        particles.Add(PARTICLE_EMBER, at.x - g_shown.left + Between(-10, 10), at.y - g_shown.top,
                      Between(-14, 14), Between(-48, -22), Between(1.2f, 2.2f), 0xff7a28, 0.9f,
                      Between(1.0f, 2.2f));
    }
}

float Behind(float x, float y, float radius)
{
    if (!g_shown.any || g_shown.outlines.empty())
        return 0;
    if (solidAt(x, y))
        return 1;
    return 0.25f * static_cast<float>(solidAt(x - radius, y) + solidAt(x + radius, y)
                                      + solidAt(x, y - radius) + solidAt(x, y + radius));
}

bool Underground()
{
    return g_shown.any && g_shown.z;
}

void PaintDusk(TLightBatch& batch, float strength)
{
    if (!g_shown.any)
        return;
    if (day_hour::Moves()) {
        day_hour::Paint(batch, static_cast<float>(mapViewLeft()), ADVENTURE_VIEW_TOP,
                        static_cast<float>(mapViewRight()), ADVENTURE_VIEW_BOTTOM, strength);
        return;
    }
    if (config.mapDusk <= 0)
        return;
    const float dusk = strength * config.mapDusk;
    const auto part = [dusk](float full) {
        return static_cast<u32>(255 * (1 - (1 - full) * dusk) + 0.5f);
    };
    const u32 evening = part(0.50f) << 16 | part(0.55f) << 8 | part(0.82f);
    batch.Use(LIGHT_PLAIN, platform::overlayMultiplies);
    batch.Rect(static_cast<float>(mapViewLeft()), ADVENTURE_VIEW_TOP,
               static_cast<float>(mapViewRight()), ADVENTURE_VIEW_BOTTOM,
               lightColor(evening, 1), lightColor(evening, 1));
}

void Paint(TLightBatch& batch, float strength, u32 now)
{
    if (!g_shown.any)
        return;
    // Starts again after some hours, before a float gets coarse.
    const float time = static_cast<float>(now % 14400000) / 1000;
    if (config.mapClouds > 0 && g_shown.z == 0)
        paintClouds(batch, strength * (1 - 0.7f * day_hour::Night(0)), time);
    if (config.mapWater > 0)
        paintWater(batch, strength * std::min<float>(1.5f, config.mapWater), time);
    batch.Use(LIGHT_GLOW, platform::overlayAdds);
    // By day a fire burns, but lights nothing.
    const float lamps = day_hour::Lamps(config.mapDusk);
    const float light = strength * config.mapLight * 1.6f;
    const float dayLight = std::max(lamps, BY_DAY);
    for (i32 i = 0; i < g_shown.spots; ++i) {
        const TSpot& spot = g_shown.spot[i];
        const float x = spot.x - g_shown.left;
        const float y = spot.y - g_shown.top;
        switch (spot.kind) {
        case SPOT_LAVA:
            if (light > 0)
                batch.Glow(x, y, 50, 40, lightColor(0xff4810,
                           light * dayLight * (0.075f + 0.035f * sinf(time * 0.9f + spot.phase))));
            break;
        case SPOT_SHORE:
            // The foam comes and goes along the shore like a wave.
            if (config.mapWater > 0) {
                const float wave = sinf(time * 1.3f + (spot.x + spot.y * 0.6f) * 0.021f);
                const float foam = wave > 0 ? wave * wave : 0;
                batch.Glow(x + 5 * sinf(spot.phase), y + 9 * cosf(spot.phase) - 2 * wave, 34, 6,
                           lightColor(0x9cd0e8, 0.20f * config.mapWater * strength * foam));
            }
            break;
        case SPOT_WATER:
        case SPOT_EDGE:
        case SPOT_KINDS:
            break;
        default:
            break;
        }
    }
    if (light <= 0)
        return;
    // Light brings out the colors of the ground; a little of it hangs in the air.
    for (i32 pass = 0; pass < 2; ++pass) {
        const bool multiplies = pass == 0;
        batch.Use(multiplies ? LIGHT_POOL : LIGHT_GLOW,
                  multiplies ? platform::overlayMultiplies : platform::overlayAdds);
        for (i32 i = 0; i < g_shown.spots; ++i) {
            const TSpot& spot = g_shown.spot[i];
            if (spot.kind > SPOT_VENT)
                continue;
            const float here = light * (burnsByDay(spot) ? dayLight : lamps);
            if (here > 0)
                paintPool(batch, spot, spot.alpha * here * flicker(spot, time) * (multiplies ? 1.25f : 0.36f),
                          multiplies);
        }
    }
    if (lamps > 0)
        paintCasts(batch, std::min<float>(1.0f, strength * lamps * std::min<float>(1.0f, config.mapLight)), time);
}

}
