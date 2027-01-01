#include "combatoptionswindow.h"

#include "additions.h"
#include "border.h"
#include "button.h"
#include "cmbtmgr.h"
#include "iconwdgt.h"
#include "kb.h"
#include "language.h"
#include "misc.h"
#include "mousemgr.h"
#include "optionparts.h"
#include "prefs.h"
#include "sample.h"
#include "soundmgr.h"
#include "terrain.h"
#include "textresource.h"
#include "textwdgt.h"
#include "widget.h"
#include "winmgr.h"

// The callback uses this pointer only while the dialog is open.
static TCombatOptionsWindow* g_combatOptionsScreen;

namespace {

const char* const PICTURE = "comopbck.pcx";
const i32 WINDOW_WIDTH = 481;
const i32 PICTURE_HEIGHT = 431;
// What the window is taller than its picture.
const i32 ADDED_HEIGHT = 62;
const i32 WINDOW_HEIGHT = PICTURE_HEIGHT + ADDED_HEIGHT;
// The columns of check boxes.
const i32 LEFT_CHECKS = 24;
const i32 RIGHT_CHECKS = 246;
const i32 FIRST_LEFT_CHECK = 55;
const i32 CHECK_STEP = 30;
const i32 KILLS_CHECK = 343;

struct TAdditionCheck {
    i32 x;
    i32 y;
    const char* text;
    const char* help;
    i32 TAdditions::*value;
};

const TAdditionCheck g_additions[] = {
    { LEFT_CHECKS, FIRST_LEFT_CHECK + 4 * CHECK_STEP, HOMM3_CODE("options.smooth_battle"),
      HOMM3_CODE("options.smooth_battle.help"), &TAdditions::smoothBattle },
    { LEFT_CHECKS, FIRST_LEFT_CHECK + 5 * CHECK_STEP, HOMM3_CODE("options.turn_order"),
      HOMM3_CODE("options.turn_order.help"), &TAdditions::turnOrder },
    { RIGHT_CHECKS, KILLS_CHECK, HOMM3_CODE("options.kills"),
      HOMM3_CODE("options.kills.help"), &TAdditions::killsInEstimate },
    { RIGHT_CHECKS, KILLS_CHECK + CHECK_STEP, HOMM3_CODE("options.enemy_reach"),
      HOMM3_CODE("options.enemy_reach.help"), &TAdditions::enemyReach }
};
const i32 ADDITION_COUNT = sizeof(g_additions) / sizeof(g_additions[0]);
static_assert(ADDITION_COUNT == TCombatOptionsWindow::ADDITION_END_ID
                                    - TCombatOptionsWindow::ADDITION_FIRST_ID);

// The picture has no room for more check boxes. So it is cut at the line that
// ends the check boxes of a column, and what is below the cut lies lower:
//
//     +----------------+         +----------------+
//     | []     | ====  |         | []     | ====  |
//     | []     | []    |         | []     | []    |
//     |--------| []    |   -->   | []     | []    |
//     | speed  |-------|         |--------|-------|
//     | music  | []    |         | speed  | []    |
//     |        |-------|         | music  | []    |
//     |        | gold  |         |        |-------|
//     +----------------+         |        | gold  |
//                                +----------------+
void addBackground(std::vector<widget*>& widgets, i32 player)
{
    const i32 FRAME = 14;        // the window's gold and blue edge
    const i32 MIDDLE = 232;      // the upright line, 3 wide
    const i32 RIGHT = MIDDLE + 3;
    const i32 TITLE_BOTTOM = 48;
    const i32 LEFT_CUT = 189;    // the line above Animation Speed
    const i32 RIGHT_CUT = 345;   // the line above the gold buttons
    const i32 HEADING_BOTTOM = 276;  // of Creature Info
    const i32 RIGHT_EDGE = WINDOW_WIDTH - FRAME;

    bitmapBorder* const top = new bitmapBorder(0, 0, WINDOW_WIDTH, RIGHT_CUT,
        TCombatOptionsWindow::BACKGROUND_ID, PICTURE, widget::BITMAP_BORDER);
    top->SetPlayerPaletteColors(player);
    widgets.push_back(top);
    widgets.push_back(new TPicturePiece(0, LEFT_CUT + ADDED_HEIGHT, MIDDLE,
        PICTURE_HEIGHT - LEFT_CUT, PICTURE, 0, LEFT_CUT));
    widgets.push_back(new TPicturePiece(MIDDLE, RIGHT_CUT + ADDED_HEIGHT, WINDOW_WIDTH - MIDDLE,
        PICTURE_HEIGHT - RIGHT_CUT, PICTURE, MIDDLE, RIGHT_CUT));
    // The upright line and the edge go on from their plain parts.
    widgets.push_back(new TPicturePiece(MIDDLE, LEFT_CUT, 3, 3, PICTURE, MIDDLE, 120));
    widgets.push_back(new TPicturePiece(MIDDLE, RIGHT_CUT, 3, ADDED_HEIGHT, PICTURE, MIDDLE, 280));
    widgets.push_back(new TPicturePiece(RIGHT_EDGE, RIGHT_CUT, FRAME, ADDED_HEIGHT, PICTURE,
        RIGHT_EDGE, 280));
    // Leather over the boxes of the picture, and then all of them anew.
    widgets.push_back(new TLeatherArea(FRAME, TITLE_BOTTOM, MIDDLE - FRAME,
        LEFT_CUT + ADDED_HEIGHT - TITLE_BOTTOM));
    widgets.push_back(new TLeatherArea(RIGHT, HEADING_BOTTOM, RIGHT_EDGE - RIGHT,
        RIGHT_CUT + ADDED_HEIGHT - HEADING_BOTTOM));
    for (i32 i = 0; i < 6; ++i)
        widgets.push_back(new TPicturePiece(LEFT_CHECKS + 1, FIRST_LEFT_CHECK + i * CHECK_STEP + 1,
            32, 24, PICTURE, LEFT_CHECKS + 1, FIRST_LEFT_CHECK + 1));
    for (i32 i = -1; i < 3; ++i)
        widgets.push_back(new TPicturePiece(RIGHT_CHECKS + 1, KILLS_CHECK - i * CHECK_STEP + 1,
            32, 24, PICTURE, RIGHT_CHECKS + 1, KILLS_CHECK - 2 * CHECK_STEP + 1));
}

}

