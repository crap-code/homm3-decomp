#ifndef HOMM3_ADDITIONS_H
#define HOMM3_ADDITIONS_H

#include "fixed_ints.h"
#include "Platform/Settings.h"

// What this port adds to the original game, and the player can turn off. They
// change how the game looks and what it tells, never its rules, its random
// draws or a saved game.
//
//     cmake options --> DefaultAdditions --> the windows --> gAdditions
//                                                |                ^
//                                                +--> settings ---+
//
// "Combat Options" has those of a battle, and "More Options" the others.
// All are 0 or 1 unless a comment says more.
struct TAdditions {
    i32 wideScreen;       // "Wide Screen"
    i32 softShadows;      // "Soft Shadows": and the dim screen behind windows
    i32 atmosphere;       // "Atmosphere": light, shadows and weather (atmosphere.h)
    i32 smoothMap;        // "Smooth Map"
    i32 freeScroll;       // "Free Map Scroll": needs smoothMap
    i32 autosaveStart;    // "Autosave Turn Start": AUTOSAVE_AT_END to _AT_START
    i32 smoothBattle;     // "Smooth Battle"
    i32 turnOrder;        // "Show Turn Order"
    i32 killsInEstimate;  // "Show Estimated Kills"
    i32 enemyReach;       // "Show Enemy Movement" (enemyreach.h)
    i32 buttonHints;      // "Button Hints": HINTS_OFF to HINTS_ON_BUTTONS (hintline.h)
    i32 questPictures;    // "Quest Log Pictures" (questpictures.h)
    i32 exchangeButtons;  // "Exchange Buttons" (exchangepanel.h)
    i32 castleRecruiting; // "Recruit in Castle" (castlepanel.h)
    i32 rumble;           // "Rumble": RUMBLE_OFF to RUMBLE_FULL
    i32 pointerSpeed;     // "Pointer Speed": POINTER_SPEED_SLOW to _FAST
};

// Without AutoSave, the original's setting, none of them saves.
enum { AUTOSAVE_AT_END, AUTOSAVE_AT_BOTH, AUTOSAVE_AT_START };
enum { HINTS_OFF, HINTS_IN_LINE, HINTS_ON_BUTTONS };
enum { RUMBLE_OFF, RUMBLE_LIGHT, RUMBLE_FULL };
enum { POINTER_SPEED_SLOW, POINTER_SPEED_NORMAL, POINTER_SPEED_FAST };

extern TAdditions gAdditions;

// What a new player gets from this build.
TAdditions DefaultAdditions();
// Everything as in Complete.
TAdditions OriginalAdditions();
// These, but with the battle's settings of the others.
TAdditions WithBattleOf(TAdditions additions, const TAdditions& others);

// A setting that is missing or has no such value keeps the default.
void ReadAdditions(platform::Settings key);
void WriteAdditions(platform::Settings key);

// Takes other settings while the game runs, and shows them at once. The width
// of the screen follows when heroWindowManager::FitScreen next can.
void SetAdditions(const TAdditions& additions);

#endif
