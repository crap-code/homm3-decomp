#ifndef HOMM3_SPELLCHARMS_H
#define HOMM3_SPELLCHARMS_H

#include "fixed_ints.h"

class TLightBatch;

// What a spell does at one stack or one place, painted in depth: the thing that
// the original's sprite shows (a shield, a chalice, an eagle) is solid and turns,
// and what goes around a stack passes behind it:
//
//     behind   far half of a whirl, light on the ground      z < 0
//     stack    [its own pixels once more]                    z = 0
//     front    near half, the thing itself, sparks           z > 0
//
// Each is a function of its time alone and draws no random number of the game.
namespace spell_charms {

// Beside those of TSpellEffectID, for spells that have no sprite.
enum {
    CHARM_BLOODLUST = 100,
    CHARM_TELEPORT_OUT,
    CHARM_TELEPORT_IN,
    CHARM_CLONE,
    CHARM_SUMMON_FIRE,
    CHARM_SUMMON_EARTH,
    CHARM_SUMMON_WATER,
    CHARM_SUMMON_AIR
};

struct TCharm {
    i32 effect;
    float t;        // 0 to 1 while the original's sprite plays; it may go on to END
    float x;
    float feet;     // where it stands on the screen
    float height;
    float radius;   // of a circle around it
    float side;     // 1 if it looks to the right, else -1
    u32 seed;
};
const float END = 1.4f;

bool Knows(i32 effect);
// Those that lie on the ground last as long as they need, not as their sprite.
float LengthOf(i32 effect, float ofSprite);
void Paint(TLightBatch& batch, float strength, bool behind, const TCharm& charm);

// What stays on the battlefield after such a spell, over its sprite.
enum ELasting { LASTING_FIRE, LASTING_FORCE, LASTING_SAND, LASTING_MINE };
void PaintLasting(TLightBatch& batch, float strength, ELasting kind, float x, float feet, float seconds);

}

#endif
