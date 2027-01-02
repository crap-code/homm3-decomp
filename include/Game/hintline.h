#ifndef HOMM3_HINTLINE_H
#define HOMM3_HINTLINE_H

#include "bitmap16.h"
#include "buttonsign.h"
#include "fixed_ints.h"
#include "Platform/Gamepad.h"

class heroWindow;
class textWidget;
class widget;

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

// The signs on the screen's own buttons, in the corner of each:
//
//     +------+      a widget of the class button draws its own (SIGN_IN_CORNER);
//     |  __  |      another one calls NoteSign and draws it where it wants to
//     |(Y)_\ |      (SIGN_OF_ITS_OWN)
//     +------+
//
// A sign in the corner needs Button Hints On Buttons, a player whose turn it is,
// and a button that can be pressed. In a window without a line for hints it is
// there with In Line too (SIGN_WITHOUT_LINE).
enum ESignPlace { SIGN_IN_CORNER, SIGN_WITHOUT_LINE, SIGN_OF_ITS_OWN };
void AddSign(const widget* on, platform::Button button, EHold hold, ESignPlace place);
void RemoveSign(const widget* on);
// Whether a sign is to be drawn now, which Refresh remembers.
bool NoteSign(const widget& on);
// At the end of a button's Draw. One that is dark for now shows none.
void DrawCornerSign(const widget& on, bool isDark = false);

// The window has a button to buy (button::SetBuys), dark or not.
bool BuysHere(const heroWindow& window);

// To be called often: draws the line of the top window again when it should show
// other hints, or none, and its buttons when their signs change.
void Refresh();

}

#endif
