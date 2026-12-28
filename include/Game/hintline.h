#ifndef HOMM3_HINTLINE_H
#define HOMM3_HINTLINE_H

#include "bitmap16.h"
#include "fixed_ints.h"
#include "Platform/Gamepad.h"

// What the gamepad's buttons do here, in the message line of a screen while
// the line says nothing else and the player holds a gamepad:
//
//     | (Y) Spells   (L) Wait   (R) Defend   (ZL) Info |
//
// The line's text widget draws them (textWidget::SetHints), so they come and
// go with its text.
namespace hint_line {

enum EHints { NO_HINTS, MAP_HINTS, TOWN_HINTS, BATTLE_HINTS, SPELLBOOK_HINTS };

bool Wanted();

// In the middle of a box on the bitmap.
void Draw(EHints which, Bitmap16Bit* bitmap, i32 x, i32 y, i32 width, i32 height);

// The sign of a button. Gives the x behind it.
i32 DrawSign(platform::Button button, Bitmap16Bit* bitmap, i32 x, i32 y);
i32 SignWidth(platform::Button button);
const i32 SIGN_HEIGHT = 16;

// To be called often: draws the line of the top window again when the player
// takes the gamepad or lets go of it.
void Refresh();

}

#endif
