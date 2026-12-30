#ifndef HOMM3_MAPLIGHT_H
#define HOMM3_MAPLIGHT_H

#include "Platform/PlatformTypes.h"

#include "fixed_ints.h"

class TLightBatch;
class TParticles;

// The light of the adventure map (atmosphere.h). The shadows are part of the
// map's picture. The rest lies over it, and knows the map only from the last
// time that it was drawn:
//
//     DrawSquares ---> DrawShadows
//     MapDrawn    ---> notes fires, shores, the edge of the unknown
//     ScreenShown ---> what was noted is on the display now
//     Paint       ---> any number of times
//
// Nothing here tells of a square that the player has not seen.
namespace map_light {

bool CastsShadows();
// All shadows in a part of the screen, over the ground and below everything
// that stands. The square start_x, start_y is at the view's origin.
void DrawShadows(i32 start_x, i32 start_y, i32 z, const RECT& part);
// The kept shadows, before the pictures of the map's objects go.
void ForgetShadows();
void MapDrawn();
// whole: all of the map, and not a small part.
void ScreenShown(bool whole);

void Emit(TParticles& particles, float seconds);
// How much of a spark is behind a hero, a boat or a creature, 0 to 1.
float Behind(float x, float y, float radius);
// Evening first, below the particles; then the light.
// Whether the map shows what is under the ground.
bool Underground();
void PaintDusk(TLightBatch& batch, float strength);
void Paint(TLightBatch& batch, float strength, u32 now);

}

#endif
