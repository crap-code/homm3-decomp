#include "maplight.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "advmgr.h"
#include "atmosphere.h"
#include "csprite.h"
#include "game.h"
#include "hero.h"
#include "lightbatch.h"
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

// A figure on the map: 3 squares wide and 2 high, standing in the middle one
// of the lower row.
void castFigure(TShadowMask& mask, const CSprite& sprite, i32 sequence, i32 frame, i32 x, i32 y,
                bool flipped)
{
    mask.Lay(sprite, sequence, frame, x, y, flipped, 0.5f);
    const i32 ground = y + sprite.GetCroppedY(sequence, frame)
                     + sprite.GetCroppedHeight(sequence, frame) - 2;
    mask.Cast(sprite, sequence, frame, x, y, flipped, ground, LEAN, HEIGHT, config.mapShadow);
}

}

bool CastsShadows()
{
    return atmosphere::On() && config.mapShadow > 0 && !gbDrawingPuzzle && !gbAllBlack;
}

// An animated object casts the shadow of its first picture: beyond its own
// squares nothing is drawn again when it moves on.
void DrawShadows(i32 start_x, i32 start_y, i32 z, const RECT& part)
{
    static TShadowMask mask;
    advManager& adventure = *gpAdvManager;
    const SLimitData area(part.left, part.top + ADVENTURE_VIEW_TOP, part.right - 1,
                          part.bottom - 1 + ADVENTURE_VIEW_TOP);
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

    eachObject(left, top, right, bottom, z,
               [&](i32 index, const CObject& object, const CObjectType& type) {
        // What has no shadow of its own lies flat.
        if (type.IsUnderlay || type.ShadowMask.none() || !objectSeen(object, type))
            return;
        const CSprite* sprite = adventure.map->Sprites[object.TypeID];
        const i32 x = mapX + (object.x - type.Width + 1) * ADV_TILE_SIZE;
        const i32 y = mapY + (object.y - type.Height + 1) * ADV_TILE_SIZE;
        if (x - 4 * ADV_TILE_SIZE > area.iMaxX || y > area.iMaxY
            || x + type.Width * ADV_TILE_SIZE < area.iMinX
            || y + type.Height * ADV_TILE_SIZE < area.iMinY)
            return;
        const i32 frame = (object.frameOffset + adventure.animCtr) % sprite->GetNumFrames();
        if (index == adventure.monAttackObjIndex)
            mask.Lay(*adventure.monAttackSprites, 0,
                     adventure.monAttackSpriteIndex * 2 + adventure.monAttackFlip, x, y, false, 0.5f);
        else
            mask.Lay(*sprite, 0, frame, x, y, false, 0.5f);
        const i32 ground = y + sprite->GetCroppedY(0, 0) + sprite->GetCroppedHeight(0, 0) - 2;
        mask.Cast(*sprite, 0, 0, x, y, false, ground, LEAN, HEIGHT, config.mapShadow);
    });

    for (i32 y = std::max(0, top); y <= std::min(MAP_HEIGHT - 1, bottom); ++y) {
        for (i32 x = std::max(0, left); x <= std::min(MAP_WIDTH - 1, right); ++x) {
            NewmapCell& cell = *adventure.GetCell(x, y, z);
            if (!cell.is_trigger || cell.extraInfo == ~0U || !seen(x, y, z))
                continue;
            const i32 screenX = mapX + (x - 1) * ADV_TILE_SIZE;
            const i32 screenY = mapY + (y - 1) * ADV_TILE_SIZE;
            if (cell.type == HERO) {
                hero& who = *gpGame->GetHero(cell.GetHeroId());
                if (who.playerOwner < 0 || who.playerOwner >= kNumPlayers)
                    continue;
                const CSprite* sprite = who.flags & hero::HERO_FLAG_IN_BOAT
                    ? adventure.boatIcons[gpGame->GetHeroBoat(who.id, true)->type]
                    : adventure.cursorIcons[who.hero_class];
                const i32 sequence = who.GetStandSequence();
                castFigure(mask, *sprite, sequence,
                           adventure.animCtr % sprite->GetNumFrames(hs_stand_n), screenX, screenY,
                           who.GetHflip());
            } else if (cell.type == BOAT) {
                boat& ship = *gpGame->GetBoat(cell.extraInfo);
                const CSprite* sprite = adventure.boatIcons[ship.type];
                castFigure(mask, *sprite, ship.GetStandSequence(),
                           adventure.animCtr % sprite->GetNumFrames(hs_stand_n), screenX, screenY,
                           ship.GetHflip());
            }
        }
    }

    hero* const walking = gpGame->GetCurrHero();
    if (adventure.cursorVisible && bShowIt && !bSpecialHideCursor && walking) {
        const CSprite* sprite = walking->flags & hero::HERO_FLAG_IN_BOAT
            ? adventure.boatIcons[gpGame->GetHeroBoat(walking->id, true)->type]
            : adventure.cursorIcons[walking->hero_class];
        castFigure(mask, *sprite, adventure.cursorSequence, adventure.cursorFrameCount,
                   advManager::cursorDestX0() * ADV_TILE_SIZE + mapViewOrigin(),
                   advManager::CURSOR_DEST_Y0 * ADV_TILE_SIZE + ADVENTURE_VIEW_TOP,
                   walking->GetHflip());
    }
    mask.Blend(gpWindowManager->screenBitmap, SHADOW);
}