TCombatOptionsWindow::TCombatOptionsWindow()
    : heroWindow((SCREEN_WIDTH - WINDOW_WIDTH) / 2, (SCREEN_HEIGHT - WINDOW_HEIGHT) / 2,
                 WINDOW_WIDTH, WINDOW_HEIGHT,
                 SAVEBACK | DROP_SHADOW),
      bPrefsChanged(false)
{
    g_combatOptionsScreen = this;
    Widgets.reserve(NWIDGETS);

    addBackground(Widgets, gpCombatManager->iPlayer[gpCombatManager->currControl]);

    // As in System Options, the pressed frame comes first in both images.
    Widgets.push_back(new button(
        246, 359 + ADDED_HEIGHT, 100, 48, DEFAULT_ID, "codefaul.def", 1, 0));

    button* accept = new button(
        357, 359 + ADDED_HEIGHT, 100, 48, DIALOG_RETURN_OK, "soretrn.def",
        1, 0, false, KEYCODE_ENTER);
    accept->set_hotkey(KEYCODE_ESCAPE);
    Widgets.push_back(accept);

    i32 i;
    for (i = 0; i < VOLUME_STEPS; ++i)
        Widgets.push_back(new iconWidget(
            29 + i * (VOLUME_STEP_WIDTH + 1), 303 + ADDED_HEIGHT,
            VOLUME_STEP_WIDTH, VOLUME_STEP_HEIGHT,
            i + MUSIC_VOLUME_0_ID, "syslb.def"));

    for (i = 0; i < VOLUME_STEPS; ++i)
        Widgets.push_back(new iconWidget(
            29 + i * (VOLUME_STEP_WIDTH + 1), 369 + ADDED_HEIGHT,
            VOLUME_STEP_WIDTH, VOLUME_STEP_HEIGHT,
            i + EFFECTS_VOLUME_0_ID, "syslb.def"));

    Widgets.push_back(new button(
        28, 225 + ADDED_HEIGHT, 62, 32, ANIMATION_SPEED_0_ID, "sysopb9.def"));
    Widgets.push_back(new button(
        92, 225 + ADDED_HEIGHT, 62, 32, ANIMATION_SPEED_1_ID, "sysob10.def"));
    Widgets.push_back(new button(
        156, 225 + ADDED_HEIGHT, 62, 32, ANIMATION_SPEED_2_ID, "sysob11.def"));

    Widgets.push_back(new iconWidget(
        246, 84, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        AUTO_CREATURES_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        246, 114, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        AUTO_SPELLS_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        246, 144, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        AUTO_CATAPULT_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        246, 174, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        AUTO_BALLISTA_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        246, 204, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        AUTO_FIRST_AID_TENT_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        246, 283, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        CREATURE_INFO_STATS_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        246, 313, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        CREATURE_INFO_SPELLS_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        LEFT_CHECKS, FIRST_LEFT_CHECK, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        VIEW_HEX_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        LEFT_CHECKS, FIRST_LEFT_CHECK + CHECK_STEP, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        MOVEMENT_SHADOW_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        LEFT_CHECKS, FIRST_LEFT_CHECK + 2 * CHECK_STEP, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        SHADOW_CURSOR_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        LEFT_CHECKS, FIRST_LEFT_CHECK + 3 * CHECK_STEP, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        ANIMATE_SPELLBOOK_ID, "sysopchk.def"));

    Widgets.push_back(new textWidget(
        26, 19, 432, 28, (*GameText)[GENERAL_TEXT_COMBAT_OPTIONS], "bigfont.fnt",
        font::HEADING, NO_WIDGET_ID,
        font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        26, 204 + ADDED_HEIGHT, 193, 20, (*GameText)[GENERAL_TEXT_ANIMATION_SPEED], "medfont.fnt",
        font::HEADING, NO_WIDGET_ID,
        font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        26, 283 + ADDED_HEIGHT, 193, 20, (*GameText)[GENERAL_TEXT_MUSIC_VOLUME], "medfont.fnt",
        font::HEADING, NO_WIDGET_ID,
        font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        26, 349 + ADDED_HEIGHT, 193, 20, (*GameText)[GENERAL_TEXT_EFFECTS_VOLUME], "medfont.fnt",
        font::HEADING, NO_WIDGET_ID,
        font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        248, 56, 211, 20, (*GameText)[GENERAL_TEXT_AUTO_COMBAT_OPTIONS], "medfont.fnt",
        font::HEADING, NO_WIDGET_ID,
        font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        248, 255, 211, 20, (*GameText)[GENERAL_TEXT_CREATURE_INFO], "medfont.fnt",
        font::HEADING, NO_WIDGET_ID,
        font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));

    Widgets.push_back(new textWidget(
        283, 84, 182, 24, (*GameText)[GENERAL_TEXT_CREATURES], "medfont.fnt",
        font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        283, 114, 182, 24, (*GameText)[GENERAL_TEXT_SPELLS], "medfont.fnt",
        font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        283, 144, 182, 24, (*GameText)[GENERAL_TEXT_CATAPULT], "medfont.fnt",
        font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        283, 174, 182, 24, (*GameText)[GENERAL_TEXT_COMBAT_BALLISTA_OPTION], "medfont.fnt",
        font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        283, 204, 182, 24, (*GameText)[GENERAL_TEXT_FIRST_AID_TENT], "medfont.fnt",
        font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        283, 283, 182, 24, (*GameText)[GENERAL_TEXT_ALL_STATISTICS], "medfont.fnt",
        font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        283, 313, 182, 24, (*GameText)[GENERAL_TEXT_SPELLS_ONLY], "medfont.fnt",
        font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));

    Widgets.push_back(new textWidget(
        61, FIRST_LEFT_CHECK, 168, 24, (*GameText)[GENERAL_TEXT_VIEW_HEX_GRID], "medfont.fnt",
        font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        61, FIRST_LEFT_CHECK + CHECK_STEP, 168, 24, (*GameText)[GENERAL_TEXT_MOVEMENT_SHADOW], "medfont.fnt",
        font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        61, FIRST_LEFT_CHECK + 2 * CHECK_STEP, 168, 24, (*GameText)[GENERAL_TEXT_CURSOR_SHADOW], "medfont.fnt",
        font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(new textWidget(
        61, FIRST_LEFT_CHECK + 3 * CHECK_STEP, 168, 24, (*GameText)[GENERAL_TEXT_SPELL_BOOK_ANIMATION], "medfont.fnt",
        font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));

    for (i = 0; i < ADDITION_COUNT; ++i) {
        const TAdditionCheck& check = g_additions[i];
        Widgets.push_back(new iconWidget(
            check.x, check.y, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
            ADDITION_FIRST_ID + i, "sysopchk.def"));
        Widgets.push_back(new textWidget(
            check.x + 37, check.y, check.x == LEFT_CHECKS ? 168 : 182, 24,
            language::Tr(check.text), "medfont.fnt",
            font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));
    }

    for (std::vector<widget*>::iterator it = Widgets.begin(); it != Widgets.end(); ++it) {
        if (*it)
            AddWidget(*it, APPEND_PRIORITY);
        else
            MemError();
    }

    // The volume sliders send status messages directly, as in System Options.
    for (i = MUSIC_VOLUME_0_ID; i <= MUSIC_VOLUME_9_ID; ++i)
        GetWidget(i)->send_message(
            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_DRAWN);
    GetWidget(gConfig.musicOn + MUSIC_VOLUME_0_ID)->send_message(
        widget::WIDGET_SET_STATUS, widget::WIDGET_DRAWN);
    GetWidget(gConfig.musicOn + MUSIC_VOLUME_0_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.musicOn);

    for (i = EFFECTS_VOLUME_0_ID; i <= EFFECTS_VOLUME_9_ID; ++i)
        GetWidget(i)->send_message(
            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_DRAWN);
    GetWidget(gConfig.soundOn + EFFECTS_VOLUME_0_ID)->send_message(
        widget::WIDGET_SET_STATUS, widget::WIDGET_DRAWN);
    GetWidget(gConfig.soundOn + EFFECTS_VOLUME_0_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.soundOn);

    HighlightCombatSpeed();
    HighlightGrid();
    HighlightMovementShadow();
    HighlightMouseShadow();
    GetWidget(AUTO_CREATURES_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.AutoCreatures);
    GetWidget(AUTO_SPELLS_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.AutoSpells);
    GetWidget(AUTO_CATAPULT_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.AutoCatapult);
    GetWidget(AUTO_BALLISTA_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.AutoBallista);
    GetWidget(AUTO_FIRST_AID_TENT_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.AutoFirstAidTent);
    GetWidget(CREATURE_INFO_STATS_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME,
        gConfig.iCombatViewArmy == CREATURE_INFO_LEVEL_VERBOSE);
    GetWidget(CREATURE_INFO_SPELLS_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME,
        gConfig.iCombatViewArmy == CREATURE_INFO_LEVEL_COMPACT);
    GetWidget(ANIMATE_SPELLBOOK_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.AnimateSpellBook);
    ShowAdditions();

    gpMouseManager->SetPointer(mouseManager::DEFAULT_ARROW_POINTER,
                               mouseManager::DEFAULT_SET);
}

TCombatOptionsWindow::~TCombatOptionsWindow()
{
    g_combatOptionsScreen = NULL;
    for (std::vector<widget*>::iterator it = Widgets.begin(); it != Widgets.end(); ++it)
        delete *it;
}

i32 TCombatOptionsWindow::convertID2HelpID(i32 id) const
{
    if (id < 0)
        return -1;
    if (id == DIALOG_RETURN_OK)
        return 0;
    if (id >= DEFAULT_ID && id <= ANIMATE_SPELLBOOK_ID)
        return id - BACKGROUND_ID;
    return -1;
}

static void UpdateCombatOptions(i32 bFirstUpdate);

void TCombatOptionsWindow::DoModal()
{
    bPrefsChanged = false;
    UpdateCombatOptions(1);
    gpWindowManager->DoDialog(this, CombatOptionsWindowHandler);
    if (bPrefsChanged)
        WritePrefs();
}

void TCombatOptionsWindow::HighlightCombatSpeed()
{
    for (i32 speed = ANIMATION_SPEED_0_ID; speed <= ANIMATION_SPEED_2_ID; ++speed)
        GetWidget(speed)->send_message(widget::WIDGET_CLEAR_STATUS,
            widget::WIDGET_DIMMED_NODRAW);
    GetWidget(gConfig.iCombatSpeed + ANIMATION_SPEED_0_ID)->send_message(
        widget::WIDGET_SET_STATUS, widget::WIDGET_DIMMED_NODRAW);
}

void TCombatOptionsWindow::HighlightGrid()
{
    GetWidget(VIEW_HEX_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.bCombatShowEntireGrid);
}

void TCombatOptionsWindow::HighlightMovementShadow()
{
    GetWidget(MOVEMENT_SHADOW_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.iCombatGridLevel);
}

void TCombatOptionsWindow::HighlightMouseShadow()
{
    GetWidget(SHADOW_CURSOR_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.bCombatShowMouseHex);
}

void TCombatOptionsWindow::ShowAdditions()
{
    for (i32 i = 0; i < ADDITION_COUNT; ++i)
        GetWidget(ADDITION_FIRST_ID + i)->send_message(
            widget::WIDGET_SET_ICON_FRAME, gAdditions.*g_additions[i].value);
}

// Each change updates the controls immediately. DoModal writes preferences
// once, on closing the dialog.
i32 TCombatOptionsWindow::CombatOptionsWindowHandler(message& msg)
{
    i32 i;
    bool exitFlag = false;
    PollSound();

    if (msg.qualifier & MESSAGE_MODIFIER_RIGHT) {
        if (msg.codeX == widget::WIDGET_SELECT
                || msg.codeX == widget::WIDGET_RIGHT_SELECT) {
            if (msg.codeY >= TCombatOptionsWindow::ADDITION_FIRST_ID
                    && msg.codeY < TCombatOptionsWindow::ADDITION_END_ID) {
                NormalDialog(language::Tr(
                    g_additions[msg.codeY - TCombatOptionsWindow::ADDITION_FIRST_ID].help),
                    NORMAL_DIALOG_POPUP);
                return MESSAGE_DISPATCH_CONSUME;
            }
            i32 helpID = g_combatOptionsScreen->convertID2HelpID(msg.codeY);
            if (helpID >= 0)
                NormalDialog(gCombatOptionsHelp[helpID].RightClick, NORMAL_DIALOG_POPUP);
        }
    } else if (msg.id == MESSAGE_KEY_DOWN) {
    } else if (msg.id == MESSAGE_WIDGET) {
        switch (msg.codeX) {
        case widget::WIDGET_SELECT: {
            i32 id = g_combatOptionsScreen->findWidget(msg.mouseX, msg.mouseY);
            if (id >= TCombatOptionsWindow::AUTO_CREATURES_ID
                    && id < TCombatOptionsWindow::ADDITION_END_ID
                    && button::click_sample) {
                button::click_sample->memSample.memVolume = BUTTON_CLICK_VOLUME;
                button::click_sample->memSample.memLooping = MILES_PLAY_ONCE;
                button::click_sample->memSample.memCindex = SOUND_CHANNEL_EFFECTS;
                gpSoundManager->MemorySample(button::click_sample);
            }
            break;
        }
        case widget::WIDGET_DESELECT: {
            if (msg.codeY == DIALOG_RETURN_OK) {
                exitFlag = true;
            } else {
                bool prefsChanged = false;
                switch (msg.codeY) {
                case TCombatOptionsWindow::DEFAULT_ID: {
                    SetDefaultCombatOptions();
                    SetAdditions(WithBattleOf(gAdditions, DefaultAdditions()));
                    g_combatOptionsScreen->ShowAdditions();
                    g_combatOptionsScreen->HighlightCombatSpeed();
                    g_combatOptionsScreen->HighlightGrid();
                    g_combatOptionsScreen->HighlightMovementShadow();
                    g_combatOptionsScreen->HighlightMouseShadow();
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_CREATURES_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoCreatures);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_SPELLS_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoSpells);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_CATAPULT_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoCatapult);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_BALLISTA_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoBallista);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_FIRST_AID_TENT_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoFirstAidTent);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::CREATURE_INFO_STATS_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.iCombatViewArmy
                            == TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::CREATURE_INFO_SPELLS_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.iCombatViewArmy
                            == TCombatOptionsWindow::CREATURE_INFO_LEVEL_COMPACT);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::ANIMATE_SPELLBOOK_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AnimateSpellBook);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;
                }

                case TCombatOptionsWindow::MUSIC_VOLUME_0_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_1_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_2_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_3_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_4_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_5_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_6_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_7_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_8_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_9_ID: {
                    if (!gConfig.musicOn && !gpSoundManager->ds) {
                        NormalDialog(
                            (*GameText)[
                                GENERAL_TEXT_SYSTEM_OPTIONS_AUDIO_UNAVAILABLE],
                            NORMAL_DIALOG_DEFAULT);
                        break;
                    }
                    gConfig.musicOn = msg.codeY - TCombatOptionsWindow::MUSIC_VOLUME_0_ID;
                    for (i = TCombatOptionsWindow::MUSIC_VOLUME_0_ID;
                         i <= TCombatOptionsWindow::MUSIC_VOLUME_9_ID; ++i)
                        g_combatOptionsScreen->GetWidget(i)->send_message(
                            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_DRAWN);
                    g_combatOptionsScreen->GetWidget(gConfig.musicOn
                            + TCombatOptionsWindow::MUSIC_VOLUME_0_ID)->send_message(
                        widget::WIDGET_SET_STATUS, widget::WIDGET_DRAWN);
                    g_combatOptionsScreen->GetWidget(gConfig.musicOn
                            + TCombatOptionsWindow::MUSIC_VOLUME_0_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME, gConfig.musicOn);
                    gpSoundManager->AdjustMusicVolumes();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;
                }

                case TCombatOptionsWindow::EFFECTS_VOLUME_0_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_1_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_2_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_3_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_4_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_5_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_6_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_7_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_8_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_9_ID: {
                    if (!gConfig.soundOn && !gpSoundManager->ds) {
                        NormalDialog(
                            (*GameText)[
                                GENERAL_TEXT_SYSTEM_OPTIONS_AUDIO_UNAVAILABLE],
                            NORMAL_DIALOG_DEFAULT);
                        break;
                    }
                    gConfig.soundOn = msg.codeY - TCombatOptionsWindow::EFFECTS_VOLUME_0_ID;
                    gConfig.lastSoundVolume = gConfig.soundOn;
                    for (i = TCombatOptionsWindow::EFFECTS_VOLUME_0_ID;
                         i <= TCombatOptionsWindow::EFFECTS_VOLUME_9_ID; ++i)
                        g_combatOptionsScreen->GetWidget(i)->send_message(
                            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_DRAWN);
                    g_combatOptionsScreen->GetWidget(gConfig.soundOn
                            + TCombatOptionsWindow::EFFECTS_VOLUME_0_ID)->send_message(
                        widget::WIDGET_SET_STATUS, widget::WIDGET_DRAWN);
                    g_combatOptionsScreen->GetWidget(gConfig.soundOn
                            + TCombatOptionsWindow::EFFECTS_VOLUME_0_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME, gConfig.soundOn);
                    gpSoundManager->AdjustSoundVolumes();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;
                }

                case TCombatOptionsWindow::ANIMATE_SPELLBOOK_ID:
                    gConfig.AnimateSpellBook ^= 1;
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::ANIMATE_SPELLBOOK_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AnimateSpellBook);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::AUTO_CREATURES_ID:
                    gConfig.AutoCreatures ^= 1;
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_CREATURES_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoCreatures);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::AUTO_SPELLS_ID:
                    gConfig.AutoSpells ^= 1;
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_SPELLS_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoSpells);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::AUTO_CATAPULT_ID:
                    gConfig.AutoCatapult ^= 1;
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_CATAPULT_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoCatapult);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::AUTO_BALLISTA_ID:
                    gConfig.AutoBallista ^= 1;
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_BALLISTA_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoBallista);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::AUTO_FIRST_AID_TENT_ID:
                    gConfig.AutoFirstAidTent ^= 1;
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_FIRST_AID_TENT_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoFirstAidTent);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::ANIMATION_SPEED_0_ID:
                case TCombatOptionsWindow::ANIMATION_SPEED_1_ID:
                case TCombatOptionsWindow::ANIMATION_SPEED_2_ID: {
                    gConfig.iCombatSpeed =
                        msg.codeY - TCombatOptionsWindow::ANIMATION_SPEED_0_ID;
                    g_combatOptionsScreen->HighlightCombatSpeed();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;
                }

                case TCombatOptionsWindow::CREATURE_INFO_STATS_ID:
                    if (gConfig.iCombatViewArmy
                            != TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE) {
                        gConfig.iCombatViewArmy =
                            TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE;
                        g_combatOptionsScreen->GetWidget(
                            TCombatOptionsWindow::CREATURE_INFO_SPELLS_ID)
                            ->send_message(widget::WIDGET_SET_ICON_FRAME, 0);
                    } else {
                        gConfig.iCombatViewArmy =
                            TCombatOptionsWindow::CREATURE_INFO_LEVEL_NONE;
                    }
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::CREATURE_INFO_STATS_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.iCombatViewArmy
                            == TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::CREATURE_INFO_SPELLS_ID:
                    if (gConfig.iCombatViewArmy
                            != TCombatOptionsWindow::CREATURE_INFO_LEVEL_COMPACT) {
                        gConfig.iCombatViewArmy =
                            TCombatOptionsWindow::CREATURE_INFO_LEVEL_COMPACT;
                        g_combatOptionsScreen->GetWidget(
                            TCombatOptionsWindow::CREATURE_INFO_STATS_ID)
                            ->send_message(widget::WIDGET_SET_ICON_FRAME, 0);
                    } else {
                        gConfig.iCombatViewArmy =
                            TCombatOptionsWindow::CREATURE_INFO_LEVEL_NONE;
                    }
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::CREATURE_INFO_SPELLS_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.iCombatViewArmy
                            == TCombatOptionsWindow::CREATURE_INFO_LEVEL_COMPACT);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::VIEW_HEX_ID:
                    gConfig.bCombatShowEntireGrid ^= 1;
                    g_combatOptionsScreen->HighlightGrid();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::MOVEMENT_SHADOW_ID:
                    gConfig.iCombatGridLevel ^= 1;
                    g_combatOptionsScreen->HighlightMovementShadow();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::SHADOW_CURSOR_ID:
                    gConfig.bCombatShowMouseHex ^= 1;
                    g_combatOptionsScreen->HighlightMouseShadow();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::SMOOTH_BATTLE_ID:
                case TCombatOptionsWindow::TURN_ORDER_ID:
                case TCombatOptionsWindow::KILLS_IN_ESTIMATE_ID:
                case TCombatOptionsWindow::ENEMY_REACH_ID: {
                    TAdditions wanted = gAdditions;
                    wanted.*g_additions[msg.codeY
                        - TCombatOptionsWindow::ADDITION_FIRST_ID].value ^= 1;
                    SetAdditions(wanted);
                    g_combatOptionsScreen->ShowAdditions();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;
                }

                default:
                    break;
                }
                if (prefsChanged)
                    UpdateCombatOptions(0);
            }
        }
        break;
        }
    }
    if (exitFlag) {
        msg.id = MESSAGE_WIDGET;
        gpWindowManager->dialogReturn = msg.codeY;
        msg.codeY = widget::WIDGET_END_DIALOG;
        msg.codeX = widget::WIDGET_END_DIALOG;
        return MESSAGE_DISPATCH_FORWARD;
    }
    return MESSAGE_DISPATCH_CONSUME;
}

static void UpdateCombatOptions(i32 bFirstUpdate)
{
    if (!bFirstUpdate) {
        g_combatOptionsScreen->DrawWindow(true);
    }
}
