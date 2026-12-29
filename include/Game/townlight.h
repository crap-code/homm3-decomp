#ifndef HOMM3_TOWNLIGHT_H
#define HOMM3_TOWNLIGHT_H

#include "fixed_ints.h"

class TLightBatch;
class TParticles;
class townObject;

// The depth and the light of a town (atmosphere.h). Its picture is made of
// layers that go against the pointer, the near ones farther than the far ones:
//
//     pointer ->
//                 sky, mountains     <- 0.1
//                 distant towers    <-- 0.25
//                 most buildings  <---- 0.45
//                 the foreground <----- 0.6   at most 5 pixels
//
// The places to click stay where they were.
namespace town_light {

// Goes a step after the pointer. True if the town has to be drawn for it.
bool Follow();
// Everything goes back to its place, for a picture that needs it there.
void Settle();
void PanoramaShift(i32& x, i32& y);
void ShiftOf(const townObject& object, i32& x, i32& y);
// The town is in the buffer: looks for its windows if a building is new.
void TownDrawn();

void Emit(TParticles& particles, float seconds);
void ParticleShift(float& x, float& y);
// Evening first, below the particles; then the light.
void PaintDusk(TLightBatch& batch, float strength);
void Paint(TLightBatch& batch, float strength, u32 now);

}

#endif
