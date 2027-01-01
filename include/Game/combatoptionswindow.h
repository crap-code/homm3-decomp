#ifndef HOMM3_COMBATOPTIONSWINDOW_H
#define HOMM3_COMBATOPTIONSWINDOW_H

#include "fixed_ints.h"
#include "window.h"

struct message;
class textWidget;

// The original's window, 50 pixels taller for what this port adds to a battle
// (additions.h):
//
//     +-------------- Combat Options --------------+
//     | [ ] View Hex Grid     |    Auto Combat     |
//     |  ...                  | [v] Creatures      |
//     | [v] Smooth Movement + |  ...               |
//     | [ ] Turn Order      + |--------------------|
//     |-----------------------|   Creature Info    |
//     |  Animation Speed      | [ ] All Statistics |
//     |-----------------------| [ ] Spells Only    |
//     |  Music Volume         | [ ] Kills        + |
//     |  Effects Volume       |--------------------|
//     |                       | DEFAULT   RETURN   |
//     +--------------------------------------------+
class TCombatOptionsWindow : public heroWindow {
public:
    TCombatOptionsWindow();
    virtual ~TCombatOptionsWindow();
    using heroWindow::DoModal;
    void DoModal();

    bool bPrefsChanged;

    enum EOtherWidgetIDs {
        BACKGROUND_ID = 200,
        DEFAULT_ID = 201,
        MUSIC_VOLUME_0_ID = 202,
        MUSIC_VOLUME_1_ID = 203,
        MUSIC_VOLUME_2_ID = 204,
        MUSIC_VOLUME_3_ID = 205,
        MUSIC_VOLUME_4_ID = 206,
        MUSIC_VOLUME_5_ID = 207,
        MUSIC_VOLUME_6_ID = 208,
        MUSIC_VOLUME_7_ID = 209,
        MUSIC_VOLUME_8_ID = 210,
        MUSIC_VOLUME_9_ID = 211,
        EFFECTS_VOLUME_0_ID = 212,
        EFFECTS_VOLUME_1_ID = 213,
        EFFECTS_VOLUME_2_ID = 214,
        EFFECTS_VOLUME_3_ID = 215,
        EFFECTS_VOLUME_4_ID = 216,
        EFFECTS_VOLUME_5_ID = 217,
        EFFECTS_VOLUME_6_ID = 218,
        EFFECTS_VOLUME_7_ID = 219,
        EFFECTS_VOLUME_8_ID = 220,
        EFFECTS_VOLUME_9_ID = 221,
        MUSIC_TYPE_NONE_ID = 222,
        MUSIC_TYPE_CD_ID = 223,
        MUSIC_TYPE_MIDI_ID = 224,
        AUTO_CREATURES_ID = 225,
        AUTO_SPELLS_ID = 226,
        AUTO_CATAPULT_ID = 227,
        AUTO_BALLISTA_ID = 228,
        AUTO_FIRST_AID_TENT_ID = 229,
        ANIMATION_SPEED_0_ID = 230,
        ANIMATION_SPEED_1_ID = 231,
        ANIMATION_SPEED_2_ID = 232,
        CREATURE_INFO_STATS_ID = 233,
        CREATURE_INFO_SPELLS_ID = 234,
        VIEW_HEX_ID = 235,
        MOVEMENT_SHADOW_ID = 236,
        SHADOW_CURSOR_ID = 237,
        ANIMATE_SPELLBOOK_ID = 238,
        // What this port adds, in the order of g_additions.
        ADDITION_FIRST_ID = 239,
        SMOOTH_BATTLE_ID = ADDITION_FIRST_ID,
        TURN_ORDER_ID,
        KILLS_IN_ESTIMATE_ID,
        ENEMY_REACH_ID,
        ADDITION_END_ID
    };

    enum { NWIDGETS = 75 };

    // gConfig.iCombatViewArmy selects the panel shown over a stack.
    enum ECreatureInfoLevel {
        CREATURE_INFO_LEVEL_NONE = 0,
        CREATURE_INFO_LEVEL_VERBOSE = 1,
        CREATURE_INFO_LEVEL_COMPACT = 2,
        CREATURE_INFO_LEVEL_COUNT = 3
    };

private:
    static i32 CombatOptionsWindowHandler(message& msg);
    void HighlightMusicVolume();
    void HighlightEffectsVolume();
    void HighlightMusicType();
    void HighlightAutoCombat();
    void HighlightCombatSpeed();
    void HighlightCreatureInfo();
    void HighlightGrid();
    void HighlightMovementShadow();
    void HighlightMouseShadow();
    void ShowAdditions();

    // The constructor leaves this pointer untouched.
    textWidget* RolloverWidget;
    i32 convertID2HelpID(i32 id) const;
};

extern THelpText gCombatOptionsHelp[39];

#endif
