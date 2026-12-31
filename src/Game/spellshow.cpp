#include "spellcharms.h"
#include "spellshow.h"

#include <math.h>
#include <string.h>

#include <algorithm>

#include "atmosphere.h"
#include "bitmap16.h"
#include "cmbtmgr.h"
#include "lightbatch.h"
#include "prefs.h"
#include "screen.h"
#include "spelleffect_type.h"
#include "wingraph.h"
#include "winmgr.h"

namespace spell_show {

namespace {

enum EShow {
    SHOW_NONE,
    SHOW_FIREBALL,
    SHOW_INFERNO,
    SHOW_MINE,
    SHOW_METEORS,
    SHOW_ARMAGEDDON,
    SHOW_FROST,
    SHOW_MAGIC,
    SHOW_ICE,
    SHOW_IMPLOSION,
    SHOW_RIPPLE,
    SHOW_HOLY,
    SHOW_CHARM,      // spellcharms.h
    SHOW_WALL,       // a stone hits
    SHOW_GROUND      // or misses
};

struct TShow {
    EShow kind;
    u32 start;
    float length;     // milliseconds, of the sprite
    float x, y;       // the middle
    float height;
    u32 seed;
    u32 rgb;          // of what a stone hits
    i32 effect;
    float feet;
    float radius;
    float side;
};
// As many as there can be stacks.
const i32 MOST_SHOWS = 44;
TShow g_shows[MOST_SHOWS];
i32 g_count = 0;

struct TFlown {
    float x, y, ground;
    u32 time;
};
const i32 MOST_FLOWN = 40;
struct TFlight {
    bool active;
    EFlight kind;
    u32 rgb;
    float bright;
    i32 count;
    TFlown at[MOST_FLOWN];  // the newest is the last
};
TFlight g_flight = { false, FLIGHT_ARROW, 0xffffff, 0, 0, {} };

// What is left after the sprite would have ended, as a share of its length.
const float AFTER = 0.55f;
const float TRAIL = 260;
// A missile goes 1 to 3 pixels in a millisecond, by the speed of the battle:
// by its age alone the trail would reach back to the shooter.
const float TRAIL_LENGTH = 80;         // pixels
const float LONG_TRAIL_LENGTH = 120;   // of magic, ice and stones
const float TRAIL_ENDS = 120;          // milliseconds, once it has arrived

EShow showOf(i32 effect)
{
    switch (effect) {
    case eSpellEffectSpontaneousCombustion: return SHOW_FIREBALL;
    case eSpellEffectFireblast: return SHOW_INFERNO;
    case eSpellEffectLandMineExplosion: return SHOW_MINE;
    case eSpellEffectMeteorShower: return SHOW_METEORS;
    case eSpellEffectFirestorm: return SHOW_ARMAGEDDON;
    case eSpellEffectFrostRing: return SHOW_FROST;
    case eSpellEffectMagicBolt_Burst: return SHOW_MAGIC;
    case eSpellEffectIceRay_Burst: return SHOW_ICE;
    case eSpellEffectDecay: return SHOW_IMPLOSION;
    case eSpellEffectDeathRipple: return SHOW_RIPPLE;
    case eSpellEffectSacredBreath: return SHOW_HOLY;
    default: return spell_charms::Knows(effect) ? SHOW_CHARM : SHOW_NONE;
    }
}

bool on()
{
    return atmosphere::On() && atmosphere::config.spells > 0;
}

float clamp01(float value)
{
    return std::max<float>(0.0f, std::min<float>(1.0f, value));
}

float easeOut(float t)
{
    t = 1 - clamp01(t);
    return 1 - t * t * t;
}

// From nothing at 0 up to 1, and back to nothing at 1.
float swell(float t, float up)
{
    if (t <= 0 || t >= 1)
        return 0;
    return t < up ? t / up : (1 - t) / (1 - up);
}

// Always the same number for the same piece of the same show: 0 to 1.
class TChance {
public:
    TChance(u32 seed, i32 piece) : m_state(seed * 2654435761u + static_cast<u32>(piece) * 40503u + 77u) {}
    float operator()()
    {
        m_state ^= m_state << 13;
        m_state ^= m_state >> 17;
        m_state ^= m_state << 5;
        return static_cast<float>((m_state * 2246822519u) >> 16) / 65536.0f;
    }
    float operator()(float low, float high) { return low + (high - low) * (*this)(); }

private:
    u32 m_state;
};

u32 mix(u32 from, u32 to, float share)
{
    const auto part = [&](i32 shift) {
        const float a = static_cast<float>((from >> shift) & 0xff);
        const float b = static_cast<float>((to >> shift) & 0xff);
        return static_cast<u32>(a + (b - a) * share) << shift;
    };
    return part(16) | part(8) | part(0);
}

// Fire as it cools: white, yellow, orange, red, soot.
u32 flame(float t)
{
    static const u32 colors[] = { 0xfff6d8, 0xffd060, 0xff8a22, 0xd23c0c, 0x5a1808, 0x241410 };
    t = clamp01(t) * 5;
    const i32 at = std::min(4, static_cast<i32>(t));
    return mix(colors[at], colors[at + 1], t - static_cast<float>(at));
}

struct TCanvas {
    TLightBatch& batch;
    float strength;

