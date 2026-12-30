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
// off. "atmosphere.ini" in the player's folder has them by name. The game
// writes it if there is none, and reads it again with every new screen.
struct AtmosphereConfig {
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
    float spells;           // the same for fire, ice, missiles and stones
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

extern AtmosphereConfig config;

// The strengths in groups, each off or at one of three levels: what the player
// chooses. A preset has all groups at one level. The settings that belong to no
// group are only in the file.
enum EGroup {
    GROUP_HOUR,
    GROUP_SHADOWS,
    GROUP_BLUR,
    GROUP_LIGHTS,
    GROUP_WEATHER,
    GROUP_SPELLS,
    GROUP_COUNT
};
enum { LEVEL_OTHER = -1, LEVEL_OFF, LEVEL_SUBTLE, LEVEL_NORMAL, LEVEL_VIVID, LEVEL_COUNT };

// Reads the file, which the player may have changed.
void ReadSettings();
// LEVEL_OTHER if the strengths are those of no level.
i32 Level(EGroup group);
i32 Preset();
// They write the file, and the light changes at once.
void SetLevel(EGroup group, i32 level);
void SetPreset(i32 level);

bool On();
// The light belongs to a picture and not to a window. A window is in the list
// before its picture is on the display, or after that, and a closed one may be
// seen until something else is drawn:
//
//     windows     -     | map             | map, hall | map        | map
//     buffer      load. | loading         | hall      | hall       | map
//     display     load. | loading (fades) | hall      | hall       | map
//     light       -     | -               | -         | -          | map
//
// So these tell what the game's buffer has, and ScreenShown what of it the
// display got.
//
// The place itself was drawn: the map, the town, the battlefield.
void SceneDrawn(EAtmosphereView view);
// A window draws itself. Some do before they are opened.
void WindowDrawn(const heroWindow& window, bool opened);
void WindowOpens(const heroWindow& window);
void WindowOpened();
// It is still in the list, and may put back what it stood on.
void WindowCloses(const heroWindow& window);
void WindowClosed();
void WindowDeleted(const heroWindow& window);
// The display got this area of the buffer: notes which light belongs there,
// and which windows it has to stay under.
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
