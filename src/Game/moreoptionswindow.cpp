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
#include "leatherbutton.h"
#include "message.h"
#include "misc.h"
#include "prefs.h"
#include "resourcemanager.h"
#include "sample.h"
#include "soundmgr.h"
#include "textwdgt.h"
#include "winmgr.h"
#include "wingraph.h"

namespace {

const i32 WINDOW_WIDTH = 512;
const i32 WINDOW_HEIGHT = 448;
const i32 LEFT = 30;
const i32 RIGHT = 266;
const i32 COLUMN_WIDTH = 216;
const i32 HEADING_HEIGHT = 20;
const i32 CHECK_STEP = 28;

struct TCheck {
    i32 x;
    i32 y;
    const char* text;
    const char* help;
    i32 TAdditions::*value;  // NULL for the opening movies
};

const TCheck g_checks[] = {
    { LEFT, 80, HOMM3_CODE("options.wide_screen"), HOMM3_CODE("options.wide_screen.help"),
      &TAdditions::wideScreen },
    { LEFT, 80 + CHECK_STEP, HOMM3_CODE("options.soft_shadows"),
      HOMM3_CODE("options.soft_shadows.help"), &TAdditions::softShadows },
    { LEFT, 80 + 2 * CHECK_STEP, HOMM3_CODE("options.opening_movies"),
      HOMM3_CODE("options.opening_movies.help"), NULL },
    { LEFT, 198, HOMM3_CODE("options.smooth_map"), HOMM3_CODE("options.smooth_map.help"),
      &TAdditions::smoothMap },
    { LEFT, 198 + CHECK_STEP, HOMM3_CODE("options.free_scrolling"),
      HOMM3_CODE("options.free_scrolling.help"), &TAdditions::freeScroll },
    { RIGHT, 80, HOMM3_CODE("options.smooth_battle"), HOMM3_CODE("options.smooth_battle.help"),
      &TAdditions::smoothBattle },
    { RIGHT, 80 + CHECK_STEP, HOMM3_CODE("options.turn_order"),
      HOMM3_CODE("options.turn_order.help"), &TAdditions::turnOrder },
    { RIGHT, 80 + 2 * CHECK_STEP, HOMM3_CODE("options.kills"), HOMM3_CODE("options.kills.help"),
      &TAdditions::killsInEstimate },
    { RIGHT, 198, HOMM3_CODE("options.button_hints"), HOMM3_CODE("options.button_hints.help"),
      &TAdditions::buttonHints }
};
const i32 CHECK_COUNT = sizeof(g_checks) / sizeof(g_checks[0]);

enum { AUTOSAVE_OFF, AUTOSAVE_END, AUTOSAVE_BOTH };

i32 autosaveChoice()
{
    if (!gConfig.AutoSave)
        return AUTOSAVE_OFF;
    return gAdditions.autosaveStart ? AUTOSAVE_BOTH : AUTOSAVE_END;
}

class TField : public border {
public:
    TField(i32 x, i32 y, i32 w, i32 h) : border(x, y, w, h, NO_WIDGET_ID, widget::BORDER) {}
    virtual void Draw() const
    {
        leather::DrawField(parentWindow->x + x, parentWindow->y + y, width, height);
    }
};

// A line across the leather.
class TGroove : public border {
public:
    TGroove(i32 x, i32 y, i32 w, i32 h) : border(x, y, w, h, NO_WIDGET_ID, widget::BORDER) {}
    virtual void Draw() const
    {
        Bitmap16Bit* const screen = gpWindowManager->screenBitmap;
        const i32 left = parentWindow->x + x;
        const i32 top = parentWindow->y + y;
        const bool lies = width > height;
        screen->FillRect(left, top, lies ? width : 1, lies ? 1 : height, leather::Dark());
        screen->FillRect(left + !lies, top + lies, lies ? width : 1, lies ? 1 : height,
                         leather::Light());
    }
};

}