    void Glows() const { batch.Use(LIGHT_GLOW, platform::overlayAdds); }
    void Glow(float x, float y, float rx, float ry, u32 rgb, float alpha) const
    {
        if (alpha > 0)
            batch.Glow(x, y, rx, ry, lightColor(rgb, alpha * strength));
    }
    // A line of light from its place back against its way.
    void Streak(float x, float y, float vx, float vy, float length, float width, u32 rgb,
                float alpha) const
    {
        if (alpha > 0)
            batch.Turned(x, y, length, width, atan2f(vy, vx), lightColor(rgb, alpha * strength));
    }
    void Pool(float x, float y, float rx, float ry, u32 rgb, float power) const
    {
        if (power <= 0)
            return;
        const auto part = [&](i32 shift) {
            return static_cast<u32>(static_cast<float>((rgb >> shift) & 0xff) * clamp01(power * strength))
                << shift;
        };
        batch.Use(LIGHT_POOL, platform::overlayMultiplies);
        batch.Glow(x, y, rx, ry, part(16) | part(8) | part(0));
    }
};

// The burning body: puffs that fly apart, rise and cool. Drawn twice, so that
// it covers what is behind it and shines too.
void fireball(const TCanvas& on, u32 seed, float x, float y, float radius, float t, i32 puffs)
{
    for (i32 pass = 0; pass < 2; ++pass) {
        on.batch.Use(LIGHT_FIRE, pass ? platform::overlayAdds : platform::overlayBlends);
        for (i32 i = 0; i < puffs; ++i) {
            TChance chance(seed, i);
            const float birth = chance(0, 0.22f);
            const float age = (t - birth) / chance(0.42f, 0.74f);
            const float angle = chance(0, 6.283f);
            const float far = radius * 0.8f * sqrtf(chance());
            const float size = radius * chance(0.30f, 0.56f);
            const float turn = chance(-1.2f, 1.2f);
            const float heat = chance(0, 0.16f);
            if (age <= 0 || age >= 1)
                continue;
            const float out = easeOut(age * 1.3f);
            const float px = x + cosf(angle) * far * out;
            const float py = y + sinf(angle) * far * out * 0.8f - radius * 0.55f * age * age;
            const float grown = size * (0.5f + 0.8f * out) * (pass ? 0.8f : 1.0f);
            const float alpha = pass ? 0.5f * swell(age, 0.08f) * (1 - age)
                                     : 0.95f * std::min<float>(1.0f, age * 12) * std::min<float>(1.0f, 2.2f * (1 - age));
            on.batch.Turned(px, py, grown, grown, angle + turn * age,
                            lightColor(flame(age * 0.85f + heat + (pass ? 0.05f : 0.24f)), alpha * on.strength));
        }
    }
}

void smoke(const TCanvas& on, u32 seed, float x, float y, float radius, float t, i32 puffs, u32 rgb,
           float alpha, float rise)
{
    on.batch.Use(LIGHT_SMOKE, platform::overlayBlends);
    for (i32 i = 0; i < puffs; ++i) {
        TChance chance(seed + 991, i);
        const float age = (t - chance(0, 0.25f)) / chance(0.6f, 0.75f);
        const float px = x + chance(-0.8f, 0.8f) * radius * (0.5f + 0.7f * easeOut(age));
        const float py = y + chance(-0.35f, 0.3f) * radius - radius * rise * clamp01(age);
        const float size = radius * chance(0.4f, 0.8f) * (0.6f + 0.8f * clamp01(age));
        const float turn = chance(0, 6.283f);
        const float a = alpha * swell(age, 0.25f);
        if (a > 0)
            on.batch.Turned(px, py, size, size, turn + age * 0.7f, lightColor(rgb, a * on.strength));
    }
}

void sparks(const TCanvas& on, u32 seed, float x, float y, float speed, float t, i32 count, u32 rgb,
            float width)
{
    on.Glows();
    for (i32 i = 0; i < count; ++i) {
        TChance chance(seed + 313, i);
        const float age = t / chance(0.45f, 1.0f);
        const float angle = chance(0, 6.283f);
        const float fast = speed * chance(0.35f, 1);
        const float vx = cosf(angle) * fast;
        const float vy = sinf(angle) * fast * 0.7f - speed * 0.55f;
        const float size = width * chance(0.7f, 1.3f);
        if (age <= 0 || age >= 1)
            continue;
        const float fall = speed * 1.5f;
        const float slow = age * (1 - 0.3f * age);
        on.Streak(x + vx * slow, y + vy * slow + fall * age * age * 0.8f, vx * (1 - 0.6f * age),
                  vy + fall * age * 1.6f, size * 3 * (1.3f - age), size, rgb, 1 - age * age);
    }
}

// A wave along the ground.
void wave(const TCanvas& on, float x, float y, float radius, float t, u32 rgb, float alpha)
{
    if (t <= 0 || t >= 1)
        return;
    const float size = radius * easeOut(t);
    on.batch.Use(LIGHT_RING, platform::overlayAdds);
    on.batch.Glow(x, y, size, size * 0.48f, lightColor(rgb, alpha * (1 - t) * on.strength));
}

// Pieces of rock that fly and fall back.
void rubble(const TCanvas& on, u32 seed, float x, float y, float speed, float ground, float t,
            i32 count, float size, u32 rgb)
{
    on.batch.Use(LIGHT_ROCK, platform::overlayBlends);
    for (i32 i = 0; i < count; ++i) {
        TChance chance(seed + 517, i);
        const float vx = chance(-1, 1) * speed;
        const float vy = -chance(0.35f, 1.15f) * speed;
        // Many chips, few lumps.
        const float big = chance();
        const float own = size * (0.25f + 1.15f * big * big * big);
        const float turn = chance(-9, 9);
        const float lies = ground + chance(-7, 9);
        const float shade = chance(0, 0.35f);
        float px = vx * t;
        float py = vy * t + speed * 2.1f * t * t;
        const float angle = turn * std::min<float>(t, 0.8f);
        if (py > lies) {
            // It stays where it came down.
            const float stop = (-vy + sqrtf(vy * vy + 4 * speed * 2.1f * lies)) / (2 * speed * 2.1f);
            px = vx * std::min<float>(t, stop);
            py = lies;
        }
        const float alpha = t < 0.8f ? 1 : (1 - t) / 0.2f;
        if (alpha > 0)
            on.batch.Turned(x + px, y + py, own, own, angle,
                            lightColor(mix(rgb, 0x201c18, shade), alpha * on.strength));
    }
}

void explosion(const TCanvas& on, const TShow& show, float t, float x, float y, float radius)
{
    const float flash = clamp01(1 - t / 0.11f);
    on.Pool(x, y + radius * 0.3f, radius * 3.4f, radius * 1.9f, 0xff9040, 1.1f * (1 - t));
    smoke(on, show.seed, x, y - radius * 0.3f, radius, (t - 0.08f) / 1.3f, 18, 0x17120f, 0.7f, 1.1f);
    fireball(on, show.seed, x, y, radius, t, 46);
    wave(on, x, y + radius * 0.35f, radius * 2.3f, t * 2.4f, 0xffa850, 0.42f);
    sparks(on, show.seed, x, y, radius * 2.6f, t * 1.2f, 30, 0xffc070, 2.2f);
    on.Glow(x, y, radius * 2.4f, radius * 2.0f, 0xff7a28, 0.32f * (1 - t) * (1 - t));
    on.Glow(x, y, radius * 1.4f, radius * 1.4f, 0xfff0d0, flash);
}

// A burning rock comes down from the upper right and bursts.
void meteor(const TCanvas& on, u32 seed, float x, float y, float t, float size)
{
    const float FALL = 0.30f;
    const float WAY_X = 170;
    const float WAY_Y = -390;
    if (t <= 0 || t >= 1)
        return;
    if (t < FALL) {
        const float way = 1 - t / FALL;
        const float px = x + WAY_X * way;
        const float py = y + WAY_Y * way;
        float lineX[7];
        float lineY[7];
        for (i32 i = 0; i < 7; ++i) {
            const float back = static_cast<float>(i) * 0.055f;
            lineX[i] = px + WAY_X * back;
            lineY[i] = py + WAY_Y * back;
        }
        on.Pool(x, y, size * 5 * (1.2f - way), size * 2.4f * (1.2f - way), 0xff9040, 0.8f * (1 - way));
        on.batch.Use(LIGHT_LINE, platform::overlayAdds);
        on.batch.Strip(lineX, lineY, 7, size * 1.25f, 0.05f, lightColor(0xff6a18, 0.75f * on.strength));
        on.batch.Strip(lineX, lineY, 5, size * 0.6f, 0.05f, lightColor(0xffe0a0, 0.8f * on.strength));
        for (i32 pass = 0; pass < 2; ++pass) {
            on.batch.Use(LIGHT_FIRE, pass ? platform::overlayAdds : platform::overlayBlends);
            for (i32 i = 0; i < 6; ++i) {
                TChance chance(seed + static_cast<u32>(t * 60), i);
                const float back = static_cast<float>(i) * 0.03f;
                const float puff = size * (1.25f - 0.13f * static_cast<float>(i));
                on.batch.Turned(px + WAY_X * back + chance(-3, 3), py + WAY_Y * back + chance(-3, 3), puff,
                                puff, chance(0, 6.28f),
                                lightColor(flame(0.12f + 0.12f * static_cast<float>(i)), 0.7f * on.strength));
            }
        }
        on.batch.Use(LIGHT_ROCK, platform::overlayBlends);
        on.batch.Turned(px, py, size * 0.72f, size * 0.72f, t * 22, lightColor(0x8a5238, on.strength));
        on.Glows();
        on.Glow(px - 2, py + 3, size * 1.5f, size * 1.5f, 0xff8a30, 0.7f);
        return;
    }
    const float after = (t - FALL) / (1 - FALL);
    on.Pool(x, y, size * 6, size * 3, 0xff8030, 1 - after);
    smoke(on, seed, x, y - size * 0.4f, size * 1.5f, after, 5, 0x1e1814, 0.5f, 1.2f);
    fireball(on, seed, x, y, size * 1.7f, after * 1.25f, 13);
    rubble(on, seed, x, y, size * 5, size * 0.5f, after, 5, size * 0.22f, 0x6a4a3a);
    wave(on, x, y + 3, size * 4, after * 2.2f, 0xffa050, 0.6f);
    sparks(on, seed, x, y, size * 6, after * 1.4f, 9, 0xffb860, 1.7f);
    on.Glow(x, y, size * 3, size * 3, 0xffd8a0, clamp01(1 - after * 5));
}

void meteors(const TCanvas& on, const TShow& show, float t)
{
    const i32 COUNT = 9;
    for (i32 i = 0; i < COUNT; ++i) {
        TChance chance(show.seed, 100 + i);
        // The first one falls on the very place, the rest around it.
        const float angle = static_cast<float>(i) * 2.399f;
        const float far = i ? sqrtf(static_cast<float>(i) / COUNT) : 0;
        meteor(on, show.seed + static_cast<u32>(i) * 71, show.x + cosf(angle) * far * 78 + chance(-6, 6),
               show.y + sinf(angle) * far * 44 + chance(-4, 4),
               (t - 0.55f * static_cast<float>(i) / COUNT) / 0.62f, chance(12, 18));
    }
}

void armageddon(const TCanvas& on, const TShow& show, float t)
{
    // The sky darkens, and the ground takes the color of fire.
    const float dark = clamp01(t * 6) * clamp01((1.4f - t) * 2.2f);
    const auto part = [&](float full) {
        return static_cast<u32>(255 * (1 - (1 - full) * dark * on.strength) + 0.5f);
    };
    const u32 above = part(0.52f) << 16 | part(0.28f) << 8 | part(0.30f);
    const u32 below = part(0.92f) << 16 | part(0.56f) << 8 | part(0.42f);
    const float bottom = static_cast<float>(COMBAT_AREA_HEIGHT);
    on.batch.Use(LIGHT_PLAIN, platform::overlayMultiplies);
    on.batch.Rect(0, 0, SCREEN_WIDTH, bottom, lightColor(above, 1), lightColor(below, 1));
    const i32 COUNT = 30;
    for (i32 i = 0; i < COUNT; ++i) {
        TChance chance(show.seed, 200 + i);
        // Spread evenly over the field: every column has its turn.
        const float x = 40 + 720 * fmodf(static_cast<float>(i) * 0.618f + 0.21f, 1.0f) + chance(-16, 16);
        const float y = 120 + 400 * fmodf(static_cast<float>(i) * 0.3819f + chance(0, 0.14f), 1.0f);
        meteor(on, show.seed + static_cast<u32>(i) * 71, x, y,
               (t - 0.85f * static_cast<float>(i) / COUNT) / 0.52f, chance(14, 26));
    }
    // A wall of fire rises from below at the height of it.
    const float wall = swell((t - 0.25f) / 1.05f, 0.45f);
    for (i32 pass = 0; pass < 2 && wall > 0; ++pass) {
        on.batch.Use(LIGHT_FIRE, pass ? platform::overlayAdds : platform::overlayBlends);
        for (i32 i = 0; i < 34; ++i) {
            TChance chance(show.seed + 5, i);
            const float speed = chance(1.6f, 2.8f);
            const float age = fmodf(t * speed + chance(), 1.0f);
            const float size = chance(38, 68) * (0.6f + 0.5f * age);
            on.batch.Turned(chance(-20, 820), bottom + 24 - 110 * age * wall, size, size,
                            chance(0, 6.28f) + age,
                            lightColor(flame(0.15f + 0.8f * age), (pass ? 0.4f : 0.7f) * wall
                                       * swell(age, 0.2f) * on.strength));
        }
    }
    on.Glows();
    on.Glow(400, bottom, 620, 220, 0xff5a14, 0.4f * wall);
}

// Crystals stand up along a ring and burst.
void shards(const TCanvas& on, u32 seed, float x, float y, float radius, float t, i32 count, float size,
            bool stands)
{
    on.batch.Use(LIGHT_SHARD, platform::overlayBlends);
    for (i32 i = 0; i < count; ++i) {
        TChance chance(seed + 717, i);
        const float angle = 6.283f * (static_cast<float>(i) + chance(-0.3f, 0.3f)) / static_cast<float>(count);
        const float own = size * chance(0.6f, 1.25f);
        const float age = clamp01((t - chance(0, 0.12f)) / 0.88f);
        const float grown = easeOut(age * 4);
        const float burst = clamp01((age - 0.62f) / 0.38f);
        const float far = radius * (stands ? 1 : easeOut(age * 1.6f)) + burst * size * 0.8f;
        const float px = x + cosf(angle) * far;
        const float py = y + sinf(angle) * far * (stands ? 0.5f : 0.85f);
        // The texture points up.
        const float lean = stands ? cosf(angle) * 0.75f : angle + 1.571f;
        const float half = own * grown;
        if (age <= 0 || age >= 1)
            continue;
        on.batch.Turned(px + (stands ? sinf(lean) * half * 0.8f : 0), py - (stands ? cosf(lean) * half * 0.8f : 0),
                        half * 0.34f, half, lean,
                        lightColor(mix(0xeafaff, 0x8ccfff, chance()), 0.95f * (1 - burst) * on.strength));
    }
}

void frost(const TCanvas& on, const TShow& show, float t)
{
    const float grow = easeOut(t * 2.4f);
    const float fade = clamp01((1.1f - t) * 2);
    const float radius = 56 * grow;
    on.Pool(show.x, show.y, 170, 96, 0x60a8ff, 0.9f * fade * clamp01(t * 8));
    smoke(on, show.seed, show.x, show.y, 74, t, 14, 0xd4ecff, 0.5f, 0.25f);
    wave(on, show.x, show.y, 130, t * 1.7f, 0x90dcff, 0.9f);
    wave(on, show.x, show.y, 96, (t - 0.12f) * 1.7f, 0xffffff, 0.6f);
    on.batch.Use(LIGHT_RING, platform::overlayAdds);
    on.batch.Glow(show.x, show.y, radius * 1.3f, radius * 0.66f, lightColor(0x9ce4ff, 0.6f * fade * on.strength));
    shards(on, show.seed, show.x, show.y, 54, (t - 0.08f) / 0.95f, 20, 34, true);
    shards(on, show.seed + 9, show.x, show.y + 2, 68, (t - 0.16f) / 0.9f, 17, 22, true);
    sparks(on, show.seed, show.x, show.y, 150, (t - 0.55f) * 1.9f, 26, 0xc8f0ff, 1.8f);
    on.Glow(show.x, show.y, 110, 74, 0xe8faff, clamp01(1 - t * 6));
}

void magic(const TCanvas& on, const TShow& show, float t)
{
    const float x = show.x;
    const float y = show.y;
    on.Pool(x, y + show.height * 0.4f, 150, 80, 0xa070ff, 1 - t);
    wave(on, x, y, 88, t * 1.8f, 0xc49cff, 0.9f);
    on.Glows();
    for (i32 i = 0; i < 14; ++i) {
        TChance chance(show.seed, i);
        const float angle = chance(0, 6.283f);
        const float far = chance(24, 72) * easeOut(t * 1.7f);
        on.Streak(x + cosf(angle) * far, y + sinf(angle) * far, cosf(angle), sinf(angle), 22 * (1 - t) + 4,
                  2.6f, 0xd8c0ff, clamp01(1.2f - t * 1.5f));
    }
    // Motes that circle and rise.
    for (i32 i = 0; i < 18; ++i) {
        TChance chance(show.seed + 3, i);
        const float turn = chance(0, 6.283f) + t * chance(3, 6);
        const float far = chance(12, 46) * (0.5f + 0.7f * t);
        on.Glow(x + cosf(turn) * far, y + sinf(turn) * far * 0.5f + 24 - chance(30, 90) * t, 5, 5, 0xc8a4ff,
                0.9f * swell(t, 0.2f));
    }
    on.Glow(x, y, 66, 66, 0x8a50ff, 0.8f * (1 - t) * (1 - t));
    on.Glow(x, y, 40, 40, 0xffffff, clamp01(1 - t * 4));
}

void ice(const TCanvas& on, const TShow& show, float t)
{
    on.Pool(show.x, show.y + show.height * 0.4f, 150, 80, 0x60a8ff, 1 - t);
    smoke(on, show.seed, show.x, show.y, 46, t, 8, 0xd4ecff, 0.55f, 0.2f);
    shards(on, show.seed, show.x, show.y, 40, t, 15, 20, false);
    shards(on, show.seed + 4, show.x, show.y + show.height * 0.45f, 26, t, 11, 26, true);
    wave(on, show.x, show.y, 84, t * 1.8f, 0xa0e4ff, 0.8f);
    sparks(on, show.seed, show.x, show.y, 130, t * 1.2f, 20, 0xd8f6ff, 1.7f);
    on.Glow(show.x, show.y, 54, 54, 0x70c0ff, 0.6f * (1 - t));
    on.Glow(show.x, show.y, 46, 46, 0xffffff, clamp01(1 - t * 5));
}

// Everything falls into one point, which bursts.
void implosion(const TCanvas& on, const TShow& show, float t)
{
    const float TURN = 0.46f;
    const float x = show.x;
    const float y = show.y;
    if (t < TURN) {
        const float in = t / TURN;
        on.batch.Use(LIGHT_GLOW, platform::overlayBlends);
        on.Glow(x, y, 120 - 70 * in, 110 - 64 * in, 0x180204, 0.85f * in);
        on.batch.Use(LIGHT_RING, platform::overlayAdds);
        for (i32 i = 0; i < 3; ++i) {
            const float own = fmodf(in * 1.7f + static_cast<float>(i) / 3, 1.0f);
            on.batch.Glow(x, y, 120 * (1 - own) + 8, 104 * (1 - own) + 8,
                          lightColor(0xff4838, 0.75f * own * clamp01(in * 3) * on.strength));
        }
        on.Glows();
        for (i32 i = 0; i < 30; ++i) {
            TChance chance(show.seed, i);
            const float angle = chance(0, 6.283f) + in * 1.3f;
            const float own = fmodf(in * chance(1.1f, 1.9f) + chance(), 1.0f);
            const float far = 125 * (1 - own * own);
            on.Streak(x + cosf(angle) * far, y + sinf(angle) * far * 0.85f, cosf(angle + 0.35f),
                      sinf(angle + 0.35f), 6 + 20 * own, 2.2f, 0xffa088, own * clamp01(in * 3));
        }
        // A clot of blood gathers, as the original's falls on the stack.
        on.batch.Use(LIGHT_SMOKE, platform::overlayBlends);
        for (i32 i = 0; i < 26; ++i) {
            TChance chance(show.seed + 5, i);
            const float angle = chance(0, 6.283f) - in * 2.4f;
            const float far = chance(4, 20) + chance(46, 76) * (1 - easeOut(in));
            on.batch.Turned(x + cosf(angle) * far, y + sinf(angle) * far * 0.85f, chance(9, 17), chance(9, 17),
                            angle * 2, lightColor(mix(0x5a0606, 0xd82a18, chance()), clamp01(in * 3) * on.strength));
        }
        on.Glows();
        on.Glow(x, y, 16 + 14 * in, 16 + 14 * in, 0xffffff, in * in);
        return;
    }
    const float out = (t - TURN) / (1 - TURN);
    on.Pool(x, y + show.height * 0.4f, 220, 120, 0xff5040, 1 - out);
    wave(on, x, y + show.height * 0.35f, 190, out * 1.6f, 0xff7058, 1);
    on.batch.Use(LIGHT_RING, platform::overlayAdds);
    on.batch.Glow(x, y, 130 * easeOut(out), 120 * easeOut(out), lightColor(0xffb8a0, clamp01(1 - out * 1.8f) * on.strength));
    smoke(on, show.seed, x, y, 50, out, 8, 0x3a1010, 0.5f, 0.7f);
    sparks(on, show.seed, x, y, 210, out * 1.1f, 34, 0xffa080, 2);
    on.Glow(x, y, 120, 110, 0xff3828, 0.8f * (1 - out) * (1 - out));
    on.Glow(x, y, 62, 62, 0xffffff, clamp01(1 - out * 5));
}

// Spirits leave the living, upward.
void ripple(const TCanvas& on, const TShow& show, float t)
{
    const float x = show.x;
    const float feet = show.y + show.height * 0.45f;
    on.Pool(x, feet, 110, 56, 0xff2020, 0.8f * swell(t, 0.2f));
    wave(on, x, feet, 90, t * 1.5f, 0xff3828, 0.8f);
    wave(on, x, feet, 70, (t - 0.2f) * 1.5f, 0xff7050, 0.6f);
    for (i32 pass = 0; pass < 2; ++pass) {
        on.batch.Use(pass ? LIGHT_FIRE : LIGHT_SMOKE, pass ? platform::overlayAdds : platform::overlayBlends);
        for (i32 i = 0; i < 12; ++i) {
            TChance chance(show.seed, i);
            const float age = (t - chance(0, 0.4f)) / 0.6f;
            const float side = chance(-26, 26);
            const float tall = show.height * chance(0.7f, 1.2f);
            const float size = chance(9, 17);
            if (age <= 0 || age >= 1)
                continue;
            on.batch.Turned(x + side * (1 - 0.4f * age) + 7 * sinf(age * 5 + side), feet - tall * age, size * 0.75f,
                            size * (1.2f + age), 0.3f * sinf(age * 6 + side),
                            lightColor(pass ? 0xff2818 : 0x380408, (pass ? 0.8f : 0.75f) * swell(age, 0.3f) * on.strength));
        }
    }
}

void holy(const TCanvas& on, const TShow& show, float t)
{
    const float x = show.x;
    const float feet = show.y + show.height * 0.45f;
    const float shine = swell(t, 0.18f);
    on.Pool(x, feet, 130, 66, 0xffe090, shine);
    on.batch.Use(LIGHT_LINE, platform::overlayAdds);
    for (i32 i = 0; i < 5; ++i) {
        TChance chance(show.seed, i);
        const float side = chance(-26, 26);
        float lineX[2];
        float lineY[2];
        lineX[0] = x + side * 0.7f;
        lineX[1] = x + side;
        lineY[0] = feet;
        lineY[1] = feet - 300;
        on.batch.Strip(lineX, lineY, 2, chance(7, 20), 1.7f,
                       lightColor(0xffe8b0, 0.38f * shine * (0.7f + 0.3f * sinf(t * 14 + side)) * on.strength));
    }
    wave(on, x, feet, 110, t * 1.5f, 0xffe6a8, 0.9f);
    on.Glows();
    for (i32 i = 0; i < 22; ++i) {
        TChance chance(show.seed + 1, i);
        const float age = fmodf(t * chance(0.9f, 1.6f) + chance(), 1.0f);
        const float size = chance(2.5f, 5);
        on.Glow(x + chance(-34, 34), feet - 120 * age, size, size, 0xfff4d0, swell(age, 0.2f) * shine);
    }
    on.Glow(x, show.y, 70, 80, 0xffe0a0, 0.55f * shine);
}

void crash(const TCanvas& on, const TShow& show, float t)
{
    const bool wall = show.kind == SHOW_WALL;
    const float size = wall ? 1.0f : 0.55f;
    // The hue of the place, as bright as stone in the sun.
    const u32 most = std::max((show.rgb >> 16) & 0xff, std::max((show.rgb >> 8) & 0xff, show.rgb & 0xff));
    const auto lit = [&](i32 shift) {
        return ((show.rgb >> shift) & 0xff) * 235 / std::max<u32>(1, most) << shift;
    };
    const u32 stone = mix(lit(16) | lit(8) | lit(0), 0xd2c0a8, wall ? 0.8f : 0.35f);
    const u32 dust = mix(stone, 0xcabfa6, 0.6f);
    smoke(on, show.seed, show.x, show.y, 66 * size, t, wall ? 26 : 10, dust, 0.95f, 0.5f);
    smoke(on, show.seed + 40, show.x, show.y + 22 * size, 84 * size, t * 0.9f, wall ? 12 : 5, dust, 0.55f, 0.05f);
    rubble(on, show.seed, show.x, show.y, 190 * size, wall ? 46.0f : 6.0f, t, wall ? 54 : 24, 7 * size + 1, stone);
    if (wall) {
        sparks(on, show.seed, show.x, show.y, 190, t * 1.7f, 14, 0xffd890, 1.6f);
        on.Glow(show.x, show.y, 74, 66, 0xffe0b0, 0.9f * clamp01(1 - t * 7));
    }
}

void paint(const TCanvas& on, const TShow& show, float t)
{
    switch (show.kind) {
    case SHOW_FIREBALL: explosion(on, show, t / 1.35f, show.x, show.y - 18, 62); break;
    case SHOW_INFERNO: explosion(on, show, t / 1.35f, show.x, show.y - 24, 104); break;
    case SHOW_MINE: explosion(on, show, t / 1.35f, show.x, show.y, 46); break;
    case SHOW_METEORS: meteors(on, show, t); break;
    case SHOW_ARMAGEDDON: armageddon(on, show, t); break;
    case SHOW_FROST: frost(on, show, t); break;
    case SHOW_MAGIC: magic(on, show, t); break;
    case SHOW_ICE: ice(on, show, t); break;
    case SHOW_IMPLOSION: implosion(on, show, t); break;
    case SHOW_RIPPLE: ripple(on, show, t); break;
    case SHOW_HOLY: holy(on, show, t); break;
    case SHOW_WALL:
    case SHOW_GROUND: crash(on, show, t / 1.3f); break;
    case SHOW_CHARM:
    case SHOW_NONE: break;
    }
}

float spriteTime(i32 frames)
{
    return static_cast<float>(frames) * combatManager::DEFAULT_FRAME_DELAY
        * combatManager::CombatSpeedMod[gConfig.iCombatSpeed];
}

void add(EShow kind, i32 effect, const TPlace& at, float length, u32 rgb = 0)
{
    if (g_count == MOST_SHOWS)
        g_shows[0] = g_shows[--g_count];
    const TShow show = { kind, platform::overlayClock(), std::max<float>(200.0f, length), at.x, at.y, at.height,
                         static_cast<u32>(atmosphere::Chance() * 1e6f) + 1, rgb, effect, at.feet, at.radius,
                         at.side };
    g_shows[g_count++] = show;
}

float endOf(const TShow& show)
{
    return show.kind == SHOW_CHARM ? spell_charms::END : 1 + AFTER;
}

float timeOf(const TShow& show, u32 now)
{
    return static_cast<float>(now - show.start) / show.length;
}

void charm(const TCanvas& on, const TShow& show, float t, bool behind, float shakeX, float shakeY)
{
    const float x = show.x + shakeX;
    const float feet = show.feet + shakeY;
    const spell_charms::TCharm at = { show.effect, t, x, feet, show.height,
                                      show.radius, show.side, show.seed };
    spell_charms::Paint(on.batch, on.strength, behind, at);
}

void flight(const TCanvas& on, u32 now, float shakeX, float shakeY)
{
    float x[MOST_FLOWN];
    float y[MOST_FLOWN];
    i32 count = 0;
    float left = g_flight.kind == FLIGHT_ARROW ? TRAIL_LENGTH : LONG_TRAIL_LENGTH;
    for (i32 i = g_flight.count - 1; i >= 0 && left > 0 && now - g_flight.at[i].time < TRAIL; --i) {
        x[count] = g_flight.at[i].x + shakeX;
        y[count] = g_flight.at[i].y + shakeY;
        if (count) {
            // The last piece ends where the length does.
            const float dx = x[count] - x[count - 1];
            const float dy = y[count] - y[count - 1];
            const float way = sqrtf(dx * dx + dy * dy);
            if (way > left) {
                x[count] = x[count - 1] + dx * left / way;
                y[count] = y[count - 1] + dy * left / way;
            }
            left -= way;
        }
        ++count;
    }
    if (!count)
        return;
    const TFlown& head = g_flight.at[g_flight.count - 1];
    const float fade = clamp01(1 - static_cast<float>(now - head.time)
                                   / (g_flight.active ? TRAIL : TRAIL_ENDS));
    const float beat = static_cast<float>(now % 100000) / 1000;
    const auto line = [&](float width, u32 rgb, float alpha) {
        on.batch.Use(LIGHT_LINE, platform::overlayAdds);
        on.batch.Strip(x, y, count, width, 0.1f, lightColor(rgb, alpha * fade * on.strength));
    };
    switch (g_flight.kind) {
    case FLIGHT_ARROW:
        line(g_flight.bright > 0 ? 9.0f : 3.0f, g_flight.rgb, g_flight.bright > 0 ? 0.5f : 0.22f);
        if (g_flight.bright > 0 && g_flight.active) {
            on.Pool(x[0], y[0] + 34, 110, 60, g_flight.rgb, 0.6f);
            on.Glows();
            on.Glow(x[0], y[0], 42, 42, g_flight.rgb, 0.5f * g_flight.bright);
        }
        break;
    case FLIGHT_MAGIC:
    case FLIGHT_ICE: {
        const bool cold = g_flight.kind == FLIGHT_ICE;
        const u32 wide = cold ? 0x50a8ff : 0x8a4cff;
        const u32 thin = cold ? 0xd0f2ff : 0xe4d0ff;
        line(17, wide, 0.6f);
        line(6, thin, 0.9f);
        on.Glows();
        for (i32 i = 1; i < count; ++i) {
            TChance chance(static_cast<u32>(g_flight.at[g_flight.count - 1 - i].time), i);
            const float old = static_cast<float>(i) / static_cast<float>(count);
            on.Glow(x[i] + chance(-9, 9), y[i] + chance(-9, 9) + (cold ? 14 * old : 0), 3.6f, 3.6f, thin,
                    0.9f * (1 - old) * fade);
        }
        if (!g_flight.active)
            break;
        on.Pool(x[0], y[0] + 34, 130, 70, wide, 0.9f);
        const float dx = count > 1 ? x[0] - x[count - 1] : 1;
        const float dy = count > 1 ? y[0] - y[count - 1] : 0;
        if (cold) {
            on.batch.Use(LIGHT_SHARD, platform::overlayBlends);
            on.batch.Turned(x[0], y[0], 9, 27, atan2f(dy, dx) + 1.571f, lightColor(0xf0fbff, on.strength));
        }
        on.Glows();
        on.Glow(x[0], y[0], 34 + 4 * sinf(beat * 40), 34, wide, 0.9f);
        on.Streak(x[0], y[0], dx, dy, 26, 9, 0xffffff, cold ? 0.5f : 1.0f);
        break;
    }
    case FLIGHT_RAY: {
        // Three threads that swing around each other, thin at the end.
        for (i32 thread = 0; thread < 3; ++thread) {
            float waveX[MOST_FLOWN];
            float waveY[MOST_FLOWN];
            for (i32 i = 0; i < count; ++i) {
                const i32 before = std::max(0, i - 1);
                const i32 after = std::min(count - 1, i + 1);
                const float dx = x[before] - x[after];
                const float dy = y[before] - y[after];
                const float way = sqrtf(dx * dx + dy * dy) + 0.01f;
                const float swing = 8 * sinf(static_cast<float>(i) * 1.1f + beat * 30
                                             + static_cast<float>(thread) * 2.094f);
                waveX[i] = x[i] - dy / way * swing;
                waveY[i] = y[i] + dx / way * swing;
            }
            on.batch.Use(LIGHT_LINE, platform::overlayAdds);
            on.batch.Strip(waveX, waveY, count, 12, 0.1f, lightColor(0xff2030, 0.7f * fade * on.strength));
            on.batch.Strip(waveX, waveY, count, 4, 0.1f, lightColor(0xffc0a0, 0.9f * fade * on.strength));
        }
        if (g_flight.active) {
            on.Pool(x[0], y[0] + 34, 130, 70, 0xff4040, 0.8f);
            on.Glows();
            on.Glow(x[0], y[0], 36 + 5 * sinf(beat * 50), 36, 0xff3040, 0.9f);
            on.Glow(x[0], y[0], 13, 13, 0xffffff, 1);
        }
        break;
    }
    case FLIGHT_STONE:
        if (g_flight.active) {
            // Its shadow keeps to the ground, small while it is high.
            on.batch.Use(LIGHT_GLOW, platform::overlayBlends);
            const float high = clamp01(head.ground / 220);
            on.Glow(x[0], y[0] + head.ground, 30 - 7 * high, 13 - 3 * high, 0x000000, 0.9f - 0.3f * high);
        }
        on.batch.Use(LIGHT_SMOKE, platform::overlayBlends);
        for (i32 i = 1; i < count; ++i) {
            const float old = static_cast<float>(i) / static_cast<float>(count);
            on.batch.Turned(x[i], y[i], 7 + 9 * old, 7 + 9 * old, static_cast<float>(i) * 1.9f,
                            lightColor(0xb0a48c, 0.38f * (1 - old) * fade * on.strength));
        }
        break;
    }
}

}

bool Replaces(i32 effect)
{
    return on() && showOf(effect) != SHOW_NONE;
}

void Start(i32 effect, const TPlace& at, i32 frames)
{
    if (!Replaces(effect))
        return;
    const EShow kind = showOf(effect);
    const float length = spriteTime(frames);
    add(kind, effect, at, kind == SHOW_CHARM ? spell_charms::LengthOf(effect, length) : length);
}

EFlight KindOf(const char* spriteName)
{
    if (!strncmp(spriteName, "c20spx", 6))
        return FLIGHT_MAGIC;
    if (!strncmp(spriteName, "c08spw", 6))
        return FLIGHT_ICE;
    if (!strncmp(spriteName, "c07spA0", 7))
        return FLIGHT_RAY;
    return FLIGHT_ARROW;
}

bool Hides(EFlight kind)
{
    return on() && (kind == FLIGHT_MAGIC || kind == FLIGHT_ICE || kind == FLIGHT_RAY);
}

void Fly(EFlight kind, float x, float y, float ground)
{
    if (!on())
        return;
    if (!g_flight.active || g_flight.kind != kind) {
        g_flight.active = true;
        g_flight.kind = kind;
        g_flight.count = 0;
        g_flight.rgb = 0xfff4e0;
        g_flight.bright = 0;
    }
    if (g_flight.count == MOST_FLOWN) {
        memmove(g_flight.at, g_flight.at + 1, (MOST_FLOWN - 1) * sizeof(TFlown));
        --g_flight.count;
    }
    const TFlown flown = { x, y, ground, platform::overlayClock() };
    g_flight.at[g_flight.count++] = flown;
}

// A bolt of fire or magic is bright and has a color; an arrow has none.
void ColorOf(const Bitmap16Bit& screen, const Bitmap16Bit& under, i32 x, i32 y)
{
    if (!on() || g_flight.count != 1)
        return;
    i32 red = 0;
    i32 green = 0;
    i32 blue = 0;
    i32 count = 0;
    for (i32 row = std::max(0, -y); row < under.GetHeight() && y + row < COMBAT_AREA_HEIGHT; ++row) {
        for (i32 column = std::max(0, -x); column < under.GetWidth() && x + column < SCREEN_WIDTH; ++column) {
            const u16 pixel = *screen.GetMap(x + column, y + row);
            if (pixel == *under.GetMap(column, row))
                continue;
            red += (pixel >> 11) * 8;
            green += ((pixel >> 5) & 63) * 4;
            blue += (pixel & 31) * 8;
            ++count;
        }
    }
    if (count < 12)
        return;
    red /= count;
    green /= count;
    blue /= count;
    const i32 most = std::max(red, std::max(green, blue));
    const i32 least = std::min(red, std::min(green, blue));
    if (most < 120 || most - least < 56)
        return;
    const auto full = [most](i32 part) { return static_cast<u32>(part * 255 / most); };
    g_flight.rgb = full(red) << 16 | full(green) << 8 | full(blue);
    g_flight.bright = 1;
}

void Land(float x, float y)
{
    if (!g_flight.active)
        return;
    Fly(g_flight.kind, x, y, 0);
    g_flight.active = false;
}

bool Crash(float x, float y, bool wall, i32 frames)
{
    if (!on())
        return false;
    // The debris has the color of what is there now.
    const Bitmap16Bit& screen = *gpWindowManager->screenBitmap;
    const i32 AROUND = 18;
    i32 red = 0;
    i32 green = 0;
    i32 blue = 0;
    i32 count = 0;
    for (i32 row = std::max(0, static_cast<i32>(y) - AROUND);
         row < std::min<i32>(COMBAT_AREA_HEIGHT, static_cast<i32>(y) + AROUND); ++row) {
        for (i32 column = std::max(0, static_cast<i32>(x) - AROUND);
             column < std::min<i32>(SCREEN_WIDTH, static_cast<i32>(x) + AROUND); ++column, ++count) {
            const u16 pixel = *screen.GetMap(column, row);
            red += (pixel >> 11) * 8;
            green += ((pixel >> 5) & 63) * 4;
            blue += (pixel & 31) * 8;
        }
    }
    count = std::max(1, count);
    const u32 rgb = static_cast<u32>(red / count) << 16 | static_cast<u32>(green / count) << 8
        | static_cast<u32>(blue / count);
    const TPlace at = { x, y, y, 0, 0, 1 };
    add(wall ? SHOW_WALL : SHOW_GROUND, -1, at, spriteTime(frames), rgb);
    return true;
}

bool Busy(u32 now)
{
    if (g_flight.count && now - g_flight.at[g_flight.count - 1].time < TRAIL)
        return true;
    for (i32 i = 0; i < g_count; ++i)
        if (timeOf(g_shows[i], now) < endOf(g_shows[i]))
            return true;
    return false;
}

void Forget()
{
    g_count = 0;
    g_flight.active = false;
    g_flight.count = 0;
}

void Paint(TLightBatch& batch, float strength, u32 now, float shakeX, float shakeY)
{
    const TCanvas canvas = { batch, strength };
    for (i32 i = 0; i < g_count;) {
        TShow show = g_shows[i];
        const float t = timeOf(show, now);
        if (t >= endOf(show)) {
            g_shows[i] = g_shows[--g_count];
            continue;
        }
        ++i;
        if (show.kind == SHOW_CHARM) {
            charm(canvas, show, t, false, shakeX, shakeY);
            continue;
        }
        show.x += shakeX;
        show.y += shakeY;
        paint(canvas, show, t);
    }
    flight(canvas, now, shakeX, shakeY);
}

bool HasBehind(u32 now)
{
    for (i32 i = 0; i < g_count; ++i)
        if (g_shows[i].kind == SHOW_CHARM && timeOf(g_shows[i], now) < spell_charms::END)
            return true;
    return false;
}

bool IsBehind(u32 now, float x, float feet)
{
    for (i32 i = 0; i < g_count; ++i) {
        const TShow& show = g_shows[i];
        if (show.kind == SHOW_CHARM && timeOf(show, now) < spell_charms::END && feet >= show.feet - 2
            && feet - show.feet < 170 && std::abs(x - show.x) < 170)
            return true;
    }
    return false;
}

void PaintBehind(TLightBatch& batch, float strength, u32 now, float shakeX, float shakeY)
{
    const TCanvas canvas = { batch, strength };
    for (i32 i = 0; i < g_count; ++i)
        if (g_shows[i].kind == SHOW_CHARM)
            charm(canvas, g_shows[i], timeOf(g_shows[i], now), true, shakeX, shakeY);
}

}