namespace {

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

const i32 MOST_SPOTS = 640;
const i32 MOST_COLUMNS = 72;
const i32 MOST_ROWS = 24;

// The map as it was drawn.
struct TMapView {
    bool any;
    bool fresh;
    i32 z;
    float left, top;            // the map's pixel at the screen's 0, 0
    i32 firstColumn, firstRow;  // the first square in known
    i32 columns, rows;
    bool known[MOST_ROWS][MOST_COLUMNS];
    i32 spots;
    i32 count[SPOT_KINDS];
    TSpot spot[MOST_SPOTS];
};
TMapView g_drawn;
TMapView g_shown;
// How far the picture went since the particles were last moved.
float g_movedX = 0;
float g_movedY = 0;
bool g_elsewhere = false;

void addSpot(ESpot kind, float x, float y, float radius = 0, float alpha = 0, u32 rgb = 0)
{
    if (g_drawn.spots == MOST_SPOTS)
        return;
    // The same place always has the same phase.
    const TSpot spot = { kind, x, y, radius, alpha, rgb, fmodf(x * 0.731f + y * 1.177f, 6.283f) };
    g_drawn.spot[g_drawn.spots++] = spot;
    ++g_drawn.count[kind];
}

void addObject(const CObject& object, const CObjectType& type)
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
        addSpot(SPOT_FIRE, doorX, doorY, 92, 0.42f, 0xff9038);
        break;
    case PILLAR_OF_FIRE:
        addSpot(SPOT_FIRE, x, bottom - 40, 120, 0.45f, 0xff7a28);
        break;
    case TOWN:
        addSpot(SPOT_FIRE, doorX, doorY - 8, 118, 0.34f, 0xffb058);
        break;
    case MINE:
    case GARRISON:
    case GARRISON2:
        addSpot(SPOT_LAMP, doorX, doorY - 8, 62, 0.22f, 0xffb868);
        break;
    case TAVERN:
        addSpot(SPOT_LAMP, doorX, doorY - 10, 74, 0.28f, 0xffb058);
        break;
    case LIGHTHOUSE:
        addSpot(SPOT_LAMP, x, bottom - height + 24, 110, 0.34f, 0xffe0a0);
        break;
    case FIERY_FIELDS:
        addSpot(SPOT_FIRE, x, y, width * 0.6f + 20, 0.24f, 0xff6020);
        break;
    case TERRAIN_LAVA_FLOW:
    case TERRAIN_LAVA_FLOW_2:
    case TERRAIN_LAVA_LAKE:
    case TERRAIN_LAVA_LAKE_2:
        addSpot(SPOT_FIRE, x, y, std::max<float>(width, height) * 0.6f + 34, 0.36f, 0xff5018);
        break;
    case TERRAIN_VOLCANO:
    case TERRAIN_VOLCANO_2:
        addSpot(SPOT_VOLCANO, x, bottom - height + 26, 104, 0.40f, 0xff5820);
        break;
    case TERRAIN_VOLCANIC_VENT:
    case TERRAIN_VOLCANIC_VENT_2:
        addSpot(SPOT_VENT, x, y, 44, 0.18f, 0xff6828);
        break;
    default:
        break;
    }
}

bool known(i32 column, i32 row)
{
    return column >= 0 && row >= 0 && column < g_shown.columns && row < g_shown.rows
        && g_shown.known[row][column];
}

float flicker(const TSpot& spot, float time)
{
    if (spot.kind == SPOT_LAMP)
        return 0.94f + 0.06f * sinf(time * 1.7f + spot.phase);
    return 0.86f + 0.09f * sinf(time * 7.3f + spot.phase) + 0.05f * sinf(time * 17.9f + spot.phase * 3);
}

