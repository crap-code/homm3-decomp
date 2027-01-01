#include "battlelight.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <cmath>

#include "army.h"
#include "atmosphere.h"
#include "bitmap16.h"
#include "cmbtmgr.h"
#include "csprite.h"
#include "dayhour.h"
#include "drawing.h"
#include "drawprobe.h"
#include "kbwin.h"
#include "lightbatch.h"
#include "lightning.h"
#include "particles.h"
#include "screen.h"
#include "shadowmask.h"
#include "spelleffect_type.h"
#include "spellcharms.h"
#include "spellshow.h"
#include "terrain_type.h"
#include "wingraph.h"
#include "winmgr.h"

namespace battle_light {

namespace {

const i32 AREA_HEIGHT = COMBAT_AREA_HEIGHT;

// The time of a strike, in milliseconds.
const float LEAD = 50;     // the bolt comes down
const float AFTER = 240;   // all that follows the blow
const u32 STRIKE_STEP = 16;
// A bolt takes another shape this often.
const u32 BOLT_CHANGES = 42;

struct TStrike {
    bool active;
    u32 start;
    float fromX, fromY;
    float toX, toY;       // the middle of the stack, or its feet
    float hexX, hexY;     // the ground it stands on
    const army* target;
    u32 seed;
    bool blown;           // its sparks are out
};
TStrike g_strike;

// A spell on several stacks shines on each of them.
struct TPlaces {
    enum { MOST = 8 };
    i32 count;
    float x[MOST];
    float y[MOST];

