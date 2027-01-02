#ifndef HOMM3_SPELLSHOW_H
#define HOMM3_SPELLSHOW_H

#include "Platform/Utf8.h"
#include "fixed_ints.h"

class Bitmap16Bit;
class TLightBatch;

// Spells, missiles and the stones of a siege, painted over the battle in place
// of the original's sprites (atmosphere.h, "spells"). Each show is a function of
// its time alone: it needs no frame before this one, and draws none of the
// game's random numbers. The game waits as long as it does for the sprite; what
// is left then, mostly smoke, goes on over the next turn.
//
//     Start ---> flash, fire, shards ---> [the sprite would end] ---> smoke
namespace spell_show {

// Where a spell is seen: on a stack, or on the ground with no height.
struct TPlace {
    float x, y;         // the middle
    float feet;
    float height;
    float radius;       // half as wide as what stands there
    float side;         // 1 if it looks to the right, else -1
};

// Whether the sprite of a TSpellEffectID stays away.
bool Replaces(i32 effect);
// The effect is one of TSpellEffectID or of spell_charms. The sprite has this
// many frames.
void Start(i32 effect, const TPlace& at, i32 frames);

enum EFlight {
    FLIGHT_ARROW,       // the sprite flies, with a trail in its own color
    FLIGHT_MAGIC,       // a magic arrow, without a sprite
    FLIGHT_ICE,
    FLIGHT_RAY,         // Disrupting Ray, without a sprite
    FLIGHT_STONE        // the sprite, over its shadow
};
// Which kind the original's sprite is, by its name.
EFlight KindOf(utf8::View spriteName);
// Whether the missile is painted here alone.
bool Hides(EFlight kind);
// It is at this place now, its middle. ground is how far below that its shadow
// falls.
void Fly(EFlight kind, float x, float y, float ground);
// Finds the light of a missile that is on the screen now, over this background.
void ColorOf(const Bitmap16Bit& screen, const Bitmap16Bit& under, i32 x, i32 y);
// It has come to the target.
void Land(float x, float y);
// A stone hits a wall, or only the ground. False if the sprite has to do it.
bool Crash(float x, float y, bool wall, i32 frames);

bool Busy(u32 now);
void Forget();
void Paint(TLightBatch& batch, float strength, u32 now, float shakeX, float shakeY);
// Some of them go around a stack. What is behind it is painted first, and the
// stack put back over that. HasBehind also tells whether one is at this place.
bool HasBehind(u32 now);
bool IsBehind(u32 now, float x, float feet);
void PaintBehind(TLightBatch& batch, float strength, u32 now, float shakeX, float shakeY);

}

#endif
