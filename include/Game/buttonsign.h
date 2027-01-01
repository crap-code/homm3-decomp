#ifndef HOMM3_BUTTONSIGN_H
#define HOMM3_BUTTONSIGN_H

#include "fixed_ints.h"
#include "Platform/Gamepad.h"

class Bitmap16Bit;

// The signs of a gamepad's buttons, as they look on the one used last
// (platform::padMaker):
//
//              Use Back Side Top   L  R   ZL ZR   Start   Select
//     Xbox      A   B   X    Y     LB RB  LT RT   lines   windows
//     PS5       x   o   []   /\    L1 R1  L2 R2   lines   rays
//     PS4       x   o   []   /\    L1 R1  L2 R2   Options Share
//     Nintendo  A   B   Y    X     L  R   ZL ZR   +       -
//
// The cross is the same for all, with the arm to press filled. The pictures are
// drawn here, and no maker's files are used. Every pixel is opaque, so that
// drawing a sign twice changes nothing.
namespace hint_line {

const i32 SIGN_HEIGHT = 16;
// How far the ring of a button to hold reaches beyond the sign.
const i32 RING = 2;

// The ring fills clockwise from the top while the button is down.
enum EHold {
    TAPPED,
    // Held it does more than tapped: the ring is there only meanwhile.
    CAN_BE_HELD,
    // A dim ring tells all the time that a tap is not enough.
    MUST_BE_HELD
};

struct TSignBox {
    i32 x;
    i32 y;
    i32 width;
    i32 height;
};

// The sign with its upper left corner there. Gives the x behind it. The ring
// stays within the box, if there is one.
i32 DrawSign(platform::Button button, Bitmap16Bit* bitmap, i32 x, i32 y, EHold hold = TAPPED,
             const TSignBox* box = nullptr);
i32 SignWidth(platform::Button button);

// On a picture, with a dark line around it: gold would be lost on gold.
void DrawSignOn(platform::Button button, Bitmap16Bit* bitmap, i32 x, i32 y, EHold hold);
// The same in the lower left corner of a button of the screen.
void DrawSignInCorner(platform::Button button, Bitmap16Bit* bitmap, const TSignBox& of, EHold hold);

// Changes when the sign would look otherwise: another gamepad, or the ring.
u32 SignLook(platform::Button button, EHold hold);

}

#endif