// A pool of light on the ground, square by square, so that it fades before the
// unknown: a corner that touches a square nobody has seen stays dark.
void paintPool(TLightBatch& batch, const TSpot& spot, float alpha)
{
    const float size = static_cast<float>(ADV_TILE_SIZE);
    const float flat = spot.radius * 0.72f;
    const i32 left = static_cast<i32>(floorf((spot.x - spot.radius) / size));
    const i32 right = static_cast<i32>(floorf((spot.x + spot.radius) / size));
    const i32 top = static_cast<i32>(floorf((spot.y - flat) / size));
    const i32 bottom = static_cast<i32>(floorf((spot.y + flat) / size));
    const auto corner = [&](i32 column, i32 row) {
        const i32 c = column - g_shown.firstColumn;
        const i32 r = row - g_shown.firstRow;
        const bool lit = known(c, r) && known(c - 1, r) && known(c, r - 1) && known(c - 1, r - 1);
        const float x = static_cast<float>(column) * size;
        const float y = static_cast<float>(row) * size;
        platform::OverlayPoint point;
        point.x = x - g_shown.left;
        point.y = y - g_shown.top;
        point.u = (x - spot.x) / (2 * spot.radius) + 0.5f;
        point.v = (y - spot.y) / (2 * flat) + 0.5f;
        point.color = lightColor(spot.rgb, lit ? alpha : 0);
        return point;
    };
    for (i32 row = top; row <= bottom; ++row) {
        for (i32 column = left; column <= right; ++column) {
            const platform::OverlayPoint corners[4] = {
                corner(column, row), corner(column + 1, row),
                corner(column, row + 1), corner(column + 1, row + 1)
            };
            if ((corners[0].color | corners[1].color | corners[2].color | corners[3].color) >> 24)
                batch.Quad(corners);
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

// How many begin now, for a number that begin in a second.
i32 births(float each)
{
    const float whole = floorf(each);
    return static_cast<i32>(whole) + (atmosphere::Chance() < each - whole);
}

}

void MapDrawn()
{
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
        if (objectSeen(object, type))
            addObject(object, type);
    });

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
                addSpot(SPOT_EDGE, middleX, middleY);
            else if (shore)
                addSpot(SPOT_SHORE, middleX, middleY);
            else if (water)
                addSpot(SPOT_WATER, middleX, middleY);
            else if (gpAdvManager->GetCell(x, y, z)->GroundSet == eTerrainLava)
                addSpot(SPOT_LAVA, middleX, middleY);
        }
    }
}

void ScreenShown()
{
    if (!g_drawn.fresh)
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
    for (i32 i = rate(SPOT_FIRE, 1.6f, 20); i > 0; --i) {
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
        for (i32 i = births(std::min<float>(26.0f, 0.22f * static_cast<float>(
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

void PaintDusk(TLightBatch& batch, float strength)
{
    if (!g_shown.any || config.mapDusk <= 0)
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
        paintClouds(batch, strength, time);
    batch.Use(LIGHT_GLOW, platform::overlayAdds);
    const float light = strength * config.mapLight * (1 + 0.6f * config.mapDusk);
    for (i32 i = 0; i < g_shown.spots; ++i) {
        const TSpot& spot = g_shown.spot[i];
        const float x = spot.x - g_shown.left;
        const float y = spot.y - g_shown.top;
        switch (spot.kind) {
        case SPOT_LAVA:
            if (light > 0)
                batch.Glow(x, y, 50, 40, lightColor(0xff4810,
                           light * (0.075f + 0.035f * sinf(time * 0.9f + spot.phase))));
            break;
        case SPOT_SHORE:
            // The foam comes and goes along the shore like a wave.
            if (config.mapWater > 0) {
                const float wave = sinf(time * 1.3f + (spot.x + spot.y * 0.6f) * 0.021f);
                const float foam = wave > 0 ? wave * wave : 0;
                batch.Glow(x + 5 * sinf(spot.phase), y + 5 * cosf(spot.phase) - 2 * wave, 26, 15,
                           lightColor(0x9cd0e8, 0.17f * config.mapWater * strength * foam));
            }
            break;
        case SPOT_WATER:
        case SPOT_EDGE:
        case SPOT_KINDS:
            break;
        default:
            if (light > 0)
                paintPool(batch, spot, spot.alpha * light * flicker(spot, time));
            break;
        }
    }
}

}
