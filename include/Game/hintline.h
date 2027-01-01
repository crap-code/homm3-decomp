#ifndef HOMM3_HINTLINE_H
#define HOMM3_HINTLINE_H

#include "bitmap16.h"
#include "fixed_ints.h"
#include "Platform/Gamepad.h"

class textWidget;

// What the gamepad's buttons do here, in the message line of a screen while
// the line says nothing else and the player holds a gamepad:
//
//     | (Y) Spells   (L) Wait   (R) Defend   (ZL) Info |
//
// The line's text widget draws them (textWidget::SetHints), so they come and
// go with its text.
namespace hint_line {

// Each has only the buttons that do something at that moment. WORLD_HINTS are
// for the map's line while View World is open over it.
enum EHints {
    NO_HINTS,
    MAP_HINTS,
    WORLD_HINTS,
    TOWN_HINTS,
    HERO_HINTS,
    OVERVIEW_HINTS,
    BATTLE_HINTS,
    SPELLBOOK_HINTS,
    EXCHANGE_HINTS,
    CASTLE_HINTS
};

// What a line showed when it was drawn last.
struct TState {
    bool hadText = false;
    // It had a text before, and is empty since then.
    bool waits = false;
    u32 emptySince = 0;
    u32 shown = 0;
};

bool Wanted();

// The open lines, for Refresh. A text widget tells of itself.
void AddLine(const textWidget* line);
void RemoveLine(const textWidget* line);

// In the middle of a box on the bitmap. False when the line's own text is to be
// drawn. The chat's field lies on the line and shows the same.
bool Draw(const textWidget& shown, Bitmap16Bit* bitmap, i32 x, i32 y, i32 width, i32 height);

// The sign of a button. Gives the x behind it.
i32 DrawSign(platform::Button button, Bitmap16Bit* bitmap, i32 x, i32 y);
i32 SignWidth(platform::Button button);
const i32 SIGN_HEIGHT = 16;

// To be called often: draws the line of the top window again when it should show
// other hints, or none.
void Refresh();

}

#endif
