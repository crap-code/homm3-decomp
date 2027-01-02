#include "moreoptionswindow.h"

#include "atmosphere.h"
#include "atmospherewindow.h"
#include "kb.h"
#include "language.h"
#include "misc.h"
#include "optionparts.h"
#include "prefs.h"
#include "winmgr.h"

namespace {

const i32 WINDOW_HEIGHT = 553;
const i32 UPPER_SECTION = 55;
const i32 FIRST_CHECK = 84;
const i32 ATMOSPHERE_SECTION = 176;
const i32 ATMOSPHERE_ROW = 205;
const i32 LOWER_SECTION = 247;
const i32 FIRST_GROUP = 276;

struct TCheck {
    bool right;
    i32 row;
    const char* text;
    const char* help;
    i32 TAdditions::*value;  // NULL for the opening movies
};

const TCheck g_checks[] = {
    { false, 0, HOMM3_CODE("options.wide_screen"),
      HOMM3_CODE("options.wide_screen.help"),
      &TAdditions::wideScreen },
    { false, 1, HOMM3_CODE("options.soft_shadows"),
      HOMM3_CODE("options.soft_shadows.help"),
      &TAdditions::softShadows },
    { false, 2, HOMM3_CODE("options.quest_pictures"),
      HOMM3_CODE("options.quest_pictures.help"),
      &TAdditions::questPictures },
    { true, 0, HOMM3_CODE("options.opening_movies"),
      HOMM3_CODE("options.opening_movies.help"), NULL },
    { true, 1, HOMM3_CODE("options.castle_recruiting"),
      HOMM3_CODE("options.castle_recruiting.help"),
      &TAdditions::castleRecruiting },
    { true, 2, HOMM3_CODE("options.exchange_buttons"),
      HOMM3_CODE("options.exchange_buttons.help"),
      &TAdditions::exchangeButtons }
};
const i32 CHECK_COUNT = sizeof(g_checks) / sizeof(g_checks[0]);

enum { MAP_BY_SQUARES, MAP_SMOOTH, MAP_FREE };

i32 mapChoice()
{
    if (!gAdditions.smoothMap)
        return MAP_BY_SQUARES;
    return gAdditions.freeScroll ? MAP_FREE : MAP_SMOOTH;
}

// In the order of the buttons.
enum { AUTOSAVE_OFF, AUTOSAVE_START, AUTOSAVE_END, AUTOSAVE_BOTH, AUTOSAVE_CHOICES };

i32 autosaveChoice()
{
    if (!gConfig.AutoSave)
        return AUTOSAVE_OFF;
    switch (gAdditions.autosaveStart) {
    case AUTOSAVE_AT_START: return AUTOSAVE_START;
    case AUTOSAVE_AT_BOTH: return AUTOSAVE_BOTH;
    default: return AUTOSAVE_END;
    }
}

// Off, the three presets, and the player's own.
enum { ATMOSPHERE_CUSTOM = atmosphere::LEVEL_COUNT, ATMOSPHERE_CHOICES };

i32 atmosphereChoice()
{
    if (!gAdditions.atmosphere)
        return atmosphere::LEVEL_OFF;
    const i32 preset = atmosphere::Preset();
    return preset > atmosphere::LEVEL_OFF ? preset : ATMOSPHERE_CUSTOM;
}

}

