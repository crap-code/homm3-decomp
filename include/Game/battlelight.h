#ifndef HOMM3_BATTLELIGHT_H
#define HOMM3_BATTLELIGHT_H

#include "Platform/PlatformTypes.h"

#include <vector>

#include "fixed_ints.h"
#include "struct.h"

class army;
class Bitmap16Bit;
class CSprite;
class TLightBatch;
class TParticles;
namespace platform { class OverlayPainter; }

// The light of a battle (atmosphere.h). One spell gives light at a time:
//
//     Strike     dim ---> bolt grows ---> blow, stands still ---> ring, shake
//     Spell            glow comes up ---> dies away
//
// A frame takes the light once, as it begins, so that all it draws agrees.
// While there is any, a frame draws the whole battlefield: every shadow swings
// away from it.
namespace battle_light {

// Whether stacks cast their own shadows, in place of those in their sprites.
bool CastsShadows();
// combatManager::DrawFrame begins. True if the light is not as it was.
bool TakeLight();
// A part of the picture is on the display now. Until the whole battlefield has
// been shown in the last light, some of it may be in an older one.
void Shown(const RECT& part);
// Whoever keeps a picture of the battlefield wants it without a passing light.
void Forget();

// The haze over the far ground, and what lies behind it out of focus.
void ShadeGround(Bitmap16Bit* ground);
// All shadows, over the ground and below everything that stands.
void DrawShadows();
void DrawShadowOf(army& stack, i32 x, i32 y);
void IncludeShadow(const army& stack, i32 x, i32 y, SLimitData& extent);
// All is drawn now: remembers where the stacks and what spells have left are.
void KeepPlaces();
// The dark, the ring and the struck stack once more, over all others.
void DrawStrike();

// The colors of a stack while it is drawn: haze, and the flash of a blow.
class TStackColors {
public:
    TStackColors(const army& stack, u16* palette, i32 y);
    ~TStackColors();
    // How far the bright edge shows behind the stack; 0, 0 for none.
    i32 rimX;
    i32 rimY;
    u16 rimColor;

private:
    TStackColors(const TStackColors&);
    TStackColors& operator=(const TStackColors&);
    u16* m_palette;
    bool m_changed;
    u16 m_saved[256];
};

// Whether bolts are drawn here and not by combatManager::DoBolt.
bool DrawsBolts();
// Plays a bolt from the sky, or from another place, down to the end. False
// where the original's sprite has to do it.
bool Strike(army& target);
bool StrikeFrom(i32 x, i32 y, army& target);
// A spell's picture starts here. The effect is one of TSpellEffectID.
void Spell(i32 effect, i32 x, i32 y);
void Spell(i32 effect, const army& target);
// The same at a stack that a shot has set on fire, with a sprite of so many frames.
void Burst(i32 effect, const army& target, i32 frames);
// A spell that the original shows without a sprite (spell_charms), for as long
// as a sprite of so many frames would take. The hex is where a stack that looks
// this way will stand.
void Charm(i32 effect, const army& target, i32 frames);
void Charm(i32 effect, i32 hex, bool doubleWide, i32 facing, i32 frames);
// On several stacks: the light stands between them.
void SpellOn(i32 effect, const bool (&stacks)[2][20]);

// A stone came down, on a wall or on the ground.
void Shock(bool wall);

// For the smooth part.
bool Busy(u32 now);
bool Shakes(u32 now);
void Shake(u32 now, float& x, float& y);
void Displace(u16* pixels, i32 width, u32 now);
// How far it moves this row.
void RowShift(i32 y, u32 now, i32& dx, i32& dy);
// The hour, over the battlefield.
void PaintDusk(TLightBatch& batch, float strength);
// What of the spells is behind the stacks. Gives where the picture has to be put
// back over it.
bool HasBehind(u32 now);
void PaintBehind(TLightBatch& batch, float strength, u32 now, std::vector<RECT>& stacks);
void Emit(TParticles& particles, float seconds, u32 now);
void Paint(TLightBatch& batch, float strength, u32 now);

}

#endif
