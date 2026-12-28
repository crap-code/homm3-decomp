#include "moreoptionswindow.h"

#include "advmgr.h"
#include "bitmap16.h"
#include "border.h"
#include "button.h"
#include "font.h"
#include "game.h"
#include "iconwdgt.h"
#include "kb.h"
#include "language.h"
#include "message.h"
#include "misc.h"
#include "optionparts.h"
#include "prefs.h"
#include "resourcemanager.h"
#include "sample.h"
#include "soundmgr.h"
#include "textwdgt.h"
#include "winmgr.h"
#include "wingraph.h"

namespace {

// The width of System Options, whose picture gives the parts.
const char* const PICTURE = "SysOpBck.pcx";
const i32 WINDOW_WIDTH = 481;
const i32 WINDOW_HEIGHT = 447;
const i32 PICTURE_HEIGHT = 487;
const i32 BOTTOM_EDGE = 24;
// Two columns with the same rows in both.
const i32 LEFT = 24;
const i32 RIGHT = 259;
const i32 COLUMN_WIDTH = 198;
const i32 CHECK_LEFT = 4;
const i32 UPPER_SECTION = 55;
const i32 FIRST_CHECK = 84;
const i32 CHECK_STEP = 29;
const i32 LOWER_SECTION = 177;
const i32 FIRST_GROUP = 206;
const i32 SECOND_GROUP = 269;
const i32 LAST_CHECK = 332;
const i32 LINE_TOP = 361;
const i32 BUTTON_TOP = 374;

struct TCheck {
    i32 column;
    i32 y;
    const char* text;
    const char* help;
    i32 TAdditions::*value;  // NULL for the opening movies
};

const TCheck g_checks[] = {
    { LEFT, FIRST_CHECK, HOMM3_CODE("options.wide_screen"),
      HOMM3_CODE("options.wide_screen.help"),
      &TAdditions::wideScreen },
    { LEFT, FIRST_CHECK + CHECK_STEP, HOMM3_CODE("options.soft_shadows"),
      HOMM3_CODE("options.soft_shadows.help"),
      &TAdditions::softShadows },
    { LEFT, FIRST_CHECK + 2 * CHECK_STEP, HOMM3_CODE("options.opening_movies"),
      HOMM3_CODE("options.opening_movies.help"), NULL },
    { RIGHT, FIRST_CHECK, HOMM3_CODE("options.smooth_battle"),
      HOMM3_CODE("options.smooth_battle.help"),
      &TAdditions::smoothBattle },
    { RIGHT, FIRST_CHECK + CHECK_STEP, HOMM3_CODE("options.turn_order"),
      HOMM3_CODE("options.turn_order.help"),
      &TAdditions::turnOrder },
    { RIGHT, FIRST_CHECK + 2 * CHECK_STEP, HOMM3_CODE("options.kills"),
      HOMM3_CODE("options.kills.help"),
      &TAdditions::killsInEstimate },
    { RIGHT, LAST_CHECK, HOMM3_CODE("options.button_hints"),
      HOMM3_CODE("options.button_hints.help"),
      &TAdditions::buttonHints }
};
const i32 CHECK_COUNT = sizeof(g_checks) / sizeof(g_checks[0]);

enum { MAP_BY_SQUARES, MAP_SMOOTH, MAP_FREE };

i32 mapChoice()
{
    if (!gAdditions.smoothMap)
        return MAP_BY_SQUARES;
    return gAdditions.freeScroll ? MAP_FREE : MAP_SMOOTH;
}

enum { AUTOSAVE_OFF, AUTOSAVE_END, AUTOSAVE_BOTH };

i32 autosaveChoice()
{
    if (!gConfig.AutoSave)
        return AUTOSAVE_OFF;
    return gAdditions.autosaveStart ? AUTOSAVE_BOTH : AUTOSAVE_END;
}

}