TMoreOptionsWindow::TMoreOptionsWindow() : TOptionWindow(WINDOW_HEIGHT), m_custom(NULL)
{
    atmosphere::ReadSettings();
    addBackground(language::Tr("options.more"));
    addUprightLine(LOWER_SECTION);
    addSection(LEFT, UPPER_SECTION, RIGHT + COLUMN_WIDTH - LEFT, language::Tr("options.picture"));
    addSection(LEFT, ATMOSPHERE_SECTION, RIGHT + COLUMN_WIDTH - LEFT,
               language::Tr("options.atmosphere"));
    addSection(LEFT, LOWER_SECTION, COLUMN_WIDTH, language::Tr("options.adventure_map"));
    addSection(RIGHT, LOWER_SECTION, COLUMN_WIDTH, language::Tr("options.controller"));

    const char* const looks[ATMOSPHERE_CHOICES] = {
        language::Tr("options.off"), language::Tr("options.atmosphere.subtle"),
        language::Tr("options.atmosphere.normal"), language::Tr("options.atmosphere.vivid"),
        language::Tr("options.atmosphere.custom")
    };
    // The words need more room than OFF.
    const i32 OFF_WIDTH = 60;
    const i32 LOOK_WIDTH = 91;
    i32 left = LEFT + 1;
    for (i32 i = 0; i < ATMOSPHERE_CHOICES; ++i) {
        const i32 width = i ? LOOK_WIDTH : OFF_WIDTH;
        TOptionButton* const look = new TOptionButton(
            TOptionButton::LEATHER, left, ATMOSPHERE_ROW, width, TOptionButton::CHOICE_HEIGHT,
            ATMOSPHERE_FIRST_ID + i, looks[i]);
        Widgets.push_back(look);
        if (i == ATMOSPHERE_CUSTOM)
            m_custom = look;
        left += width + 2;
    }

    const char* const map[] = { language::Tr("options.off"), language::Tr("options.on"),
                                language::Tr("options.smooth_map.free") };
    addGroup(LEFT, FIRST_GROUP, language::Tr("options.smooth_map"), MAP_FIRST_ID, map);
    const char* const autosave[] = { language::Tr("options.off"),
                                     language::Tr("options.autosave.start"),
                                     language::Tr("options.autosave.end"),
                                     language::Tr("options.autosave.both") };
    const i32 AUTOSAVE_WIDTHS[] = { 40, 54, 40, 50 };
    addGroup(LEFT, FIRST_GROUP + GROUP_STEP, language::Tr("options.autosave"),
             AUTOSAVE_FIRST_ID, autosave, AUTOSAVE_CHOICES, AUTOSAVE_WIDTHS);
    addGroup(RIGHT, FIRST_GROUP, language::Tr("options.pointer_speed"), POINTER_SPEED_FIRST_ID,
             NULL);
    const char* const rumble[] = { language::Tr("options.off"),
                                   language::Tr("options.rumble.low"),
                                   language::Tr("options.rumble.high") };
    addGroup(RIGHT, FIRST_GROUP + GROUP_STEP, language::Tr("options.rumble"), RUMBLE_FIRST_ID,
             rumble);
    const char* const hints[] = { language::Tr("options.off"),
                                  language::Tr("options.button_hints.line"),
                                  language::Tr("options.button_hints.buttons") };
    const i32 HINTS_WIDTHS[] = { 44, 54, 88 };
    addGroup(RIGHT, FIRST_GROUP + 2 * GROUP_STEP, language::Tr("options.button_hints"),
             HINTS_FIRST_ID, hints, 3, HINTS_WIDTHS);

    for (i32 i = 0; i < CHECK_COUNT; ++i) {
        const TCheck& check = g_checks[i];
        addCheck(check.right ? RIGHT : LEFT, FIRST_CHECK + check.row * CHECK_STEP,
                 CHECK_FIRST_ID + i, language::Tr(check.text));
    }

    addButtons(ORIGINAL_ID, language::Tr("options.original"), KEYCODE_O);
    addAll();
}

void TMoreOptionsWindow::showAll()
{
    for (i32 i = 0; i < CHECK_COUNT; ++i) {
        const i32 value = g_checks[i].value ? gAdditions.*g_checks[i].value : giShowIntro != 0;
        showCheck(CHECK_FIRST_ID + i, value != 0);
    }
    // Custom opens its window also while it is chosen.
    showRow(ATMOSPHERE_FIRST_ID, ATMOSPHERE_CUSTOM, atmosphereChoice());
    m_custom->SetChosen(atmosphereChoice() == ATMOSPHERE_CUSTOM);
    showRow(MAP_FIRST_ID, 3, mapChoice());
    showRow(AUTOSAVE_FIRST_ID, AUTOSAVE_CHOICES, autosaveChoice());
    showRow(RUMBLE_FIRST_ID, 3, gAdditions.rumble);
    showRow(HINTS_FIRST_ID, 3, gAdditions.buttonHints);
    showRow(POINTER_SPEED_FIRST_ID, 3, gAdditions.pointerSpeed);
}

