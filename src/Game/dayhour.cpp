#include "dayhour.h"

#include <algorithm>
#include <cstdlib>

#include "atmosphere.h"
#include "cmbtmgr.h"
#include "game.h"
#include "hero.h"
#include "lightbatch.h"
#include "maplight.h"
#include "terrain_type.h"
#include "town.h"
#include "townmgr.h"

namespace day_hour {

namespace {

// What the picture is multiplied with, and how much lamps stand out.
struct THour {
    float red, green, blue;
    float night;
    TRays rays;
};

struct TKey {
    float used;
    THour hour;
};
const TKey g_day[] = {
    { 0.00f, { 0.95f, 0.86f, 0.89f, 0.30f, { 1.00f, 0.84f, 0.63f, 0.85f, 0.75f } } },
    { 0.15f, { 1.00f, 0.97f, 0.93f, 0.05f, { 1.00f, 0.92f, 0.78f, 0.55f, 0.65f } } },
    { 0.45f, { 1.00f, 1.00f, 1.00f, 0.00f, { 1.00f, 0.97f, 0.88f, 0.30f, 0.55f } } },
    { 0.70f, { 1.00f, 0.92f, 0.78f, 0.15f, { 1.00f, 0.81f, 0.47f, 0.75f, 0.75f } } },
    { 0.90f, { 0.92f, 0.70f, 0.66f, 0.60f, { 1.00f, 0.55f, 0.27f, 1.00f, 1.15f } } },
    { 1.00f, { 0.58f, 0.59f, 0.84f, 1.00f, { 0.51f, 0.63f, 1.00f, 0.45f, 0.60f } } }
};
const THour CAVE = { 0.70f, 0.67f, 0.86f, 0.85f, { 0.51f, 0.63f, 1.00f, 0, 0.60f } };

THour g_goal = g_day[2].hour;
THour g_hour = g_day[2].hour;

THour between(const THour& from, const THour& to, float share)
{
    const auto part = [share](float a, float b) { return static_cast<float>(a + (b - a) * share); };
    const THour hour = { part(from.red, to.red), part(from.green, to.green),
                         part(from.blue, to.blue), part(from.night, to.night),
                         { part(from.rays.red, to.rays.red), part(from.rays.green, to.rays.green),
                           part(from.rays.blue, to.rays.blue), part(from.rays.power, to.rays.power),
                           part(from.rays.lean, to.rays.lean) } };
    return hour;
}

THour at(float used)
{
    for (size_t i = 1; i < sizeof(g_day) / sizeof(g_day[0]); ++i)
        if (used < g_day[i].used)
            return between(g_day[i - 1].hour, g_day[i].hour,
                           (used - g_day[i - 1].used) / (g_day[i].used - g_day[i - 1].used));
    return g_day[sizeof(g_day) / sizeof(g_day[0]) - 1].hour;
}

// The movement used, of all there was in the morning.
float used()
{
    // For pictures of a replay at any hour.
    static const char* const named = std::getenv("HOMM3_DAY_USED");
    if (named)
        return std::clamp(std::strtof(named, NULL), 0.0f, 1.0f);
    const i32 pos = gpGame->GetLocalPlayerGamePos();
    if (pos < 0 || pos >= kNumPlayers)
        return 0.3f;
    if (giCurPlayer != pos)
        return 1;
    const playerData& player = gpGame->player[pos];
    float left = 0;
    float all = 0;
    for (i32 i = 0; i < player.numHeroes; ++i) {
        const i32 id = player.heroes[i];
        if (id < 0 || id >= kNumHeroes)
            continue;
        const hero& one = gpGame->heroPool[id];
        if (one.IsSleeping || one.maxMobility <= 0)
            continue;
        all += static_cast<float>(one.maxMobility);
        left += static_cast<float>(std::clamp(one.currMobility, 0, one.maxMobility));
    }
    return all > 0 ? 1 - left / all : 0.3f;
}

bool underground(EAtmosphereView view)
{
    switch (view) {
    case ATMOSPHERE_MAP:
        return map_light::Underground();
    case ATMOSPHERE_TOWN:
        return gpTownManager && gpTownManager->currTown && gpTownManager->currTown->mapZ;
    case ATMOSPHERE_BATTLE:
        // The map has shown the place before the battle began.
        return gpCombatManager->combatTerrain == eTerrainSubterranean
            || map_light::Underground();
    default:
        return false;
    }
}

}

void ScreenShown()
{
    const EAtmosphereView view = atmosphere::View();
    if (view == ATMOSPHERE_NONE || !gpGame)
        return;
    g_goal = underground(view) ? CAVE : at(used());
}

void Follow(float seconds, bool atOnce)
{
    // A night falls in two seconds or so.
    g_hour = atOnce ? g_goal : between(g_hour, g_goal, std::min<float>(1.0f, seconds * 1.6f));
}

bool Moves()
{
    return atmosphere::config.dayCycle > 0;
}

float Night(float fixedEvening)
{
    return Moves() ? g_hour.night * atmosphere::config.dayCycle : fixedEvening;
}

float Lamps(float fixedEvening, bool ahead)
{
    const float night = Moves() ? (ahead ? g_goal : g_hour).night
                      : g_goal.night == CAVE.night ? 1.0f : 2 * fixedEvening;
    const float share = std::clamp<float>((night - 0.1f) / 0.7f, 0.0f, 1.0f);
    return share * share * (3 - 2 * share);
}

// Without the cycle it is always the afternoon, but not in a cave.
TRays Rays()
{
    if (Moves())
        return g_hour.rays;
    TRays rays = g_day[3].hour.rays;
    if (g_goal.rays.power <= 0)
        rays.power = 0;
    return rays;
}

void Paint(TLightBatch& batch, float left, float top, float right, float bottom, float strength)
{
    const float share = strength * atmosphere::config.dayCycle;
    const auto part = [share](float full) {
        return static_cast<u32>(255 * (1 - (1 - full) * share) + 0.5f);
    };
    const u32 rgb = part(g_hour.red) << 16 | part(g_hour.green) << 8 | part(g_hour.blue);
    if (rgb == 0xffffff)
        return;
    batch.Use(LIGHT_PLAIN, platform::overlayMultiplies);
    batch.Rect(left, top, right, bottom, lightColor(rgb, 1), lightColor(rgb, 1));
}

}
