#ifndef HOMM3_PLATFORM_TOUCH_H
#define HOMM3_PLATFORM_TOUCH_H

#include "fixed_ints.h"
#include "PlatformTypes.h"

// What a touch screen needs to know of the game, besides what a gamepad does
// (Gamepad.h). The host tells one gesture from another (src/Platform/Touch.h):
//
//     host                             game (src/Game/gamepad.cpp)
//     a finger moves -- scrollsAt ---> is there something that it pulls along?
//         no:  it drags with the left button
//         yes: it scrolls as a gamepad's stick does
//     two fingers ----- zoom --------> another scale, around their place
namespace platform {

inline bool (PLATFORM_CALL* scrollsAt)(i32 x, i32 y) = nullptr;

// The world view that many scales closer, or further away below 0, with the
// same square of the map at that place. Closer than the closest scale the
// adventure map will show that square there; the host closes the view then.
inline void (PLATFORM_CALL* zoom)(i32 x, i32 y, i32 steps) = nullptr;

}

#endif