TMoreOptionsWindow::TMoreOptionsWindow()
    : CAdvPopup((SCREEN_WIDTH - WINDOW_WIDTH) / 2, (SCREEN_HEIGHT - WINDOW_HEIGHT) / 2,
                WINDOW_WIDTH, WINDOW_HEIGHT, SAVEBACK | DROP_SHADOW),
      m_changed(false)
{
    addFrame();
    addHeading(LEFT, 20, language::Tr("options.more"), "bigfont.fnt", WINDOW_WIDTH - 2 * LEFT);
    addHeading(LEFT, 56, language::Tr("options.picture"), "medfont.fnt", COLUMN_WIDTH);
    addHeading(LEFT, 174, language::Tr("options.adventure_map"), "medfont.fnt", COLUMN_WIDTH);
    addHeading(LEFT, 264, language::Tr("options.autosave"), "medfont.fnt", COLUMN_WIDTH);
    addHeading(RIGHT, 56, language::Tr("options.battle"), "medfont.fnt", COLUMN_WIDTH);
    addHeading(RIGHT, 174, language::Tr("options.controller"), "medfont.fnt", COLUMN_WIDTH);
    addHeading(RIGHT, 232, language::Tr("options.rumble"), "medfont.fnt", COLUMN_WIDTH);
    addHeading(RIGHT, 294, language::Tr("options.pointer_speed"), "medfont.fnt", COLUMN_WIDTH);
    Widgets.push_back(new TGroove(WINDOW_WIDTH / 2 - 1, 56, 2, 296));
    Widgets.push_back(new TGroove(LEFT, 360, WINDOW_WIDTH - 2 * LEFT, 2));

    for (i32 i = 0; i < CHECK_COUNT; ++i) {
        Widgets.push_back(new iconWidget(g_checks[i].x + 4, g_checks[i].y, 32, 24,
                                         CHECK_FIRST_ID + i, "sysopchk.def"));
        Widgets.push_back(new textWidget(
            g_checks[i].x + 41, g_checks[i].y, COLUMN_WIDTH - 41, 24,
            language::Tr(g_checks[i].text), "medfont.fnt", font::PRIMARY, NO_WIDGET_ID,
            font::VERT_CENTER_JUSTIFIED));
    }

    const char* const autosave[] = { language::Tr("options.off"),
                                     language::Tr("options.autosave.end"),
                                     language::Tr("options.autosave.both") };
    addRow(LEFT, 286, AUTOSAVE_FIRST_ID, autosave);
    const char* const rumble[] = { language::Tr("options.off"),
                                   language::Tr("options.rumble.light"),
                                   language::Tr("options.rumble.full") };
    addRow(RIGHT, 254, RUMBLE_FIRST_ID, rumble);
    static const char* const speeds[] = { "sysopb9.def", "sysob10.def", "sysob11.def" };
    Widgets.push_back(new TField(RIGHT + 9, 315, 197, 34));
    for (i32 i = 0; i < 3; ++i)
        Widgets.push_back(new button(RIGHT + 11 + i * 65, 316, 62, 32,
                                     POINTER_SPEED_FIRST_ID + i, speeds[i]));

    Widgets.push_back(new TLeatherButton(LEFT, 384, 140, 24, ORIGINAL_ID,
                                         language::Tr("options.original"), KEYCODE_O));
    Widgets.push_back(new button(190, 372, 100, 48, DEFAULT_ID, "codefaul.def", 1, 0, false,
                                 KEYCODE_D));
    // The System Options or the main menu are behind this window, not the game.
    button* const close = new button(316, 376, 166, 40, DIALOG_RETURN_OK, "scnrback.def",
                                     button::eButtonNormal, button::eButtonSelected, false,
                                     KEYCODE_ESCAPE);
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

// The leather and the red edge of the game's message boxes, in the player's
// color once there is a player. The pieces have no number, or the focus would
// stop at them.
void TMoreOptionsWindow::addFrame()
{
    const i32 TILE = 256;
    const i32 EDGE = 64;
    for (i32 top = 0; top < WINDOW_HEIGHT; top += TILE)
        for (i32 left = 0; left < WINDOW_WIDTH; left += TILE)
            Widgets.push_back(new bitmapBorder(
                left, top, TILE, WINDOW_HEIGHT - top < TILE ? WINDOW_HEIGHT - top : TILE, NO_WIDGET_ID,
                "diboxbck.pcx", widget::BITMAP_BORDER));
    const i32 columns = WINDOW_WIDTH / EDGE;
    const i32 rows = WINDOW_HEIGHT / EDGE;
    for (i32 row = 0; row < rows; ++row) {
        for (i32 column = 0; column < columns; ++column) {
            const bool isLeft = column == 0;
            const bool isRight = column == columns - 1;
            const bool isTop = row == 0;
            const bool isBottom = row == rows - 1;
            if (!isLeft && !isRight && !isTop && !isBottom)
                continue;
            i32 frame;
            if (isTop)
                frame = isLeft ? 0 : isRight ? 1 : 6;
            else if (isBottom)
                frame = isLeft ? 2 : isRight ? 3 : 7;
            else
                frame = isLeft ? 4 : 5;
            iconWidget* const edge = new iconWidget(column * EDGE, row * EDGE, EDGE, EDGE, NO_WIDGET_ID,
                                                    "dialgbox.def", frame);
            Widgets.push_back(edge);
            if (gpAdvManager && gpAdvManager->advWindow && gpGame)
                edge->send_message(widget::WIDGET_SET_PLAYER_PALETTE_COLORS,
                                   gpGame->GetLocalPlayerGamePos());
        }
    }
}

void TMoreOptionsWindow::addHeading(i32 x, i32 y, const char* text, const char* fontName, i32 width)
{
    const i32 height = width > COLUMN_WIDTH ? 28 : HEADING_HEIGHT;
    Widgets.push_back(new TField(x, y, width, height));
    Widgets.push_back(new textWidget(x, y, width, height, text, fontName, font::HEADING,
                                     NO_WIDGET_ID,
                                     font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
}

void TMoreOptionsWindow::addRow(i32 x, i32 y, i32 firstID, const char* const* texts)
{
    const i32 width = COLUMN_WIDTH / 3;
    for (i32 i = 0; i < 3; ++i)
        Widgets.push_back(new TLeatherButton(x + i * width, y, width, 30, firstID + i, texts[i], 0, true));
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
        // A map that jumps by squares cannot stay between two.
        if (value == &TAdditions::smoothMap && !wanted.smoothMap)
            wanted.freeScroll = 0;
        if (value == &TAdditions::freeScroll && wanted.freeScroll)
            wanted.smoothMap = 1;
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
