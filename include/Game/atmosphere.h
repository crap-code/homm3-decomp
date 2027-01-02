#ifndef HOMM3_ATMOSPHERE_H
#define HOMM3_ATMOSPHERE_H

#include "Platform/Rect.h"
#include "fixed_ints.h"

class heroWindow;
struct SLimitData;

// Light, depth and weather over the original's pictures ("Atmosphere" in More
// Options). It changes only looks: it draws no random number of the game's,
// and a battle, a map or a saved game is the same with it and without.
//
//     battlelight, maplight, townlight
//         |                       |
//         v                       v
//     into the picture        over the picture (Platform/Overlay.h)
//     cast shadows, tints,    grade, vignette, glows, bolts, smoke,
//     rims: hard pixels       clouds, particles: smooth and additive
//
// All strengths are of 1 unless a comment says more, and 0 turns an effect
// off. The player's settings have them by name, in the table
// [atmosphere] (docs/porting.md). They are read once, when the first place is shown.
struct AtmosphereConfig {
    // Where there is any of it, 1 or 0. The spells of a battle do not ask.
    float onMap;
    float inTowns;
    float inBattles;
    // Every screen.
    float grade;            // cool shadows, warm lights
    float vignette;         // how much darker the corners are
    float softEdges;        // out of focus at the top and the bottom
    float particles;        // how many embers, flakes, motes
    float dimScreen;        // how much of the dark goes away on a dim display
    float dayCycle;         // the hour that follows the heroes' movement
    // The battle, with its own in place of the first and the fourth above.
    float battleGrade;
    float battleParticles;
    float battleShadow;     // darkness of the shadows that stacks cast
    float shadowHeight;     // their length for each pixel of a stack's height
    float shadowLean;       // how far they lean to the side for each
    float contactShadow;    // darkness under the feet
    float rowTint;          // haze over the back rows
    float spellLight;       // light of spells: glow, rims, swinging shadows
    float lightning;        // drawn bolts in place of the sprites
    float spells;           // the same for all other spells, missiles and stones
    float strikeDim;        // how dark it gets around a struck stack
    float battleHour;       // how much of the hour reaches a battle
    float battleLight;      // torches of a besieged town, lava
    float battleRays;       // beams of the sun or the moon, by the hour
    float hitStop;          // milliseconds that a blow stands still
    float shake;            // pixels
    // The adventure map.
    float mapSoftEdges;
    float mapShadow;        // darkness of the shadows of objects
    float mapLight;         // pools of light at fires, lava, towns
    float mapDusk;          // evening over the map, without the cycle
    float mapClouds;        // darkness of the shadows of clouds
    float mapWater;         // waves, depth, glitter, foam
    float mapSmoke;         // volcanoes, chimneys, the edge of the unknown
    // The town.
    float townParallax;     // how far the buildings follow the pointer
    float townDusk;         // evening over the town, without the cycle
    float townLight;        // windows and torches
    float townRays;         // beams of the sun
};

enum EAtmosphereView {
    ATMOSPHERE_NONE,
    ATMOSPHERE_BATTLE,
    ATMOSPHERE_MAP,
    ATMOSPHERE_TOWN
};

namespace atmosphere {

extern const AtmosphereConfig DEFAULTS;
// The strengths by their names in the settings. The least is 0.
struct TSetting {
    const char* name;
    float AtmosphereConfig::*value;
    float largest;
};
const i32 SETTING_COUNT = 36;
extern const TSetting SETTINGS[SETTING_COUNT];

// What the player chose, without the strengths of a place that has none.
extern AtmosphereConfig config;

// The strengths in groups, each off or at one of three levels: what the player
// chooses. A preset has all groups at one level. The settings that belong to no
// group are only in the settings.
enum EGroup {
    GROUP_HOUR,
    GROUP_SHADOWS,
    GROUP_BLUR,
    GROUP_LIGHTS,
    GROUP_WEATHER,
    GROUP_SPELL_PICTURES,   // the original's or painted ones: any level but off
    GROUP_SPELL_LIGHT,
    GROUP_SPELL_IMPACT,
    GROUP_COUNT
};
enum { LEVEL_OTHER = -1, LEVEL_OFF, LEVEL_SUBTLE, LEVEL_NORMAL, LEVEL_VIVID, LEVEL_COUNT };

// Only the first call reads them.
void ReadSettings();
// Saves them, if something was chosen.
void SaveSettings();
// LEVEL_OTHER if the strengths are those of no level. A preset needs all places.
i32 Level(EGroup group);
i32 Preset();
// The light changes at once, and the settings with SaveSettings.
void SetLevel(EGroup group, i32 level);
// The places stay as they are.
void SetPreset(i32 level);
bool In(EAtmosphereView place);
void SetIn(EAtmosphereView place, bool on);
// The normal preset, in all places.
void SetDefault();

bool On();
// The part of the game's screen that is the place, and not a panel beside it.
RECT PlaceOf(EAtmosphereView view);
// Whether it is the window of a place: the map, the town, the battlefield.
bool IsPlace(const heroWindow& window);
// The display got this area of the buffer (layers.h).
void ScreenShown(const RECT& area);
// The screen goes black. What is only a darker tone stays to the end; whatever
// shines goes out first. After it the buffer may be black too.
void FadesOut();
void FadedOut(bool bufferIsKept);
// The option, or the file, may have changed.
void Changed();
// Which screen the light belongs to now.
EAtmosphereView View();

// Random numbers of its own: 0 to 1, and between two.
float Chance();
float Between(float low, float high);

// 5:6:5 pixels, strength of 256.
inline u16 Blend(u16 under, u16 over, u32 strength)
{
    const u32 MASK = 0x07e0f81f;
    const u32 share = (strength + 4) >> 3;  // of 32
    const u32 a = (under | (static_cast<u32>(under) << 16)) & MASK;
    const u32 b = (over | (static_cast<u32>(over) << 16)) & MASK;
    const u32 mixed = ((a * (32 - share) + b * share) >> 5) & MASK;
    return static_cast<u16>(mixed | (mixed >> 16));
}

// All colors of a palette toward one.
void BlendPalette(u16* palette, u16 over, u32 strength);

}

#endif