bool TMoreOptionsWindow::choose(i32 id)
{
    TAdditions wanted = gAdditions;
    if (id >= CHECK_FIRST_ID && id < CHECK_FIRST_ID + CHECK_COUNT) {
        i32 TAdditions::*const value = g_checks[id - CHECK_FIRST_ID].value;
        if (!value) {
            giShowIntro = !giShowIntro;
            WriteShowIntro();
            return true;
        }
        wanted.*value ^= 1;
    } else if (id >= ATMOSPHERE_FIRST_ID && id < ATMOSPHERE_FIRST_ID + ATMOSPHERE_CHOICES) {
        const i32 look = id - ATMOSPHERE_FIRST_ID;
        wanted.atmosphere = look != atmosphere::LEVEL_OFF;
        // Turned off, it keeps the strengths for the next time.
        if (look != atmosphere::LEVEL_OFF && look != ATMOSPHERE_CUSTOM)
            atmosphere::SetPreset(look);
        SetAdditions(wanted);
        if (look == ATMOSPHERE_CUSTOM) {
            showAll();
            DrawWindow(true);
            TAtmosphereWindow own;
            own.DoModal();
        }
        return true;
    } else if (id >= MAP_FIRST_ID && id < MAP_FIRST_ID + 3) {
        // A map that jumps by squares cannot stay between two.
        wanted.smoothMap = id != MAP_FIRST_ID + MAP_BY_SQUARES;
        wanted.freeScroll = id == MAP_FIRST_ID + MAP_FREE;
    } else if (id >= AUTOSAVE_FIRST_ID && id < AUTOSAVE_FIRST_ID + AUTOSAVE_CHOICES) {
        gConfig.AutoSave = id != AUTOSAVE_FIRST_ID + AUTOSAVE_OFF;
        // Turned off, it keeps the moment for the next time.
        switch (id - AUTOSAVE_FIRST_ID) {
        case AUTOSAVE_START: wanted.autosaveStart = AUTOSAVE_AT_START; break;
        case AUTOSAVE_END: wanted.autosaveStart = AUTOSAVE_AT_END; break;
        case AUTOSAVE_BOTH: wanted.autosaveStart = AUTOSAVE_AT_BOTH; break;
        }
    } else if (id >= RUMBLE_FIRST_ID && id < RUMBLE_FIRST_ID + 3) {
        wanted.rumble = id - RUMBLE_FIRST_ID;
    } else if (id >= HINTS_FIRST_ID && id < HINTS_FIRST_ID + 3) {
        wanted.buttonHints = id - HINTS_FIRST_ID;
    } else if (id >= POINTER_SPEED_FIRST_ID && id < POINTER_SPEED_FIRST_ID + 3) {
        wanted.pointerSpeed = id - POINTER_SPEED_FIRST_ID;
    } else if (id == ORIGINAL_ID || id == DEFAULT_ID) {
        // Combat Options has a Default of its own.
        wanted = id == ORIGINAL_ID ? OriginalAdditions()
                                   : WithBattleOf(DefaultAdditions(), gAdditions);
        if (id == DEFAULT_ID)
            atmosphere::SetDefault();
        gConfig.AutoSave = 1;
        giShowIntro = 1;
        WriteShowIntro();
    } else {
        return false;
    }
    SetAdditions(wanted);
    return true;
}

const char* TMoreOptionsWindow::helpOf(i32 id) const
{
    if (id >= CHECK_FIRST_ID && id < CHECK_FIRST_ID + CHECK_COUNT)
        return language::Tr(g_checks[id - CHECK_FIRST_ID].help);
    if (id == ATMOSPHERE_FIRST_ID + ATMOSPHERE_CUSTOM)
        return language::Tr("options.atmosphere.custom.help");
    if (id >= ATMOSPHERE_FIRST_ID && id < ATMOSPHERE_FIRST_ID + ATMOSPHERE_CUSTOM)
        return language::Tr("options.atmosphere.help");
    if (id >= MAP_FIRST_ID && id < MAP_FIRST_ID + 3)
        return language::Tr("options.smooth_map.help");
    if (id >= AUTOSAVE_FIRST_ID && id < AUTOSAVE_FIRST_ID + AUTOSAVE_CHOICES)
        return language::Tr("options.autosave.help");
    if (id >= RUMBLE_FIRST_ID && id < RUMBLE_FIRST_ID + 3)
        return language::Tr("options.rumble.help");
    if (id >= HINTS_FIRST_ID && id < HINTS_FIRST_ID + 3)
        return language::Tr("options.button_hints.help");
    if (id >= POINTER_SPEED_FIRST_ID && id < POINTER_SPEED_FIRST_ID + 3)
        return language::Tr("options.pointer_speed.help");
    if (id == ORIGINAL_ID)
        return language::Tr("options.original.help");
    return id == DEFAULT_ID ? language::Tr("options.default.help") : NULL;
}

bool TMoreOptionsWindow::isSilent(i32 id) const
{
    return id >= CHECK_FIRST_ID && id < CHECK_FIRST_ID + CHECK_COUNT;
}
