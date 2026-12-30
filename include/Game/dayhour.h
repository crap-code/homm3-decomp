#ifndef HOMM3_DAYHOUR_H
#define HOMM3_DAYHOUR_H

#include "fixed_ints.h"

class TLightBatch;

// The hour of the day (atmosphere.h). It follows the movement that the
// player's heroes have used, and is one for the map, the towns and battles:
//
//     used    0       0.15 .. 0.45     0.7      0.9     all    the others' turns
//           dawn          day         gold    sunset   night        night
//
// Heroes that sleep do not count. Under the ground there is no day. Nothing in
// the game depends on it, and it changes no pixel of the game's own picture.
namespace day_hour {

// Beams of the sun, or of the moon, from the upper left:
//
//     dawn      day       gold      sunset     night
//     gold      hardly    gold      orange     blue
//      \ \       | |       \ \      `. `.       \ \      (no beam below the ground)
struct TRays {
    float red, green, blue;
    float power;    // of 1
    float lean;     // pixels to the right for each one down
};
TRays Rays();

// Notes the hour of what is on the screen.
void ScreenShown();
// The light goes after the hour, or is there at once on another screen.
void Follow(float seconds, bool atOnce);
// How much of the night there is, 0 to 1. With day_cycle at 0 it is the fixed
// evening of that screen.
float Night(float fixedEvening);
// How much of the light of fires and windows on the map there is: none by day,
// all of it at night and below the ground. With day_cycle at 0 it goes after the
// fixed evening. ahead: of the hour that the light goes toward.
float Lamps(float fixedEvening, bool ahead = false);
// Whether the hour colors this screen, in place of its fixed evening.
bool Moves();
// Colors a place on the screen.
void Paint(TLightBatch& batch, float left, float top, float right, float bottom,
           float strength);

}

#endif
