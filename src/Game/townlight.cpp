#include "townlight.h"

#include <math.h>

#include <algorithm>

#include "Platform/Overlay.h"
#include "layers.h"

#include "atmosphere.h"
#include "bitmap16.h"
#include "dayhour.h"
#include "lightbatch.h"
#include "mousemgr.h"
#include "particles.h"
#include "town.h"
#include "townmgr.h"
#include "winmgr.h"

using atmosphere::config;

extern u8 hordeDwelling[kNumTownTypes][2];
extern u8 hordeDwelling2[kNumTownTypes][2];

namespace town_light {

namespace {

// Pixels between the middle and either end for a layer of 1.
const float TRAVEL_X = 8;
const float TRAVEL_Y = 4;

enum ELayer { LAYER_SKY, LAYER_FAR, LAYER_MIDDLE, LAYER_NEAR, LAYERS };
const float g_follows[LAYERS] = { 0.1f, 0.25f, 0.45f, 0.6f };

// Where the view is, from -1 to 1, on its way to the pointer.
float g_viewX = 0;
float g_viewY = 0;
u32 g_followedAt = 0;

i32 shiftOf(ELayer layer, float view, float travel)
{
    return static_cast<i32>(floorf(-view * travel * config.townParallax * g_follows[layer] + 0.5f));
}

// Parts of one building, which have to stay together.
i32 baseOf(i32 id, TTownType town)
{
    if (id >= DWELLING_0_UPG_ID && id <= DWELLING_6_UPG_ID)
        return id - DWELLING_0_UPG_ID + DWELLING_0_ID;
    if (id >= MAGE_GUILD_ID && id <= MAGE_GUILD5_ID)
        return MAGE_GUILD_ID;
    if (id >= CASTLE_FORT_ID && id <= CASTLE_CASTLE_ID)
        return CASTLE_FORT_ID;
    if (id >= HALL_VILLAGE_ID && id <= HALL_CAPITOL_ID)
        return HALL_VILLAGE_ID;
    switch (id) {
    case MARKETPLACE_SILO_ID:
        return MARKETPLACE_ID;
    case DOCK_WITH_BOAT_ID:
        return DOCK_ID;
    case HORDE_ID:
    case HORDE_UPG_ID:
        return DWELLING_0_ID + hordeDwelling[town][0];
    case HORDE_2_ID:
    case HORDE_2_UPG_ID:
        return DWELLING_0_ID + hordeDwelling2[town][0];
    default:
        return id;
    }
}

const townObject* findObject(i32 id)
{
    for (i32 i = 0; i < gpTownManager->numObjects; ++i)
        if (gpTownManager->objects[i]->objId == id)
            return gpTownManager->objects[i];
    return NULL;
}

// What stands lower in the picture is nearer.
ELayer layerOf(const townObject& object)
{
    const townObject* base = findObject(baseOf(object.objId, gpTownManager->currTown->GetTownType()));
    if (!base)
        base = &object;
    const i32 ground = base->y + base->h;
    return ground < 190 ? LAYER_FAR : ground < 315 ? LAYER_MIDDLE : LAYER_NEAR;
}

struct TWindow {
    float x, y;
    float size;
    float phase;
};
const i32 MOST_WINDOWS = 72;

struct TTownView {
    TTownType town;
    u64 buildings;
    i32 windows;
    TWindow window[MOST_WINDOWS];
    bool guild;
    float guildX, guildY;
    i32 chimneys;
    float chimneyX[2], chimneyY[2];
};
TTownView g_town = { eTownNeutral, 0, 0, {}, false, 0, 0, 0, {}, {} };

// Windows and torches are small, warm and brighter than what is around them:
//
//     . . . . .        o  a warm pixel
//     . o o . .        a square with a few of them that lies in the
//     . o o . .        dark is a light; a golden roof has too many,
//     . . . . .        and a sunlit wall has no dark around it
void findWindows()
{
    const i32 SQUARE = 8;
    const i32 COLUMNS = SCREEN_WIDTH / SQUARE;
    const i32 ROWS = TOWN_VIEW_HEIGHT / SQUARE;
    static u8 warm[ROWS][COLUMNS];
    static u8 bright[ROWS][COLUMNS];
    for (i32 row = 0; row < ROWS; ++row) {
        for (i32 column = 0; column < COLUMNS; ++column) {
            i32 count = 0;
            i32 sum = 0;
            for (i32 y = 0; y < SQUARE; ++y) {
                const u16* const pixels =
                    gpWindowManager->screenBitmap->GetMap(column * SQUARE, row * SQUARE + y);
                for (i32 x = 0; x < SQUARE; ++x) {
                    const i32 red = (pixels[x] >> 11) * 8;
                    const i32 green = ((pixels[x] >> 5) & 63) * 4;
                    const i32 blue = (pixels[x] & 31) * 8;
                    sum += (red + 2 * green + blue) / 4;
                    count += red >= 208 && green >= 120 && blue <= 136 && red - blue >= 112
                          && red >= green;
                }
            }
            warm[row][column] = static_cast<u8>(count);
            bright[row][column] = static_cast<u8>(sum / (SQUARE * SQUARE));
        }
    }
    g_town.windows = 0;
    for (i32 row = 1; row + 1 < ROWS; ++row) {
        for (i32 column = 1; column + 1 < COLUMNS; ++column) {
            const i32 own = warm[row][column];
            if (own < 5)
                continue;
            i32 around = 0;
            i32 light = 0;
            bool best = true;
            for (i32 dy = -1; dy <= 1; ++dy) {
                for (i32 dx = -1; dx <= 1; ++dx) {
                    const i32 other = warm[row + dy][column + dx];
                    around += other;
                    light += bright[row + dy][column + dx];
                    // Of two neighbors that are the same, the first one.
                    if (other > own || (other == own && (dy < 0 || (!dy && dx < 0))))
                        best = false;
                }
            }
            if (!best || around > 130 || light / 9 > 104 || g_town.windows == MOST_WINDOWS)
                continue;
            TWindow& window = g_town.window[g_town.windows++];
            window.x = static_cast<float>(column * SQUARE + SQUARE / 2);
            window.y = static_cast<float>(row * SQUARE + SQUARE / 2);
            window.size = 15 + sqrtf(static_cast<float>(around)) * 2.2f;
            window.phase = fmodf(window.x * 0.731f + window.y * 1.177f, 6.283f);
        }
    }
}

// What is in the air of a town, and the color of its light.
struct TTownAir {
    EParticle kind;
    float each;         // in a second
    float vx, vy;
    float size;
    u32 rgb;
    float alpha;
    float life;
    u32 rays;           // 0 for a town without a sun
    u32 mist;           // 0 for none
};
const TTownAir g_air[kNumTownTypes] = {
    { PARTICLE_DUST, 4, 6, -3, 1.5f, 0xffe8b0, 0.42f, 8, 0xffecb8, 0 },           // Castle
    { PARTICLE_FIREFLY, 4, 3, -3, 1.9f, 0xd8ff70, 0.62f, 8, 0xf4ffc0, 0 },        // Rampart
    { PARTICLE_SNOW, 13, 15, 32, 1.9f, 0xf0f6ff, 0.62f, 11, 0xdcecff, 0 },        // Tower
    { PARTICLE_EMBER, 10, 5, -28, 1.8f, 0xff7424, 0.80f, 6, 0xff8850, 0x2c2024 }, // Inferno
    { PARTICLE_ASH, 6, 7, 13, 1.6f, 0x9a90b0, 0.42f, 10, 0xb0a8e0, 0x7c78a0 },    // Necropolis
    { PARTICLE_DUST, 5, 3, -5, 1.6f, 0xb898ff, 0.45f, 8, 0, 0x4a4468 },           // Dungeon
    { PARTICLE_DUST, 7, 20, -2, 1.6f, 0xffd090, 0.45f, 7, 0xffd8a0, 0 },          // Stronghold
    { PARTICLE_FIREFLY, 4, 2, -3, 1.9f, 0xb0ff90, 0.58f, 8, 0xe8ffc8, 0x90a898 }, // Fortress
    { PARTICLE_DUST, 7, 4, -8, 1.8f, 0xc8e0ff, 0.55f, 7, 0xe0e8ff, 0 }            // Conflux
};

const TTownAir* air()
{
    return g_town.town >= 0 && g_town.town < kNumTownTypes ? &g_air[g_town.town] : NULL;
}

i32 births(float each)
{
    const float whole = floorf(each);
    return static_cast<i32>(whole) + (atmosphere::Chance() < each - whole);
}

}

bool Follow()
{
    float toX = 0;
    float toY = 0;
    if (atmosphere::On() && config.townParallax > 0) {
        i32 x;
        i32 y;
        gpMouseManager->MouseCoords(x, y);
        toX = static_cast<float>(x) / (SCREEN_WIDTH / 2) - 1;
        toY = static_cast<float>(y) / (TOWN_VIEW_HEIGHT / 2) - 1;
        toX = std::max<float>(-1.0f, std::min<float>(1.0f, toX));
        toY = std::max<float>(-1.0f, std::min<float>(1.0f, toY));
    }
    const u32 now = platform::overlayClock();
    const float seconds = std::min<float>(static_cast<float>(now - g_followedAt) / 1000, 0.1f);
    if (seconds < 0.012f)
        return false;
    g_followedAt = now;
    i32 before[2 * LAYERS];
    for (i32 layer = 0; layer < LAYERS; ++layer) {
        before[2 * layer] = shiftOf(static_cast<ELayer>(layer), g_viewX, TRAVEL_X);
        before[2 * layer + 1] = shiftOf(static_cast<ELayer>(layer), g_viewY, TRAVEL_Y);
    }
    const float share = 1 - expf(-seconds * 5);
    g_viewX += (toX - g_viewX) * share;
    g_viewY += (toY - g_viewY) * share;
    for (i32 layer = 0; layer < LAYERS; ++layer)
        if (before[2 * layer] != shiftOf(static_cast<ELayer>(layer), g_viewX, TRAVEL_X)
            || before[2 * layer + 1] != shiftOf(static_cast<ELayer>(layer), g_viewY, TRAVEL_Y))
            return true;
    return false;
}

void Settle()
{
    g_viewX = g_viewY = 0;
}

void PanoramaShift(i32& x, i32& y)
{
    x = shiftOf(LAYER_SKY, g_viewX, TRAVEL_X);
    y = shiftOf(LAYER_SKY, g_viewY, TRAVEL_Y);
}

void ShiftOf(const townObject& object, i32& x, i32& y)
{
    const ELayer layer = layerOf(object);
    x = shiftOf(layer, g_viewX, TRAVEL_X);
    y = shiftOf(layer, g_viewY, TRAVEL_Y);
}

void TownDrawn()
{
    layers::PlaceDrawn(ATMOSPHERE_TOWN, atmosphere::PlaceOf(ATMOSPHERE_TOWN));
    if (!atmosphere::On())
        return;
    const TTownType town = gpTownManager->currTown->GetTownType();
    u64 buildings = 0;
    for (i32 i = 0; i < gpTownManager->numObjects; ++i)
        if (gpTownManager->objects[i]->visible)
            buildings |= static_cast<u64>(1) << gpTownManager->objects[i]->objId;
    if (town == g_town.town && buildings == g_town.buildings)
        return;
    g_town.town = town;
    g_town.buildings = buildings;
    findWindows();

    g_town.guild = false;
    for (i32 id = MAGE_GUILD5_ID; id >= MAGE_GUILD_ID && !g_town.guild; --id) {
        const townObject* guild = findObject(id);
        if (guild && guild->visible) {
            g_town.guild = true;
            g_town.guildX = static_cast<float>(guild->x) + static_cast<float>(guild->w) / 2;
            g_town.guildY = static_cast<float>(guild->y) + static_cast<float>(guild->h) * 0.3f;
        }
    }
    g_town.chimneys = 0;
    for (const i32 id : { static_cast<i32>(BLACKSMITH_ID), static_cast<i32>(TAVERN_ID) }) {
        const townObject* house = findObject(id);
        if (!house || !house->visible)
            continue;
        g_town.chimneyX[g_town.chimneys] =
            static_cast<float>(house->x) + static_cast<float>(house->w) * 0.55f;
        g_town.chimneyY[g_town.chimneys++] = static_cast<float>(house->y) + 6;
    }
}

void Emit(TParticles& particles, float seconds)
{
    const TTownAir* const in = air();
    if (!in)
        return;
    using atmosphere::Between;
    const float often = config.particles * seconds;
    for (i32 i = births(in->each * often); i > 0; --i) {
        // Falling things come from above, rising ones from below.
        const float y = in->vy > 8 ? Between(-20, TOWN_VIEW_HEIGHT * 0.75f)
                                   : Between(TOWN_VIEW_HEIGHT * 0.3f, TOWN_VIEW_HEIGHT + 10.0f);
        const float near_ = Between(0.5f, 1.3f);
        particles.Add(in->kind, Between(-40, SCREEN_WIDTH + 10.0f), y, in->vx * near_, in->vy * near_,
                      in->size * near_, in->rgb, in->alpha, in->life * Between(0.6f, 1.1f), near_);
    }
    if (in->mist) {
        for (i32 i = births(1.3f * often); i > 0; --i)
            particles.Add(PARTICLE_SMOKE, Between(-30, SCREEN_WIDTH), Between(TOWN_VIEW_HEIGHT * 0.6f,
                          TOWN_VIEW_HEIGHT), Between(5, 13), Between(-3, 0), Between(42, 74), in->mist,
                          0.17f, Between(6, 9));
    }
    for (i32 i = 0; i < g_town.chimneys; ++i)
        if (births(1.5f * often))
            particles.Add(PARTICLE_SMOKE, g_town.chimneyX[i], g_town.chimneyY[i], Between(4, 9),
                          Between(-17, -10), Between(4.5f, 7), 0x9a98a2, 0.32f, Between(2.5f, 4), 0.45f);
    if (g_town.guild && config.townLight > 0)
        for (i32 i = births(1.6f * often); i > 0; --i)
            particles.Add(PARTICLE_FIREFLY, g_town.guildX + Between(-24, 24),
                          g_town.guildY + Between(-24, 30), Between(-3, 3), Between(-9, -3), 1.6f,
                          0x9c84ff, 0.75f, Between(2, 4), 0.45f);
}

void ParticleShift(float& x, float& y)
{
    x = -g_viewX * TRAVEL_X * config.townParallax;
    y = -g_viewY * TRAVEL_Y * config.townParallax;
}

void PaintDusk(TLightBatch& batch, float strength)
{
    if (day_hour::Moves()) {
        day_hour::Paint(batch, 0, 0, SCREEN_WIDTH, TOWN_VIEW_HEIGHT, strength);
        return;
    }
    if (config.townDusk <= 0)
        return;
    const float dusk = strength * config.townDusk;
    const auto part = [dusk](float full) {
        return static_cast<u32>(255 * (1 - (1 - full) * dusk) + 0.5f);
    };
    // The sky keeps some red longer than the ground.
    const u32 above = part(0.60f) << 16 | part(0.50f) << 8 | part(0.76f);
    const u32 below = part(0.42f) << 16 | part(0.44f) << 8 | part(0.72f);
    batch.Use(LIGHT_PLAIN, platform::overlayMultiplies);
    batch.Rect(0, 0, SCREEN_WIDTH, TOWN_VIEW_HEIGHT, lightColor(above, 1), lightColor(below, 1));
}

void Paint(TLightBatch& batch, float strength, u32 now)
{
    const TTownAir* const in = air();
    if (!in)
        return;
    const float time = static_cast<float>(now % 14400000) / 1000;
    const float light = strength * config.townLight * (0.34f + 0.66f * day_hour::Night(config.townDusk));
    if (light > 0) {
        const float shiftX = -g_viewX * TRAVEL_X * config.townParallax * g_follows[LAYER_MIDDLE];
        const float shiftY = -g_viewY * TRAVEL_Y * config.townParallax * g_follows[LAYER_MIDDLE];
        batch.Use(LIGHT_GLOW, platform::overlayAdds);
        for (i32 i = 0; i < g_town.windows; ++i) {
            const TWindow& window = g_town.window[i];
            const float flicker = 0.88f + 0.08f * sinf(time * 5.1f + window.phase)
                                + 0.04f * sinf(time * 13.7f + window.phase * 2);
            batch.Glow(window.x + shiftX, window.y + shiftY, window.size, window.size,
                       lightColor(0xff9c3c, 0.50f * light * flicker));
        }
        if (g_town.guild) {
            const float breath = 0.75f + 0.25f * sinf(time * 1.1f);
            batch.Glow(g_town.guildX + shiftX, g_town.guildY + shiftY, 62, 74,
                       lightColor(0x7860ff, 0.46f * light * breath));
        }
    }
    const float rays = strength * config.townRays * (1 - 0.8f * day_hour::Night(config.townDusk));
    if (in->rays && rays > 0) {
        batch.Use(LIGHT_RAY, platform::overlayAdds);
        // From the upper left. The texture runs down along the beam.
        struct TRay {
            float x, halfWidth, speed, phase;
        };
        static const TRay beams[] = {
            { 190, 62, 0.11f, 0 }, { 370, 96, 0.07f, 2.1f }, { 590, 54, 0.09f, 4.4f }
        };
        for (const TRay& ray : beams) {
            const float sway = sinf(time * ray.speed + ray.phase);
            const float bright = 0.75f + 0.25f * sinf(time * ray.speed * 2.3f + ray.phase * 1.7f);
            batch.Turned(ray.x + 34 * sway, 175, ray.halfWidth, 300, -0.55f + 0.03f * sway,
                         lightColor(in->rays, 2.2f * rays * bright));
        }
    }
}

}