TMoreOptionsWindow::TMoreOptionsWindow()
    : CAdvPopup((SCREEN_WIDTH - WINDOW_WIDTH) / 2, (SCREEN_HEIGHT - WINDOW_HEIGHT) / 2,
                WINDOW_WIDTH, WINDOW_HEIGHT, SAVEBACK | DROP_SHADOW),
      m_changed(false)
{
    addBackground();
    Widgets.push_back(new textWidget(26, 19, 432, 28, language::Tr("options.more"), "bigfont.fnt",
                                     font::HEADING, NO_WIDGET_ID,
                                     font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    addSection(LEFT, UPPER_SECTION, language::Tr("options.picture"));
    addSection(RIGHT, UPPER_SECTION, language::Tr("options.battle"));
    addSection(LEFT, LOWER_SECTION, language::Tr("options.adventure_map"));
    addSection(RIGHT, LOWER_SECTION, language::Tr("options.controller"));

    const char* const map[] = { language::Tr("options.off"), language::Tr("options.on"),
                                language::Tr("options.smooth_map.free") };
    addGroup(LEFT, FIRST_GROUP, language::Tr("options.smooth_map"), MAP_FIRST_ID, map);
    const char* const autosave[] = { language::Tr("options.off"),
                                     language::Tr("options.autosave.end"),
                                     language::Tr("options.autosave.both") };
    addGroup(LEFT, SECOND_GROUP, language::Tr("options.autosave"), AUTOSAVE_FIRST_ID, autosave);
    addGroup(RIGHT, FIRST_GROUP, language::Tr("options.pointer_speed"), POINTER_SPEED_FIRST_ID,
             NULL);
    const char* const rumble[] = { language::Tr("options.off"),
                                   language::Tr("options.rumble.low"),
                                   language::Tr("options.rumble.high") };
    addGroup(RIGHT, SECOND_GROUP, language::Tr("options.rumble"), RUMBLE_FIRST_ID, rumble);

    for (i32 i = 0; i < CHECK_COUNT; ++i) {
        const TCheck& check = g_checks[i];
        const i32 left = check.column + CHECK_LEFT;
        Widgets.push_back(new iconWidget(left, check.y, 32, 24, CHECK_FIRST_ID + i,
                                         "sysopchk.def"));
        Widgets.push_back(new textWidget(left + 36, check.y, COLUMN_WIDTH - CHECK_LEFT - 36, 24,
                                         language::Tr(check.text), "medfont.fnt", font::PRIMARY,
                                         NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));
    }

    const i32 WIDTH = TOptionButton::GOLD_WIDTH;
    const i32 HEIGHT = TOptionButton::GOLD_HEIGHT;
    Widgets.push_back(new TOptionButton(TOptionButton::GOLD, 28, BUTTON_TOP, WIDTH, HEIGHT,
                                        ORIGINAL_ID, language::Tr("options.original"), KEYCODE_O));
    Widgets.push_back(new button(246, BUTTON_TOP, WIDTH, HEIGHT, DEFAULT_ID, "codefaul.def", 1, 0,
                                 false, KEYCODE_D));
    // The System Options or the main menu are behind this window, not the game.
    TOptionButton* const close = new TOptionButton(
        TOptionButton::GOLD, 357, BUTTON_TOP, WIDTH, HEIGHT, DIALOG_RETURN_OK,
        language::Tr("options.return"), KEYCODE_ESCAPE);
    close->set_hotkey(KEYCODE_ENTER);
    Widgets.push_back(close);

    for (std::vector<widget*>::iterator it = Widgets.begin(); it != Widgets.end(); ++it) {
        if (*it)
            AddWidget(*it, APPEND_PRIORITY);
        else
            MemError();
    }
    showAll();
}

TMoreOptionsWindow::~TMoreOptionsWindow()
{
    for (std::vector<widget*>::iterator it = Widgets.begin(); it != Widgets.end(); ++it)
        delete *it;
}

// The frame and the title of System Options around plain leather. The frame has the player's color once there is a player.
void TMoreOptionsWindow::addBackground()
{
    const i32 edgeTop = WINDOW_HEIGHT - BOTTOM_EDGE;
    bitmapBorder* const top = new bitmapBorder(0, 0, WINDOW_WIDTH, edgeTop, NO_WIDGET_ID, PICTURE,
                                               widget::BITMAP_BORDER);
    if (gpAdvManager && gpAdvManager->advWindow && gpGame)
        top->SetPlayerPaletteColors(gpGame->GetLocalPlayerGamePos());
    Widgets.push_back(top);
    Widgets.push_back(new TPicturePiece(0, edgeTop, WINDOW_WIDTH, BOTTOM_EDGE, PICTURE, 0,
                                        PICTURE_HEIGHT - BOTTOM_EDGE));
    const i32 TITLE_BOTTOM = 53;
    Widgets.push_back(new TLeatherArea(LEFT, TITLE_BOTTOM, 437, edgeTop - TITLE_BOTTOM));
    // The upright line, from the picture's part without a crossing one.
    const i32 PART = 180;
    for (i32 y = TITLE_BOTTOM; y < LINE_TOP; y += PART)
        Widgets.push_back(new TPicturePiece(239, y, 4, LINE_TOP - y < PART ? LINE_TOP - y : PART,
                                            PICTURE, 232, 60));
    Widgets.push_back(new TPicturePiece(26, LINE_TOP, 218, 3, PICTURE, 238, 266));
    Widgets.push_back(new TPicturePiece(244, LINE_TOP, 217, 3, PICTURE, 244, 266));
}

// The dark box of the window's title, as small as its corners allow.
void TMoreOptionsWindow::addSection(i32 x, i32 y, const char* heading)
{
    const i32 TITLE_TOP = 18;
    const i32 TITLE_BOTTOM = 47;
    const i32 TITLE_RIGHT = 461;
    const i32 HALF = 12;
    const i32 WIDTH = COLUMN_WIDTH / 2;
    for (i32 lower = 0; lower < 2; ++lower) {
        const i32 from = lower ? TITLE_BOTTOM - HALF : TITLE_TOP;
        Widgets.push_back(new TPicturePiece(x, y + lower * HALF, WIDTH, HALF, PICTURE, 24, from));
        Widgets.push_back(new TPicturePiece(x + WIDTH, y + lower * HALF, WIDTH, HALF, PICTURE,
                                            TITLE_RIGHT - WIDTH, from));
    }
    Widgets.push_back(new textWidget(x + 2, y, COLUMN_WIDTH - 4, 2 * HALF, heading,
                                     "medfont.fnt", font::HEADING, NO_WIDGET_ID,
                                     font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
}

// Without texts the choices are the arrows of the scroll speed.
void TMoreOptionsWindow::addGroup(i32 x, i32 y, const char* heading, i32 firstID,
                                  const char* const* texts)
{
    static const char* const speeds[] = { "sysopb9.def", "sysob10.def", "sysob11.def" };
    const i32 WIDTH = TOptionButton::CHOICE_WIDTH;
    const i32 HEIGHT = TOptionButton::CHOICE_HEIGHT;
    // The scroll speed's frame, which has three places.
    Widgets.push_back(new TPicturePiece(x, y, COLUMN_WIDTH, 58, PICTURE, 24, 187));
    Widgets.push_back(new textWidget(x + 2, y + 1, 193, 20, heading, "medfont.fnt", font::HEADING,
                                     NO_WIDGET_ID,
                                     font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    for (i32 i = 0; i < 3; ++i) {
        const i32 left = x + 4 + i * (WIDTH + 2);
        if (texts)
            Widgets.push_back(new TOptionButton(TOptionButton::CHOICE, left, y + 23, WIDTH,
                                                HEIGHT, firstID + i, texts[i]));
        else
            Widgets.push_back(new button(left, y + 23, WIDTH, HEIGHT, firstID + i, speeds[i]));
    }
}

void TMoreOptionsWindow::showRow(i32 firstID, i32 chosen)
{
    for (i32 i = 0; i < 3; ++i)
        GetWidget(firstID + i)->send_message(
            i == chosen ? widget::WIDGET_SET_STATUS : widget::WIDGET_CLEAR_STATUS,
            widget::WIDGET_DIMMED_NODRAW);
}

void TMoreOptionsWindow::showAll()
{
    for (i32 i = 0; i < CHECK_COUNT; ++i) {
        const i32 value = g_checks[i].value ? gAdditions.*g_checks[i].value : giShowIntro != 0;
        GetWidget(CHECK_FIRST_ID + i)->send_message(widget::WIDGET_SET_ICON_FRAME, value);
    }
    showRow(MAP_FIRST_ID, mapChoice());
    showRow(AUTOSAVE_FIRST_ID, autosaveChoice());
    showRow(RUMBLE_FIRST_ID, gAdditions.rumble);
    showRow(POINTER_SPEED_FIRST_ID, gAdditions.pointerSpeed);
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
    } else if (id >= MAP_FIRST_ID && id < MAP_FIRST_ID + 3) {
        // A map that jumps by squares cannot stay between two.
        wanted.smoothMap = id != MAP_FIRST_ID + MAP_BY_SQUARES;
        wanted.freeScroll = id == MAP_FIRST_ID + MAP_FREE;
    } else if (id >= AUTOSAVE_FIRST_ID && id < AUTOSAVE_FIRST_ID + 3) {
        gConfig.AutoSave = id != AUTOSAVE_FIRST_ID + AUTOSAVE_OFF;
        wanted.autosaveStart = id == AUTOSAVE_FIRST_ID + AUTOSAVE_BOTH;
    } else if (id >= RUMBLE_FIRST_ID && id < RUMBLE_FIRST_ID + 3) {
        wanted.rumble = id - RUMBLE_FIRST_ID;
    } else if (id >= POINTER_SPEED_FIRST_ID && id < POINTER_SPEED_FIRST_ID + 3) {
        wanted.pointerSpeed = id - POINTER_SPEED_FIRST_ID;
    } else if (id == ORIGINAL_ID || id == DEFAULT_ID) {
        wanted = id == ORIGINAL_ID ? OriginalAdditions() : DefaultAdditions();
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
    if (id >= MAP_FIRST_ID && id < MAP_FIRST_ID + 3)
        return language::Tr("options.smooth_map.help");
    if (id >= AUTOSAVE_FIRST_ID && id < AUTOSAVE_FIRST_ID + 3)
        return language::Tr("options.autosave.help");
    if (id >= RUMBLE_FIRST_ID && id < RUMBLE_FIRST_ID + 3)
        return language::Tr("options.rumble.help");
    if (id >= POINTER_SPEED_FIRST_ID && id < POINTER_SPEED_FIRST_ID + 3)
        return language::Tr("options.pointer_speed.help");
    if (id == ORIGINAL_ID)
        return language::Tr("options.original.help");
    return id == DEFAULT_ID ? language::Tr("options.default.help") : NULL;
}

void TMoreOptionsWindow::DoModal()
{
    m_changed = false;
    heroWindow::DoModal(false);
    if (m_changed)
        WritePrefs();
}

i32 TMoreOptionsWindow::WindowHandler(message& msg)
{
    if (const i32 result = CAdvPopup::WindowHandler(msg))
        return result;
    PollSound();
    if (msg.qualifier & MESSAGE_MODIFIER_RIGHT) {
        if (msg.codeX == widget::WIDGET_SELECT || msg.codeX == widget::WIDGET_RIGHT_SELECT) {
            if (const char* help = helpOf(msg.codeY))
                NormalDialog(help, NORMAL_DIALOG_POPUP);
        }
        return MESSAGE_DISPATCH_CONSUME;
    }
    if (msg.id != MESSAGE_WIDGET)
        return MESSAGE_DISPATCH_CONSUME;
    if (msg.codeX == widget::WIDGET_SELECT) {
        // Buttons click by themselves.
        const i32 id = findWidget(msg.mouseX, msg.mouseY);
        if (id >= CHECK_FIRST_ID && id < CHECK_FIRST_ID + CHECK_COUNT && button::click_sample) {
            button::click_sample->memSample.memVolume = BUTTON_CLICK_VOLUME;
            button::click_sample->memSample.memLooping = MILES_PLAY_ONCE;
            button::click_sample->memSample.memCindex = SOUND_CHANNEL_EFFECTS;
            gpSoundManager->MemorySample(button::click_sample);
        }
    } else if (msg.codeX == widget::WIDGET_DESELECT) {
        if (msg.codeY == DIALOG_RETURN_OK) {
            gpWindowManager->dialogReturn = msg.codeY;
            msg.id = MESSAGE_WIDGET;
            msg.codeY = widget::WIDGET_END_DIALOG;
            msg.codeX = widget::WIDGET_END_DIALOG;
            return MESSAGE_DISPATCH_FORWARD;
        }
        if (choose(msg.codeY)) {
            m_changed = true;
            showAll();
            DrawWindow(true);
        }
    }
    return MESSAGE_DISPATCH_CONSUME;
}