    void Add(float newX, float newY)
    {
        if (count == MOST)
            return;
        x[count] = newX;
        y[count++] = newY;
    }
    // The one that lights this place.
    i32 Nearest(float toX, float toY) const
    {
        i32 best = 0;
        float least = 1e9f;
        for (i32 i = 0; i < count; ++i) {
            const float dx = x[i] - toX;
            const float dy = y[i] - toY;
            const float distance = dx * dx + dy * dy;
            if (distance < least) {
                least = distance;
                best = i;
            }
        }
        return best;
    }
};

struct TSpellLight {
    u32 start;
    u32 length;
    TPlaces at;
    float power;
    u32 rgb;
    EParticle particle;
    i32 count;            // still to come out
    bool wide;            // over the whole battlefield
};
TSpellLight g_spell;

struct TShake {
    u32 start;
    u32 length;
    float size;
};
TShake g_shake;

// The light of the frame that is drawn, or was drawn last.
struct TFrameLight {
    float power;
    TPlaces at;
    u32 rgb;
    float dim;
    float flash;
    float ring;           // 0 to 1, how far it has come; below 0 for none
    const army* target;
};
const TFrameLight DARK = { 0, { 0, {}, {} }, 0, 0, 0, -1, NULL };
TFrameLight g_frame = DARK;
bool g_unsettled = false;

// Where the ground itself glows.
struct TEmbers {
    float x, y;
    float power;
    float phase;
};
const i32 MOST_EMBERS = 90;
TEmbers g_embers[MOST_EMBERS];
i32 g_emberCount = 0;

TShadowMask g_mask;
TLightning g_bolt;

const AtmosphereConfig& settings()
{
    return atmosphere::config;
}

u16 pack(u32 rgb)
{
    return static_cast<u16>(RGBto16((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff));
}

float inRange(float value)
{
    return std::max<float>(0.0f, std::min<float>(1.0f, value));
}

// The strike's own time stands still for a moment at the blow.
float strikeTime(u32 now)
{
    const float passed = static_cast<float>(static_cast<i32>(now - g_strike.start));
    if (passed < LEAD)
        return std::max<float>(0.0f, passed);
    return std::max<float>(LEAD, passed - settings().hitStop);
}

float spellPower(u32 now)
{
    if (!g_spell.length)
        return 0;
    const float t = static_cast<float>(now - g_spell.start) / static_cast<float>(g_spell.length);
    if (t < 0 || t >= 1)
        return 0;
    return g_spell.power * (t < 0.12f ? t / 0.12f : powf((1 - t) / 0.88f, 1.4f));
}

TFrameLight lightAt(u32 now)
{
    TFrameLight light = DARK;
    if (!atmosphere::On())
        return light;
    if (g_strike.active) {
        const float t = strikeTime(now);
        const float after = inRange((t - LEAD) / AFTER);
        light.power = (t < LEAD ? 0.4f * t / LEAD : powf(1 - after, 1.5f)) * settings().spellLight;
        light.at.Add(g_strike.hexX, g_strike.hexY);
        light.rgb = 0xbfe4ff;
        light.dim = settings().strikeDim * inRange(t / 30) * inRange((1 - after) * 2.2f);
        light.flash = t < LEAD ? 0 : 0.85f * inRange(1 - (t - LEAD) / 110);
        light.ring = t < LEAD ? -1 : after;
        light.target = g_strike.target;
        return light;
    }
    light.power = spellPower(now) * settings().spellLight;
    if (light.power <= 0.02f)
        return DARK;
    light.at = g_spell.at;
    light.rgb = g_spell.rgb;
    return light;
}

// Where a stack's shadow falls, for each pixel of its height.
void direction(float x, float y, float& lean, float& height)
{
    lean = settings().shadowLean;
    height = settings().shadowHeight;
    if (g_frame.power <= 0)
        return;
    const i32 nearest = g_frame.at.Nearest(x, y);
    const float dx = x - g_frame.at.x[nearest];
    const float dy = y - g_frame.at.y[nearest];
    const float distance = sqrtf(dx * dx + dy * dy);
    // The struck stack stands in the light, and keeps its shadow.
    const float share = inRange(g_frame.power * 1.4f) * inRange(distance / 60)
        * inRange(1.35f - distance / 620);
    const float awayX = dx / (distance + 1) * 0.95f;
    const float awayY = -dy / (distance + 1) * 0.55f;
    lean += (awayX - lean) * share;
    height += (awayY - height) * share;
}

SLimitData drawnArea()
{
    SLimitData area = combatManager::CombatAreaLimits;
    if (gpCombatManager->LimitToExtent)
        area.Clip(gpCombatManager->Extent);
    return area;
}

bool hasShadow(const army& stack)
{
    return stack.stdIcon && stack.armyType != eCreatureArrowTower && stack.currFrameIndex >= 0
        && stack.currFrameIndex < stack.stdIcon->GetNumFrames(stack.currFrameType);
}

i32 leftOf(const army& stack, i32 x)
{
    return stack.facing == FACING_LEFT ? x - (stack.stdIcon->GetWidth() - army::OFFSET_X)
                                       : x - army::OFFSET_X;
}

// The feet of a stack: their middle and half their width.
void feet(const army& stack, i32 x, float& middle, float& half)
{
    middle = static_cast<float>(x);
    if (stack.Is(creatureDoubleWide))
        middle += stack.facing == FACING_LEFT ? -COMBAT_HEX_WIDTH / 2 : COMBAT_HEX_WIDTH / 2;
    const float width = static_cast<float>(stack.stdIcon->GetCroppedWidth(cs_wait, 0));
    half = std::max<float>(16.0f, std::min<float>(stack.Is(creatureDoubleWide) ? 46.0f : 27.0f, width * 0.36f));
}

void cast(army& stack, i32 x, i32 y)
{
    if (!hasShadow(stack))
        return;
    stack.AddMovement(x, y);
    float middle;
    float half;
    feet(stack, x, middle, half);
    float lean;
    float height;
    direction(middle, static_cast<float>(y), lean, height);
    g_mask.Cast(*stack.stdIcon, stack.currFrameType, stack.currFrameIndex, leftOf(stack, x),
                y - army::OFFSET_Y, stack.facing == FACING_LEFT, y, lean, height,
                settings().battleShadow);
    const bool flies = stack.Is(creatureFlyingArmy) && stack.currFrameType == cs_walk;
    if (!stack.Is(creatureDead) && !flies)
        g_mask.Contact(middle, static_cast<float>(y) - 2, half, half * 0.3f,
                       settings().contactShadow);
}

// A pixel around the area is known too, for soft edges.
void beginShadows(const SLimitData& area)
{
    g_mask.Begin(SLimitData(area.iMinX - 1, area.iMinY - 1, area.iMaxX + 1, area.iMaxY + 1));
}

void finishShadows(const SLimitData& area)
{
    g_mask.Soften();
    g_mask.Blend(gpWindowManager->screenBitmap, pack(0x0c0a22), area);
}

struct TEffectLight {
    i32 effect;
    u32 rgb;
    float power;
    u32 length;
    EParticle particle;
    i32 count;
    float shake;
    bool wide;
};

const u32 FIRE = 0xff8a30;
const u32 ICE = 0x78ccff;
const u32 HOLY = 0xffe2a0;
const u32 SILVER = 0xe4e4ec;   // the orbs that raise the dead
const u32 DEATH = 0x7cff80;
const u32 MAGIC = 0xb488ff;

const TEffectLight g_effects[] = {
    { eSpellEffectFireblast, FIRE, 1, 900, PARTICLE_EMBER, 60, 0.7f, false },
    { eSpellEffectFirestorm, FIRE, 1, 1700, PARTICLE_EMBER, 200, 1, true },
    { eSpellEffectSpontaneousCombustion, FIRE, 1, 900, PARTICLE_EMBER, 50, 0.6f, false },
    { eSpellEffectMeteorShower, 0xffa050, 1, 1100, PARTICLE_EMBER, 60, 1, false },
    { eSpellEffectLandMineExplosion, FIRE, 1, 700, PARTICLE_EMBER, 40, 0.6f, false },
    { eSpellEffectFireShield, FIRE, 0.7f, 800, PARTICLE_EMBER, 20, 0, false },
    { eSpellEffectFrostRing, ICE, 1, 900, PARTICLE_SNOW, 60, 0.3f, false },
    { eSpellEffectIceRay_Burst, ICE, 0.9f, 700, PARTICLE_SNOW, 30, 0.2f, false },
    { eSpellEffectLightning_Dust, 0x9cc4ff, 0.5f, 600, PARTICLE_EMBER, 14, 0, false },
    { eSpellEffectChainLightning_Dust, 0x9cc4ff, 0.5f, 600, PARTICLE_EMBER, 14, 0, false },
    { eSpellEffectMagicBolt_Burst, MAGIC, 0.9f, 650, PARTICLE_EMBER, 24, 0.2f, false },
    { eSpellEffectDisruptiveRay_Burst, MAGIC, 0.8f, 650, PARTICLE_EMBER, 20, 0, false },
    { eSpellEffectDeathRipple, 0xff4030, 0.6f, 1000, PARTICLE_FIREFLY, 30, 0, false },
    { eSpellEffectDecay, 0xff5040, 0.7f, 800, PARTICLE_FIREFLY, 16, 0, false },
    { eSpellEffectDeathCloud, DEATH, 0.7f, 800, PARTICLE_FIREFLY, 20, 0, false },
    { eSpellEffectAnimateDead, SILVER, 0.35f, 1000, PARTICLE_FIREFLY, 26, 0, false },
    { eSpellEffectPrayer, HOLY, 0.8f, 1000, PARTICLE_FIREFLY, 24, 0, false },
    { eSpellEffectBless, HOLY, 0.8f, 1000, PARTICLE_FIREFLY, 20, 0, false },
    { eSpellEffectCure, HOLY, 0.8f, 1000, PARTICLE_FIREFLY, 20, 0, false },
    { eSpellEffectResurrection, SILVER, 0.4f, 1200, PARTICLE_FIREFLY, 36, 0, false },
    { eSpellEffectSacrifice_Resurrect, SILVER, 0.4f, 1200, PARTICLE_FIREFLY, 36, 0, false },
    { eSpellEffectSacredBreath, HOLY, 0.9f, 1000, PARTICLE_FIREFLY, 30, 0, false },
    { eSpellEffectShield, 0x80a8ff, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectAirShield, 0xc0e8ff, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectProtectionFromAir, 0xc8e4ff, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectProtectionFromWater, 0x60b0ff, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectProtectionFromFire, FIRE, 0.6f, 800, PARTICLE_EMBER, 16, 0, false },
    { eSpellEffectProtectionFromEarth, 0xd8a868, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectAntiMagic, 0xb0ffc0, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectBacklash, 0xc0d8ff, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectMagicResistance, 0xc0d8ff, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectDispel, 0x90a0ff, 0.6f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectFortune, HOLY, 0.6f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectMirth, HOLY, 0.6f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectMisfortune, 0x708070, 0.25f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectSorrow, 0x706080, 0.25f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectFear, 0x80407c, 0.3f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectCurse, 0xff4830, 0.4f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectWeakness, 0x80ff60, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectAcidBreath, 0xffc040, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectBerserk, 0xff3828, 0.6f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectFrenzy, 0xff5030, 0.6f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectSlayer, 0xffa050, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectDeathBlow, 0xffa050, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectSacrifice_Slay, 0xffc050, 0.9f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectDrainLife, 0x50f070, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectPoison, DEATH, 0.5f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectDeathStare, DEATH, 0.4f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectFirewall_1, FIRE, 0.8f, 800, PARTICLE_EMBER, 16, 0, false },
    { eSpellEffectFirewall_2, FIRE, 0.9f, 800, PARTICLE_EMBER, 16, 0, false },
    { eSpellEffectFirewall_3, FIRE, 1, 800, PARTICLE_EMBER, 16, 0, false },
    { eSpellEffectForcefield_2, 0x7088ff, 0.6f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { eSpellEffectForcefield_3, 0x7088ff, 0.7f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { spell_charms::CHARM_BLOODLUST, 0xff2c20, 0.7f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { spell_charms::CHARM_TELEPORT_OUT, 0xc0c0ff, 0.7f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { spell_charms::CHARM_TELEPORT_IN, 0xc0c0ff, 0.8f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { spell_charms::CHARM_CLONE, 0x90ffe8, 0.6f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { spell_charms::CHARM_SUMMON_FIRE, FIRE, 0.9f, 800, PARTICLE_EMBER, 16, 0, false },
    { spell_charms::CHARM_SUMMON_EARTH, 0xe0b060, 0.6f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { spell_charms::CHARM_SUMMON_WATER, 0x60d0ff, 0.7f, 800, PARTICLE_FIREFLY, 8, 0, false },
    { spell_charms::CHARM_SUMMON_AIR, 0xe0f0ff, 0.7f, 800, PARTICLE_FIREFLY, 8, 0, false }
};
const TEffectLight g_otherEffect = { eSpellEffectNone, 0xc4ccff, 0.45f, 700, PARTICLE_FIREFLY, 8, 0,
                                     false };

// A stack in the picture, row by row, and what a spell has left on the ground.
struct TStanding {
    float x;
    float feet;
    std::vector<RECT> rows;
};
struct TLasting {
    spell_charms::ELasting kind;
    float x;
    float feet;
};
// What was drawn is kept until it is on the display: the light is painted there.
struct TPlacesNow {
    bool fresh;
    std::vector<TStanding> stacks;
    std::vector<TLasting> lasting;
};
TPlacesNow g_drawn;
TPlacesNow g_shown;

void outline(const army& stack, i32 x, i32 y, std::vector<RECT>& rows)
{
    const CSpriteFrame& picture = *const_cast<army&>(stack).stdIcon->GetFrame(stack.currFrameType, stack.currFrameIndex);
    const bool flipped = stack.facing == FACING_LEFT;
    const i32 width = picture.GetCroppedWidth();
    const i32 left = leftOf(stack, x) + (flipped ? stack.stdIcon->GetWidth() - picture.GetCroppedX() - width
                                                 : picture.GetCroppedX());
    const i32 top = y - army::OFFSET_Y + picture.GetCroppedY();
    CSpriteFrame::TSpan spans[64];
    std::vector<size_t> above;   // the runs of the last row
    std::vector<size_t> here;
    for (i32 row = 0; row < picture.GetCroppedHeight(); ++row) {
        const i32 count = picture.GetSpans(row, spans, 64);
        here.clear();
        for (i32 i = 0; i < count; ++i) {
            RECT run = { left + (flipped ? width - spans[i].end : spans[i].first), top + row,
                         left + (flipped ? width - spans[i].first : spans[i].end), top + row + 1 };
            run.left = std::max<i32>(run.left, 0);
            run.right = std::min<i32>(run.right, SCREEN_WIDTH);
            if (run.left >= run.right || run.top < 0 || run.top >= AREA_HEIGHT)
                continue;
            // A piece goes on down while its edges stay within a pixel.
            const auto same = [&](size_t old) {
                return std::abs(rows[old].left - run.left) <= 1 && std::abs(rows[old].right - run.right) <= 1;
            };
            const auto found = std::find_if(above.begin(), above.end(), same);
            if (found != above.end()) {
                rows[*found].bottom = run.bottom;
                here.push_back(*found);
            } else {
                here.push_back(rows.size());
                rows.push_back(run);
            }
        }
        std::swap(above, here);
    }
}

bool lastingOf(const combatManager::TObstacle& obstacle, spell_charms::ELasting& kind)
{
    switch (obstacle.dispel_effect) {
    case eSpellEffectDispelFirewall_1:
    case eSpellEffectDispelFirewall_2:
    case eSpellEffectDispelFirewall_3: kind = spell_charms::LASTING_FIRE; return true;
    case eSpellEffectDispelForcefield_2:
    case eSpellEffectDispelForcefield_3: kind = spell_charms::LASTING_FORCE; return true;
    case eSpellEffectDispelQuicksand: kind = spell_charms::LASTING_SAND; return true;
    case eSpellEffectDispelLandMine: kind = spell_charms::LASTING_MINE; return true;
    default: return false;
    }
}

bool showsSpells()
{
    return atmosphere::On() && settings().spells > 0;
}

void shake(float size, u32 length)
{
    g_shake.start = platform::overlayClock();
    g_shake.length = length;
    g_shake.size = size * settings().shake;
}

// The frames of a strike, drawn as fast as the display takes them. None of the
// game's own random numbers is drawn here.
bool play(float fromX, float fromY, army& target)
{
    if (!DrawsBolts())
        return false;
    const hexcell& hex = gpCombatManager->cell[target.gridIndex];
    g_strike.active = true;
    g_strike.start = platform::overlayClock();
    g_strike.fromX = fromX;
    g_strike.fromY = fromY;
    g_strike.toX = static_cast<float>(target.MidX());
    g_strike.toY = static_cast<float>(target.MidY());
    g_strike.hexX = static_cast<float>(target.MidX());
    g_strike.hexY = static_cast<float>(hex.refY) - 6;
    g_strike.target = &target;
    g_strike.seed = static_cast<u32>(atmosphere::Chance() * 1e6f) + 1;
    g_strike.blown = false;
    g_spell.length = 0;
    // The clock may have moved on by more than a step in a slow frame.
    while (strikeTime(platform::overlayClock()) < LEAD + AFTER) {
        const u32 next = GameTime::Get() + STRIKE_STEP;
        gpCombatManager->DrawFrame();
        GameTime::DelayTil(next);
    }
    g_strike.active = false;
    g_strike.target = NULL;
    gpCombatManager->DrawFrame();
    return true;
}

}

bool CastsShadows()
{
    return atmosphere::On() && settings().battleShadow > 0;
}

bool TakeLight()
{
    const TFrameLight before = g_frame;
    g_frame = lightAt(platform::overlayClock());
    if (before.power > 0 || before.dim > 0 || g_frame.power > 0 || g_frame.dim > 0)
        g_unsettled = true;
    return g_unsettled;
}

void Shown(const RECT& part)
{
    if (part.left <= 0 && part.top <= 0 && part.right >= SCREEN_WIDTH
        && part.bottom >= COMBAT_AREA_HEIGHT)
        g_unsettled = false;
    if (g_drawn.fresh) {
        std::swap(g_drawn, g_shown);
        g_drawn.fresh = false;
    }
}

void Forget()
{
    spell_show::Forget();
    g_spell.length = 0;
    g_strike.active = false;
    if (g_frame.power > 0 || g_frame.dim > 0)
        g_unsettled = true;
    g_frame = DARK;
}

// Molten rock is red and has no blue. Every square with some of it is a light.
void findEmbers(const Bitmap16Bit* ground)
{
    g_emberCount = 0;
    if (gpCombatManager->combatTerrain != eTerrainLava)
        return;
    const i32 SQUARE = 32;
    for (i32 top = COMBAT_GRID_TOP; top + SQUARE <= AREA_HEIGHT; top += SQUARE) {
        for (i32 left = 0; left + SQUARE <= SCREEN_WIDTH; left += SQUARE) {
            i32 count = 0;
            i32 sumX = 0;
            i32 sumY = 0;
            for (i32 y = top; y < top + SQUARE; ++y) {
                const u16* const pixels = ground->GetMap(0, y);
                for (i32 x = left; x < left + SQUARE; ++x) {
                    const i32 red = (pixels[x] >> 11) * 8;
                    const i32 blue = (pixels[x] & 31) * 8;
                    const i32 green = ((pixels[x] >> 5) & 63) * 4;
                    if (red < 88 || red - blue < 56 || red - green < 56)
                        continue;
                    ++count;
                    sumX += x;
                    sumY += y;
                }
            }
            if (count < 7 || g_emberCount == MOST_EMBERS)
                continue;
            TEmbers& ember = g_embers[g_emberCount++];
            ember.x = static_cast<float>(sumX) / static_cast<float>(count);
            ember.y = static_cast<float>(sumY) / static_cast<float>(count);
            ember.power = std::min<float>(1.0f, 0.25f + static_cast<float>(count) / 90);
            ember.phase = fmodf(ember.x * 0.731f + ember.y * 1.177f, 6.283f);
        }
    }
}

// Beams that come from the left, as the shadows of the stacks fall to the right.
// They light the ground in its own colors and hang in the air a little:
//
//     under * (1 + 0.9 * ray) + 0.55 * ray * (1 - under)
//         = under * (1 + 0.35 * ray) + 0.55 * ray
//
// A net leans as they do, so that a beam runs down its columns.
void paintRays(TLightBatch& batch, float strength, u32 now)
{
    const day_hour::TRays rays = day_hour::Rays();
    const float power = strength * settings().battleRays * rays.power * 0.55f;
    if (power <= 0.004f)
        return;
    struct TBeam {
        float x, half, bright, speed, phase;
    };
    static const TBeam beams[] = {
        { -330, 46, 0.70f, 0.090f, 0.0f }, { -190, 74, 1.00f, 0.070f, 2.1f },
        { -20, 40, 0.75f, 0.110f, 4.4f },  { 120, 84, 0.95f, 0.060f, 1.2f },
        { 330, 50, 0.80f, 0.100f, 3.3f },  { 500, 70, 0.70f, 0.080f, 5.6f }
    };
    const i32 COLUMNS = 110;
    const i32 ROWS = 8;
    const float height = static_cast<float>(AREA_HEIGHT);
    const float first = -rays.lean * height;
    const float step = (static_cast<float>(SCREEN_WIDTH) - first) / COLUMNS;
    const float time = static_cast<float>(now % 14400000) / 1000;
    static float light[ROWS + 1][COLUMNS + 1];
    for (i32 row = 0; row <= ROWS; ++row) {
        const float down = static_cast<float>(row) / ROWS;
        const float wide = 1 + down * height / 600;
        const float left = powf(1 - down, 0.6f) * power;
        for (i32 column = 0; column <= COLUMNS; ++column)
            light[row][column] = 0;
        for (const TBeam& beam : beams) {
            const float sway = sinf(time * beam.speed + beam.phase);
            const float breath = 0.86f + 0.14f * sinf(time * beam.speed * 2.3f + beam.phase * 1.7f);
            for (i32 column = 0; column <= COLUMNS; ++column) {
                const float away = (first + step * static_cast<float>(column) - beam.x - 16 * sway)
                    / (beam.half * wide);
                if (away > -2 && away < 2)
                    // Brighter along a line right of its middle.
                    light[row][column] += beam.bright * breath * left
                        * (expf(-2.6f * away * away)
                           + 0.35f * expf(-14 * (away - 0.4f) * (away - 0.4f)));
            }
        }
    }
    const auto part = [](float share) {
        return static_cast<u32>(255 * inRange(share) + 0.5f);
    };
    for (i32 pass = 0; pass < 2; ++pass) {
        const bool multiplies = pass == 0;
        batch.Use(LIGHT_PLAIN, multiplies ? platform::overlayMultiplies : platform::overlayAdds);
        const u32 rgb = part(rays.red) << 16 | part(rays.green) << 8 | part(rays.blue);
        const auto corner = [&](i32 row, i32 column) {
            const float ray = light[row][column];
            const float y = height * static_cast<float>(row) / ROWS;
            // With an alpha of 0 the factor is the color and 1 more.
            const float more = 0.35f * ray;
            const u32 color = multiplies
                ? part(rays.red * more) << 16 | part(rays.green * more) << 8 | part(rays.blue * more)
                : lightColor(rgb, 0.55f * ray);
            const platform::OverlayPoint point = {
                static_cast<float>(first + step * static_cast<float>(column) + rays.lean * y), y, 0, 0, color
            };
            return point;
        };
        for (i32 row = 0; row < ROWS; ++row) {
            for (i32 column = 0; column < COLUMNS; ++column) {
                if (light[row][column] + light[row][column + 1] + light[row + 1][column]
                        + light[row + 1][column + 1] < 0.004f)
                    continue;
                const platform::OverlayPoint corners[4] = {
                    corner(row, column), corner(row, column + 1),
                    corner(row + 1, column), corner(row + 1, column + 1)
                };
                batch.Quad(corners);
            }
        }
    }
}

// What gives light all the time: brighter the later it is.
void paintLamps(TLightBatch& batch, float strength, u32 now, float shakeX, float shakeY)
{
    const float night = day_hour::Night(0) * settings().battleHour;
    const float light = strength * settings().battleLight * (0.35f + 0.65f * night);
    if (light <= 0)
        return;
    const float time = static_cast<float>(now % 14400000) / 1000;
    batch.Use(LIGHT_GLOW, platform::overlayAdds);
    for (i32 i = 0; i < g_emberCount; ++i) {
        const TEmbers& ember = g_embers[i];
        const float breath = 0.75f + 0.25f * sinf(time * 0.9f + ember.phase);
        batch.Glow(ember.x + shakeX, ember.y + shakeY, 58, 40,
                   lightColor(0xff4a12, 0.34f * light * ember.power * breath));
    }
    if (!gpCombatManager->combatTown || !gpCombatManager->fortificationLevel)
        return;
    // Torches burn on what still stands of the walls.
    static const TWallTargetId lit[] = { eTargetUpperTower, eTargetGate, eTargetLowerTower,
                                         eTargetMainBuilding };
    for (const TWallTargetId id : lit) {
        const combatManager::TWallTarget& place = combatManager::wallTargets[id];
        // A fort has a gate only, a citadel the keep, a castle its towers.
        const i32 needs = id == eTargetGate ? eFortificationFort
                        : id == eTargetMainBuilding ? eFortificationCitadel : eFortificationCastle;
        if (gpCombatManager->fortificationLevel < needs || gpCombatManager->get_wall_strength(id) <= 0)
            continue;
        const float phase = static_cast<float>(id) * 1.9f;
        const float flicker = 0.86f + 0.09f * sinf(time * 6.3f + phase)
                            + 0.05f * sinf(time * 15.1f + phase * 2);
        const float x = place.hit_x + shakeX;
        const float y = place.hit_y + shakeY;
        batch.Glow(x, y, 130, 92, lightColor(0xff8a34, 0.40f * light * flicker));
        batch.Glow(x, y, 36, 36, lightColor(0xffc070, 0.42f * light * flicker));
    }
}

// The row at which the forest, the hills or the sky end and the field begins.
struct TFarEnd {
    const char* background;
    i32 row;
};
const TFarEnd g_farEnds[] = {
    { "CmBkBch.pcx", 70 },  { "CmBkCF.pcx", 72 },   { "CmBkCur.pcx", 80 },  { "CmBkDes.pcx", 72 },
    { "CmBkDrDd.pcx", 74 }, { "CmBkDrMt.pcx", 74 }, { "CmBkDrTr.pcx", 84 }, { "CmBkEF.pcx", 36 },
    { "CmBkFF.pcx", 88 },   { "CmBkGrMt.pcx", 74 }, { "CmBkGrTr.pcx", 78 }, { "CmBkHG.pcx", 68 },
    { "CmBkLava.pcx", 80 }, { "CmBkLP.pcx", 84 },   { "CmBkMag.pcx", 90 },  { "CmBkMC.pcx", 60 },
    { "CmBkRgh.pcx", 70 },  { "CmBkRK.pcx", 78 },   { "CmBkSnMt.pcx", 66 }, { "CmBkSnTr.pcx", 86 },
    { "CmBkSwmp.pcx", 88 }
};

// 0 for a siege, a ship and a cave, which have nothing far away.
static i32 farEnd()
{
    for (const TFarEnd& end : g_farEnds)
        if (strcmp(end.background, gpCombatManager->cBkgName) == 0)
            return end.row;
    return 0;
}

static float rising(float value, float from, float to)
{
    const float share = std::clamp<float>((value - from) / (to - from), 0.0f, 1.0f);
    return share * share * (3 - 2 * share);
}

// An open field lies between what is far away and the front edge:
//
//     forest   out of focus, a little darker and hazy
//     -------------------------------------------------- end
//     field    sharp, lighter in the middle
//     front    a little out of focus and darker
//
// The hour colors it all afterwards. Only the ground is touched, never what
// stands on it.
static void deepenField(Bitmap16Bit* ground, i32 end, float soft)
{
    const i32 MOST = 9;              // pixels to each side that count
    const float FAR_RADIUS = 2.9f;
    const float NEAR_RADIUS = 0.9f;
    const i32 NEAR = 50;             // rows at the front
    const i32 HEIGHT = COMBAT_AREA_HEIGHT;
    const float HAZE[3] = { 96, 122, 140 };
    // 5:6:5 has few steps for so soft a picture: they are spread over pixels.
    static const u8 order[4][4] = {
        { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 }
    };

    // The sharp picture, each row blurred to the sides when it is first asked for.
    struct TRow {
        i32 y;
        float light[3][SCREEN_WIDTH];
    };
    static TRow rows[2 * MOST + 1];
    for (TRow& row : rows)
        row.y = -1;

    const auto radiusAt = [&](i32 y) {
        const float way = static_cast<float>(y - end);
        return soft * (FAR_RADIUS * (1 - rising(way, -10, 28))
                       + NEAR_RADIUS * rising(static_cast<float>(y), HEIGHT - NEAR, HEIGHT));
    };
    // The share of each pixel, from the middle outwards. All sum up to 1.
    const auto weigh = [&](float radius, float (&shares)[MOST + 1]) {
        if (radius < 0.3f) {
            shares[0] = 1;
            return 0;
        }
        const i32 reach = std::min(MOST, static_cast<i32>(std::ceil(radius * 3)));
        float sum = 0;
        for (i32 i = 0; i <= reach; ++i) {
            const float way = static_cast<float>(i) / radius;
            shares[i] = expf(-0.5f * way * way);
            sum += i ? 2 * shares[i] : shares[i];
        }
        for (i32 i = 0; i <= reach; ++i)
            shares[i] /= sum;
        return reach;
    };
    static u16 sharp[COMBAT_AREA_HEIGHT][SCREEN_WIDTH];
    for (i32 y = 0; y < HEIGHT; ++y)
        memcpy(sharp[y], ground->GetMap(0, y), sizeof(sharp[y]));

    const auto rowAt = [&](i32 wanted) -> const TRow& {
        const i32 y = std::clamp<i32>(wanted, 0, HEIGHT - 1);
        TRow& row = rows[y % (2 * MOST + 1)];
        if (row.y == y)
            return row;
        row.y = y;
        static float wide[3][SCREEN_WIDTH + 2 * MOST];
        for (i32 x = 0; x < SCREEN_WIDTH + 2 * MOST; ++x) {
            const u16 pixel = sharp[y][std::clamp<i32>(x - MOST, 0, SCREEN_WIDTH - 1)];
            wide[0][x] = static_cast<float>(pixel >> 11) * (255.0f / 31);
            wide[1][x] = static_cast<float>((pixel >> 5) & 63) * (255.0f / 63);
            wide[2][x] = static_cast<float>(pixel & 31) * (255.0f / 31);
        }
        float shares[MOST + 1];
        const i32 reach = weigh(radiusAt(y), shares);
        for (i32 c = 0; c < 3; ++c) {
            const float* const from = wide[c] + MOST;
            for (i32 x = 0; x < SCREEN_WIDTH; ++x)
                row.light[c][x] = from[x] * shares[0];
            for (i32 i = 1; i <= reach; ++i)
                for (i32 x = 0; x < SCREEN_WIDTH; ++x)
                    row.light[c][x] += (from[x - i] + from[x + i]) * shares[i];
        }
        return row;
    };

    static float across[SCREEN_WIDTH];
    for (i32 x = 0; x < SCREEN_WIDTH; ++x) {
        const float way = static_cast<float>(x - SCREEN_WIDTH / 2) / 380;
        across[x] = expf(-way * way);
    }
    for (i32 y = 0; y < HEIGHT; ++y) {
        float shares[MOST + 1];
        const i32 reach = weigh(radiusAt(y), shares);
        static float light[3][SCREEN_WIDTH];
        for (i32 i = -reach; i <= reach; ++i) {
            const TRow& row = rowAt(y + i);
            const float share = shares[std::abs(i)];
            for (i32 c = 0; c < 3; ++c)
                for (i32 x = 0; x < SCREEN_WIDTH; ++x)
                    light[c][x] = (i == -reach ? 0 : light[c][x]) + row.light[c][x] * share;
        }

        const float field = rising(static_cast<float>(y - end), -14, 41);
        const float front = rising(static_cast<float>(y), HEIGHT - 76, HEIGHT);
        const float deep = static_cast<float>(y - 300) / 190;
        const float middle = expf(-deep * deep);
        const float haze = soft * 0.10f * (1 - field);
        u16* const pixels = ground->GetMap(0, y);
        for (i32 x = 0; x < SCREEN_WIDTH; ++x) {
            const float lit = (0.88f + 0.22f * middle * across[x]) * (1 - 0.12f * front);
            const float gain = 1 + soft * (lit * field + 0.84f * (1 - field) - 1);
            const float step = (static_cast<float>(order[y & 3][x & 3]) + 0.5f) / 16;
            const auto part = [&](i32 c, i32 most) {
                const float value = std::min<float>(255.0f, light[c][x] * gain + HAZE[c] * haze);
                return std::min(most, static_cast<i32>(value * static_cast<float>(most) / 255 + step));
            };
            pixels[x] = static_cast<u16>(part(0, 31) << 11 | part(1, 63) << 5 | part(2, 31));
        }
    }
}

// Out of focus at the top and the bottom, as in the other places, but in the
// picture of the ground alone: what stands on it stays sharp. An open field
// goes by where it begins; a siege, a ship and a cave by the edges:
//
//     strength   1 |\\          /|
//                  |  \\______/  |
//                  top          bottom
static void softenGround(Bitmap16Bit* ground)
{
    const float soft = std::min<float>(1.0f, atmosphere::config.softEdges);
    if (soft <= 0 || !atmosphere::In(ATMOSPHERE_BATTLE))
        return;
    if (const i32 end = farEnd()) {
        deepenField(ground, end, soft);
        return;
    }
    const i32 EDGE = COMBAT_AREA_HEIGHT / 9;
    const i32 REACH = 2;
    // The rows as they were, for the pixels around one that has changed.
    static u16 before[2 * REACH + 1][SCREEN_WIDTH];
    const auto keep = [&](i32 y) {
        const i32 row = std::clamp<i32>(y, 0, COMBAT_AREA_HEIGHT - 1);
        memcpy(before[(y + REACH) % (2 * REACH + 1)], ground->GetMap(0, row), sizeof(before[0]));
    };
    const auto soften = [&](i32 from, i32 to) {
        for (i32 y = from - REACH; y < from + REACH; ++y)
            keep(y);
        for (i32 y = from; y < to; ++y) {
            keep(y + REACH);
            const i32 way = std::min(y, COMBAT_AREA_HEIGHT - 1 - y);
            const float strength = soft * static_cast<float>(EDGE - way) / static_cast<float>(EDGE);
            const i32 part = static_cast<i32>(256 * std::min<float>(1.0f, strength * 2.5f));
            // The middle counts more where the blur begins.
            const i32 middle = 1 + static_cast<i32>(24 * (1 - strength));
            const i32 total = 24 + middle;
            u16* const pixels = ground->GetMap(0, y);
            for (i32 x = 0; x < SCREEN_WIDTH; ++x) {
                const u16 own = before[(y + REACH) % (2 * REACH + 1)][x];
                i32 red = (own >> 11) * (middle - 1);
                i32 green = ((own >> 5) & 63) * (middle - 1);
                i32 blue = (own & 31) * (middle - 1);
                for (const auto& row : before) {
                    for (i32 dx = -REACH; dx <= REACH; ++dx) {
                        const u16 pixel = row[std::clamp<i32>(x + dx, 0, SCREEN_WIDTH - 1)];
                        red += pixel >> 11;
                        green += (pixel >> 5) & 63;
                        blue += pixel & 31;
                    }
                }
                const auto mix = [&](i32 sum, i32 sharp) {
                    return (sum * part / total + sharp * (256 - part) + 128) >> 8;
                };
                pixels[x] = static_cast<u16>(mix(red, own >> 11) << 11 | mix(green, (own >> 5) & 63) << 5
                                             | mix(blue, own & 31));
            }
        }
    };
    soften(0, EDGE);
    soften(COMBAT_AREA_HEIGHT - EDGE, COMBAT_AREA_HEIGHT);
}

void ShadeGround(Bitmap16Bit* ground)
{
    if (!atmosphere::On())
        return;
    findEmbers(ground);
    softenGround(ground);
    if (settings().rowTint <= 0)
        return;
    // 5:6:5 has few steps for so faint a change: they are spread over
    // sixteen pixels.
    static const u8 order[4][4] = {
        { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 }
    };
    const u16 haze = pack(0x8e9cc4);
    const i32 END = COMBAT_GRID_TOP + 6 * COMBAT_HEX_ROW_STEP;
    for (i32 y = 0; y < END; ++y) {
        u16* const pixels = ground->GetMap(0, y);
        const float strength = settings().rowTint * 0.7f * 256
            * static_cast<float>(END - y) / static_cast<float>(END);
        for (i32 x = 0; x < SCREEN_WIDTH; ++x) {
            const u32 steps = static_cast<u32>(strength * 2 + order[y & 3][x & 3]) / 16;
            if (steps)
                pixels[x] = atmosphere::Blend(pixels[x], haze, steps * 8);
        }
    }
}

void DrawShadows()
{
    if (!CastsShadows() || gpCombatManager->ComputeExtentOnly)
        return;
    const SLimitData area = drawnArea();
    if (area.IsEmpty())
        return;
    beginShadows(area);
    for (i32 index = 0; index < COMBAT_GRID_CELLS; ++index) {
        const hexcell& hex = gpCombatManager->cell[index];
        for (i32 body = 0; body < hex.iBodiesInHex; ++body) {
            army* const dead = hex.get_dead_army(body);
            if (hex.deadPartOfDouble[body] != dead->facing)
                cast(*dead, hex.refX, hex.refY);
        }
        if (!hex.HasArmy())
            continue;
        army* const stack = hex.get_army();
        if (!stack->LetsPretendImNotHere && hex.partOfDouble != stack->facing)
            cast(*stack, hex.refX, hex.refY);
    }
    finishShadows(area);
}

void DrawShadowOf(army& stack, i32 x, i32 y)
{
    if (!CastsShadows() || gpCombatManager->ComputeExtentOnly)
        return;
    const SLimitData area = drawnArea();
    if (area.IsEmpty())
        return;
    beginShadows(area);
    cast(stack, x, y);
    finishShadows(area);
}

void IncludeShadow(const army& stack, i32 x, i32 y, SLimitData& extent)
{
    if (!CastsShadows() || !hasShadow(stack))
        return;
    SLimitData bounds = TShadowMask::Bounds(
        *stack.stdIcon, stack.currFrameType, stack.currFrameIndex, leftOf(stack, x),
        y - army::OFFSET_Y, stack.facing == FACING_LEFT, y, settings().shadowLean,
        settings().shadowHeight);
    float middle;
    float half;
    feet(stack, x, middle, half);
    bounds.Include(SLimitData(static_cast<i32>(middle - half) - 1, y - 17,
                              static_cast<i32>(middle + half) + 1, y + 13));
    bounds.Clip(combatManager::CombatAreaLimits);
    if (!bounds.IsEmpty())
        extent.Include(bounds);
}

void KeepPlaces()
{
    g_drawn.stacks.clear();
    g_drawn.lasting.clear();
    g_drawn.fresh = true;
    if (!showsSpells())
        return;
    for (const combatManager::TObstacle& obstacle : gpCombatManager->Obstacles) {
        spell_charms::ELasting kind;
        if (!lastingOf(obstacle, kind) || !gpCombatManager->IsObstacleShown(obstacle))
            continue;
        const hexcell& hex = gpCombatManager->cell[obstacle.grid_index];
        g_drawn.lasting.push_back({ kind, static_cast<float>(hex.refX), static_cast<float>(hex.refY) });
    }
    if (g_drawn.lasting.empty() && !spell_show::HasBehind(platform::overlayClock()))
        return;
    for (i32 index = 0; index < COMBAT_GRID_CELLS; ++index) {
        const hexcell& hex = gpCombatManager->cell[index];
        if (!hex.HasArmy())
            continue;
        army* const stack = hex.get_army();
        if (stack->LetsPretendImNotHere || hex.partOfDouble == stack->facing || !hasShadow(*stack))
            continue;
        i32 x = hex.refX;
        i32 y = hex.refY;
        stack->AddMovement(x, y);
        g_drawn.stacks.push_back({ static_cast<float>(stack->MidX()), static_cast<float>(y), {} });
        outline(*stack, x, y, g_drawn.stacks.back().rows);
    }
}

void DrawStrike()
{
    if (g_frame.dim <= 0 || gpCombatManager->ComputeExtentOnly)
        return;
    const SLimitData area = drawnArea();
    Bitmap16Bit* const screen = gpWindowManager->screenBitmap;
    const u16 night = pack(0x0a0828);
    const u32 dim = static_cast<u32>(g_frame.dim * 256);
    for (i32 y = area.iMinY; y <= area.iMaxY; ++y) {
        u16* const pixels = screen->GetMap(0, y);
        for (i32 x = area.iMinX; x <= area.iMaxX; ++x)
            pixels[x] = atmosphere::Blend(pixels[x], night, dim);
    }

    if (g_frame.ring >= 0) {
        // It lies on the ground: twice as wide as deep.
        const float radius = 12 + 84 * powf(g_frame.ring, 0.6f);
        const float thick = 5 + 7 * g_frame.ring;
        const float bright = 0.9f * (1 - g_frame.ring);
        const u16 light = pack(0xc8f0ff);
        const i32 reach = static_cast<i32>(radius + thick) + 1;
        const i32 middleX = static_cast<i32>(g_frame.at.x[0]);
        const i32 middleY = static_cast<i32>(g_frame.at.y[0]);
        for (i32 dy = -reach / 2; dy <= reach / 2; ++dy) {
            const i32 y = middleY + dy;
            if (y < area.iMinY || y > area.iMaxY)
                continue;
            u16* const pixels = screen->GetMap(0, y);
            const i32 last = std::min(area.iMaxX, middleX + reach);
            for (i32 x = std::max(area.iMinX, middleX - reach); x <= last; ++x) {
                const float dx = static_cast<float>(x - middleX);
                const float far = std::abs(sqrtf(dx * dx + static_cast<float>(4 * dy * dy)) - radius);
                if (far < thick)
                    pixels[x] = atmosphere::Blend(pixels[x], light,
                                                  static_cast<u32>(bright * (1 - far / thick) * 256));
            }
        }
    }

    if (g_frame.target) {
        army& target = *const_cast<army*>(g_frame.target);
        const hexcell& hex = gpCombatManager->cell[target.gridIndex];
        // It was drawn before, in its row.
        const draw_probe::Pause pause(true);
        target.DrawToBuffer(hex.refX, hex.refY, 0);
    }
    // The numbers stay as they are, to be read.
    const draw_probe::Pause pause(true);
    for (i32 index = 0; index < COMBAT_GRID_CELLS; ++index) {
        const hexcell& hex = gpCombatManager->cell[index];
        if (!hex.HasArmy())
            continue;
        army* const stack = hex.get_army();
        if (stack != g_frame.target && !stack->LetsPretendImNotHere && hex.partOfDouble != stack->facing)
            stack->DrawToBuffer(hex.refX, hex.refY, 1);
    }
}

TStackColors::TStackColors(const army& stack, u16* palette, i32 y)
    : rimX(0), rimY(0), rimColor(0), m_palette(palette), m_changed(false)
{
    if (!atmosphere::On() || gpCombatManager->ComputeExtentOnly)
        return;
    const float row = static_cast<float>(y - COMBAT_GRID_TOP) / COMBAT_HEX_ROW_STEP - 1;
    // Strongest in row 0, little more than half of it in row 2, none from row 8.
    const float haze = settings().rowTint
        * (row < 2 ? 1 - 0.22f * std::max<float>(0.0f, row) : 0.56f * inRange((8 - row) / 6));
    const bool struck = g_frame.target == &stack;
    const float flash = struck ? g_frame.flash : 0;
    if (haze > 0.01f || flash > 0.01f) {
        memcpy(m_saved, palette, sizeof(m_saved));
        m_changed = true;
        if (haze > 0.01f)
            atmosphere::BlendPalette(palette, pack(0x8e9cc4), static_cast<u32>(haze * 256));
        if (flash > 0.01f)
            atmosphere::BlendPalette(palette, pack(0xf0fbff), static_cast<u32>(flash * 256));
    }

    if (g_frame.power < 0.15f || stack.Is(creatureDead))
        return;
    const i32 nearest = g_frame.at.Nearest(static_cast<float>(stack.MidX()),
                                           static_cast<float>(stack.BottomY()));
    const float dx = g_frame.at.x[nearest] - static_cast<float>(stack.MidX());
    const float dy = g_frame.at.y[nearest] - static_cast<float>(stack.BottomY());
    const float distance = sqrtf(dx * dx + dy * dy);
    const float light = struck ? g_frame.power : g_frame.power * inRange(1.2f - distance / 240);
    if (light < 0.2f)
        return;
    const i32 wide = struck || light > 0.6f ? 2 : 1;
    rimX = dx < -8 ? -wide : wide;
    rimY = -1;
    // Less light is a darker edge, not a thinner one.
    rimColor = atmosphere::Blend(pack(0x20183c), pack(g_frame.rgb),
                                 static_cast<u32>(inRange(light * 1.3f) * 256));
}

TStackColors::~TStackColors()
{
    if (m_changed)
        memcpy(m_palette, m_saved, sizeof(m_saved));
}

bool DrawsBolts()
{
    return atmosphere::On() && settings().lightning > 0 && !gpCombatManager->IsQuickCombat();
}

bool Strike(army& target)
{
    const float x = static_cast<float>(target.MidX());
    return play(x + atmosphere::Between(-90, 90), -30, target);
}

bool StrikeFrom(i32 x, i32 y, army& target)
{
    return play(static_cast<float>(x), static_cast<float>(y), target);
}

static void light(i32 effect, float x, float y)
{
    const TEffectLight* shine = &g_otherEffect;
    for (const TEffectLight& known : g_effects)
        if (known.effect == effect)
            shine = &known;
    g_spell.start = platform::overlayClock();
    g_spell.length = shine->length;
    g_spell.at.count = 0;
    g_spell.at.Add(x, y);
    g_spell.power = shine->power;
    g_spell.rgb = shine->rgb;
    g_spell.particle = shine->particle;
    g_spell.count = shine->count;
    g_spell.wide = shine->wide;
    if (shine->shake > 0)
        shake(shine->shake * 0.7f, 420);
}

static bool lights(i32 effect)
{
    return atmosphere::On() && effect >= 0 && !gpCombatManager->IsQuickCombat();
}

// The sprite is loaded by now, and tells how long the show lasts.
static i32 spriteFrames()
{
    return gpCombatManager->gCurLoadedSpellIcon ? gpCombatManager->gCurLoadedSpellIcon->GetNumFrames() : 1;
}

static void show(i32 effect, const army& stack, i32 frames)
{
    const float side = stack.facing == FACING_LEFT ? -1.0f : 1.0f;
    const spell_show::TPlace at = {
        static_cast<float>(stack.MidX()), static_cast<float>(stack.MidY()), static_cast<float>(stack.BottomY()),
        static_cast<float>(stack.BottomY() - stack.TopY()), stack.Is(creatureDoubleWide) ? 42.0f : 30.0f,
        side
    };
    spell_show::Start(effect, at, frames);
}

// On the ground, whose middle is a little above the feet of who would stand there.
static void show(i32 effect, float x, float y, i32 frames)
{
    const float feet = y + 14;
    const spell_show::TPlace at = { x, y, feet, 0, 30, 1 };
    spell_show::Start(effect, at, frames);
}

void Spell(i32 effect, i32 x, i32 y)
{
    if (!lights(effect))
        return;
    light(effect, static_cast<float>(x), static_cast<float>(y));
    show(effect, static_cast<float>(x), static_cast<float>(y), spriteFrames());
}

void Spell(i32 effect, const army& target)
{
    if (!lights(effect))
        return;
    light(effect, static_cast<float>(target.MidX()), static_cast<float>(target.BottomY() - 14));
    show(effect, target, spriteFrames());
}

void Charm(i32 effect, const army& target, i32 frames)
{
    if (!lights(effect) || !showsSpells())
        return;
    light(effect, static_cast<float>(target.MidX()), static_cast<float>(target.BottomY() - 14));
    show(effect, target, frames);
}

void Charm(i32 effect, i32 hex, bool doubleWide, i32 facing, i32 frames)
{
    if (!lights(effect) || !showsSpells() || hex < 0 || hex >= COMBAT_GRID_CELLS)
        return;
    const float side = facing == FACING_LEFT ? -1.0f : 1.0f;
    const float x = static_cast<float>(gpCombatManager->cell[hex].refX)
        + (doubleWide ? side * COMBAT_HEX_WIDTH / 2 : 0);
    const float feet = static_cast<float>(gpCombatManager->cell[hex].refY);
    light(effect, x, feet - 14);
    const float middle = feet - 40;
    const spell_show::TPlace at = { x, middle, feet, 80, doubleWide ? 42.0f : 30.0f, side };
    spell_show::Start(effect, at, frames);
}

void Burst(i32 effect, const army& target, i32 frames)
{
    if (!lights(effect))
        return;
    const float x = static_cast<float>(target.MidX());
    const float y = static_cast<float>(target.BottomY() - 14);
    light(effect, x, y);
    show(effect, x, y, frames);
}

void SpellOn(i32 effect, const bool (&stacks)[2][20])
{
    if (!lights(effect))
        return;
    TPlaces at = {};
    for (i32 side = 0; side < combatManager::NUM_SIDES; ++side) {
        for (i32 slot = 0; slot < gpCombatManager->numArmies[side]; ++slot) {
            if (!stacks[side][slot])
                continue;
            const army& stack = gpCombatManager->Armies[side][slot];
            at.Add(static_cast<float>(stack.MidX()), static_cast<float>(stack.BottomY() - 14));
            show(effect, stack, spriteFrames());
        }
    }
    if (!at.count)
        return;
    light(effect, at.x[0], at.y[0]);
    g_spell.at = at;
}

void Shock(bool wall)
{
    if (atmosphere::On())
        shake(wall ? 0.8f : 0.3f, wall ? 360 : 200);
}

bool Busy(u32 now)
{
    return g_strike.active || spellPower(now) > 0 || Shakes(now)
        || spell_show::Busy(now);
}

void Shake(u32 now, float& x, float& y)
{
    x = y = 0;
    const u32 passed = now - g_shake.start;
    if (!g_shake.length || passed >= g_shake.length)
        return;
    const float t = static_cast<float>(passed);
    // Dies away, and is exactly nothing at its end.
    const float size = g_shake.size * expf(-t / 90) * (1 - t / static_cast<float>(g_shake.length));
    x = size * cosf(t * 0.115f);
    y = size * 0.7f * sinf(t * 0.142f + 0.6f);
}

bool Shakes(u32 now)
{
    float x;
    float y;
    Shake(now, x, y);
    return std::abs(x) >= 0.5f || std::abs(y) >= 0.5f;
}

// Whole pixels, less of them in the distance:
//
//     y = 0     sky and hills    a fifth
//     86        the grid begins
//     180       the third row    all of it
void RowShift(i32 y, u32 now, i32& dx, i32& dy)
{
    float shakeX;
    float shakeY;
    Shake(now, shakeX, shakeY);
    const float share = 0.2f + 0.8f * inRange(static_cast<float>(y - COMBAT_GRID_TOP) / 94);
    dx = static_cast<i32>(floorf(shakeX * share + 0.5f));
    dy = static_cast<i32>(floorf(shakeY * share + 0.5f));
}

void Displace(u16* pixels, i32 width, u32 now)
{
    static std::vector<u16> before;
    before.assign(pixels, pixels + static_cast<ptrdiff_t>(width) * AREA_HEIGHT);
    const i32 left = (width - SCREEN_WIDTH) / 2;
    for (i32 y = 0; y < AREA_HEIGHT; ++y) {
        i32 dx;
        i32 dy;
        RowShift(y, now, dx, dy);
        const i32 row = std::max(0, std::min(AREA_HEIGHT - 1, y - dy));
        const u16* const from = &before[static_cast<size_t>(row) * width + left];
        u16* const to = pixels + static_cast<ptrdiff_t>(y) * width + left;
        const i32 first = std::max(0, dx);
        const i32 end = SCREEN_WIDTH + std::min(0, dx);
        memcpy(to + first, from + first - dx, static_cast<size_t>(end - first) * sizeof(u16));
        for (i32 x = 0; x < first; ++x)
            to[x] = from[0];
        for (i32 x = end; x < SCREEN_WIDTH; ++x)
            to[x] = from[SCREEN_WIDTH - 1];
    }
}

bool HasBehind(u32 now)
{
    return showsSpells() && (!g_shown.lasting.empty() || spell_show::HasBehind(now));
}

void PaintBehind(TLightBatch& batch, float strength, u32 now, std::vector<RECT>& stacks)
{
    float shakeX;
    float shakeY;
    Shake(now, shakeX, shakeY);
    const float seconds = static_cast<float>(now % 14400000) / 1000;
    for (const TLasting& left : g_shown.lasting)
        spell_charms::PaintLasting(batch, strength, left.kind, left.x + shakeX, left.feet + shakeY, seconds);
    spell_show::PaintBehind(batch, strength, now, shakeX, shakeY);
    stacks.clear();
    for (const TStanding& stack : g_shown.stacks) {
        bool covered = spell_show::IsBehind(now, stack.x, stack.feet);
        for (size_t i = 0; i < g_shown.lasting.size() && !covered; ++i)
            covered = stack.feet >= g_shown.lasting[i].feet - 2
                && stack.feet - g_shown.lasting[i].feet < 150 && std::abs(stack.x - g_shown.lasting[i].x) < 150;
        if (!covered)
            continue;
        for (const RECT& row : stack.rows) {
            i32 dx;
            i32 dy;
            RowShift(row.top, now, dx, dy);
            stacks.push_back({ row.left + dx, row.top + dy, row.right + dx, row.bottom + dy });
        }
    }
}

void Emit(TParticles& particles, float seconds, u32 now)
{
    const float many = settings().battleParticles;
    if (many <= 0)
        return;
    if (g_strike.active && !g_strike.blown && strikeTime(now) >= LEAD) {
        g_strike.blown = true;
        particles.Burst(PARTICLE_SPARK, static_cast<i32>(34 * many), g_strike.toX, g_strike.toY,
                        260, 1.6f, 0xa8dcff, 1, 0.45f, 1);
        particles.Burst(PARTICLE_EMBER, static_cast<i32>(14 * many), g_strike.hexX, g_strike.hexY,
                        60, 1.8f, 0x90b0ff, 0.9f, 0.9f, 1.4f);
    }
    if (settings().spellLight > 0 && spellPower(now) > 0 && g_spell.count > 0) {
        // All of them in the first half of the light.
        const i32 count = std::min(g_spell.count, 1 + static_cast<i32>(
            static_cast<float>(g_spell.count) * seconds * 5 * many));
        g_spell.count -= count;
        for (i32 i = 0; i < count; ++i) {
            const i32 place = std::min(g_spell.at.count - 1,
                static_cast<i32>(atmosphere::Chance() * static_cast<float>(g_spell.at.count)));
            const float x = g_spell.wide ? atmosphere::Between(0, SCREEN_WIDTH)
                                         : g_spell.at.x[place] + atmosphere::Between(-46, 46);
            const float y = g_spell.wide ? atmosphere::Between(80, static_cast<float>(AREA_HEIGHT))
                                         : g_spell.at.y[place] + atmosphere::Between(-34, 14);
            const bool falls = g_spell.particle == PARTICLE_SNOW;
            particles.Add(g_spell.particle, x, y, atmosphere::Between(-30, 30),
                          falls ? atmosphere::Between(-20, 45) : atmosphere::Between(-85, -20),
                          atmosphere::Between(1.2f, 2.6f), g_spell.rgb, 1,
                          atmosphere::Between(0.6f, 1.5f), 1.4f);
        }
    }

    // What always hangs in the air here. About this many at a time.
    if (!atmosphere::In(ATMOSPHERE_BATTLE))
        return;
    EParticle kind = PARTICLE_DUST;
    u32 rgb = 0xfff0c8;
    float amount = 26;
    float vx = 7;
    float vy = -3;
    float alpha = 0.4f;
    switch (gpCombatManager->combatTerrain) {
    case eTerrainSnow:
        kind = PARTICLE_SNOW;
        rgb = 0xffffff;
        amount = 60;
        vx = -14;
        vy = 42;
        alpha = 0.6f;
        break;
    case eTerrainLava:
        kind = PARTICLE_EMBER;
        rgb = 0xff8030;
        amount = 34;
        vy = -32;
        alpha = 0.8f;
        break;
    case eTerrainSwamp:
        kind = PARTICLE_FIREFLY;
        rgb = 0xc8ff80;
        amount = 16;
        alpha = 0.7f;
        break;
    case eTerrainSubterranean:
        rgb = 0xb0a0ff;
        break;
    default:
        break;
    }
    const float LIFE = 7;
    if (atmosphere::Chance() < amount * many * seconds / LIFE)
        particles.Add(kind, atmosphere::Between(-20, SCREEN_WIDTH + 20),
                      kind == PARTICLE_SNOW ? atmosphere::Between(-20, 380)
                                            : atmosphere::Between(60, static_cast<float>(AREA_HEIGHT)),
                      vx * atmosphere::Between(0.5f, 1.5f), vy * atmosphere::Between(0.5f, 1.5f),
                      atmosphere::Between(0.9f, 1.8f), rgb, alpha,
                      LIFE * atmosphere::Between(0.7f, 1.3f), 1.4f);
}

void PaintDusk(TLightBatch& batch, float strength)
{
    day_hour::Paint(batch, 0, 0, SCREEN_WIDTH, static_cast<float>(AREA_HEIGHT),
                    strength * settings().battleHour);
}

void Paint(TLightBatch& batch, float strength, u32 now)
{
    float shakeX;
    float shakeY;
    Shake(now, shakeX, shakeY);
    paintRays(batch, strength, now);
    paintLamps(batch, strength, now, shakeX, shakeY);
    spell_show::Paint(batch, strength, now, shakeX, shakeY);
    if (g_strike.active) {
        const float t = strikeTime(now);
        if (t >= LEAD && t < LEAD + 40 && settings().shake > 0
            && now - g_shake.start > static_cast<u32>(AFTER))
            shake(1, static_cast<u32>(AFTER));
        const float after = inRange((t - LEAD) / AFTER);
        const float light = strength * settings().spellLight;
        const float glow = (t < LEAD ? 0.3f * t / LEAD : powf(1 - after, 2)) * light;
        batch.Use(LIGHT_GLOW, platform::overlayAdds);
        batch.Glow(g_strike.hexX + shakeX, g_strike.hexY + shakeY, 210, 105,
                   lightColor(0x5a78ff, 0.55f * glow));
        batch.Glow(g_strike.toX + shakeX, g_strike.toY + shakeY, 80, 80,
                   lightColor(0xb0e0ff, 0.75f * glow));
        // It is out before the ring has gone, and flickers until then.
        const float gone = inRange((t - LEAD) / 190);
        const u32 shape = static_cast<u32>(t) / BOLT_CHANGES;
        const float flicker = shape % 3 == 2 ? 0.55f : 1;
        const float bright = t < LEAD ? 0.7f : (1 - gone) * flicker;
        if (bright > 0) {
            const float dx = g_strike.toX - g_strike.fromX;
            const float dy = g_strike.toY - g_strike.fromY;
            g_bolt.Make(g_strike.fromX, g_strike.fromY, g_strike.toX, g_strike.toY,
                        std::max<float>(12.0f, sqrtf(dx * dx + dy * dy) * 0.16f), g_strike.seed + shape);
            g_bolt.Draw(batch, bright * strength * inRange(settings().lightning),
                        t < LEAD ? t / LEAD : 1, shakeX, shakeY);
        }
        return;
    }
    const float power = spellPower(now) * settings().spellLight * strength;
    if (power <= 0)
        return;
    const float size = g_spell.wide ? 620.0f : 190.0f;
    batch.Use(LIGHT_GLOW, platform::overlayAdds);
    const i32 places = g_spell.wide ? 1 : g_spell.at.count;
    for (i32 i = 0; i < places; ++i) {
        const float x = (g_spell.wide ? SCREEN_WIDTH / 2.0f : g_spell.at.x[i]) + shakeX;
        const float y = (g_spell.wide ? AREA_HEIGHT / 2.0f : g_spell.at.y[i]) + shakeY;
        batch.Glow(x, y, size, size * 0.6f, lightColor(g_spell.rgb, 0.42f * power));
        batch.Glow(x, y - 20, size * 0.4f, size * 0.4f, lightColor(g_spell.rgb, 0.35f * power));
    }
}

}
