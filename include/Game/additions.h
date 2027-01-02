#ifndef HOMM3_ADDITIONS_H
#define HOMM3_ADDITIONS_H

#include "fixed_ints.h"

struct GameSettings;

// What this port adds to the original game, and the player can turn off. They
// change how the game looks and what it tells, never its rules, its random
// draws or a saved game.
//
//     cmake options --> DefaultAdditions --> the windows --> gAdditions
//                                                |                ^
//                                                +--> settings ---+
//
// "Combat Options" has those of a battle, and "More Options" the others. The
// names are those in the table [additions] of settings.toml.
// All are 0 or 1 unless a comment says more.
struct TAdditions {
    i32 wideScreen;       // wide_screen
    i32 softShadows;      // soft_shadows: and the dim screen behind windows
    i32 atmosphere;       // atmosphere: light, shadows and weather (atmosphere.h)
    i32 smoothMap;        // smooth_map
    i32 freeScroll;       // free_map_scroll: needs smoothMap
    i32 autosaveStart;    // autosave_turn_start: AUTOSAVE_AT_END to _AT_START
    i32 smoothBattle;     // smooth_battle
    i32 turnOrder;        // turn_order
    i32 killsInEstimate;  // estimated_kills
    i32 enemyReach;       // enemy_movement (enemyreach.h)
    i32 buttonHints;      // button_hints: HINTS_OFF to HINTS_ON_BUTTONS (hintline.h)
    i32 questPictures;    // quest_log_pictures (questpictures.h)
    i32 exchangeButtons;  // exchange_buttons (exchangepanel.h)
    i32 castleRecruiting; // recruit_in_castle (castlepanel.h)
    i32 rumble;           // rumble: RUMBLE_OFF to RUMBLE_FULL
    i32 pointerSpeed;     // pointer_speed: POINTER_SPEED_SLOW to _FAST
};

// Without AutoSave, the original's setting, none of them saves.
enum { AUTOSAVE_AT_END, AUTOSAVE_AT_BOTH, AUTOSAVE_AT_START };
enum { HINTS_OFF, HINTS_IN_LINE, HINTS_ON_BUTTONS };
enum { RUMBLE_OFF, RUMBLE_LIGHT, RUMBLE_FULL };
enum { POINTER_SPEED_SLOW, POINTER_SPEED_NORMAL, POINTER_SPEED_FAST };

extern TAdditions gAdditions;

// Everything as in Complete.
constexpr TAdditions OriginalAdditions()
{
    TAdditions additions = {};
    additions.pointerSpeed = POINTER_SPEED_NORMAL;
    return additions;
}

// What a new player gets from this build. GameSettings.h declares the settings
// with these defaults.
constexpr TAdditions DefaultAdditions()
{
    TAdditions additions = OriginalAdditions();
    additions.wideScreen = HOMM3_WIDE_SCREEN;
    additions.softShadows = HOMM3_DIALOG_EFFECTS;
    additions.atmosphere = HOMM3_ATMOSPHERE;
    additions.smoothMap = HOMM3_SMOOTH_MAP;
    additions.freeScroll = HOMM3_FREE_MAP_SCROLL;
    additions.autosaveStart = HOMM3_CONSOLE_DEFAULTS ? AUTOSAVE_AT_BOTH : AUTOSAVE_AT_END;
    additions.smoothBattle = HOMM3_SMOOTH_BATTLE;
    additions.enemyReach = 1;
    additions.buttonHints = HINTS_IN_LINE;
    additions.questPictures = 1;
    additions.exchangeButtons = 1;
    additions.castleRecruiting = 1;
    additions.rumble = RUMBLE_LIGHT;
    return additions;
}

// These, but with the battle's settings of the others.
TAdditions WithBattleOf(TAdditions additions, const TAdditions& others);

void ReadAdditions(const GameSettings& settings);
// The caller saves them.
void WriteAdditions(GameSettings& settings);

// Takes other settings while the game runs, and shows them at once. The width
// of the screen follows when heroWindowManager::FitScreen next can.
void SetAdditions(const TAdditions& additions);

#endif
