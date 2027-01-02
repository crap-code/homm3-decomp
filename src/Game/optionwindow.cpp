#include "optionwindow.h"

#include "advmgr.h"
#include "atmosphere.h"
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
#include "sample.h"
#include "soundmgr.h"
#include "textwdgt.h"
#include "winmgr.h"
#include "wingraph.h"

namespace {

// The picture that gives the parts.
const char* const PICTURE = "SysOpBck.pcx";
const i32 PICTURE_HEIGHT = 487;
const i32 BOTTOM_EDGE = 24;
// With the ornaments of the lower corners.
const i32 CORNER_HEIGHT = 50;

}

TOptionWindow::TOptionWindow(i32 height)
    : CAdvPopup((SCREEN_WIDTH - WIDTH) / 2, (SCREEN_HEIGHT - height) / 2, WIDTH, height,
                SAVEBACK | DROP_SHADOW),
      m_changed(false)
{
}

TOptionWindow::~TOptionWindow()
{
    for (std::vector<widget*>::iterator it = Widgets.begin(); it != Widgets.end(); ++it)
        delete *it;
}

i32 TOptionWindow::lineTop() const
{
    return height - FOOT_HEIGHT;
}

// The frame and the title of System Options around plain leather. The frame has
// the player's color once there is a player.
void TOptionWindow::addBackground(const char* title)
{
    const i32 edgeTop = height - BOTTOM_EDGE;
    bitmapBorder* const top = new bitmapBorder(0, 0, WIDTH, edgeTop, NO_WIDGET_ID, PICTURE,
                                               widget::BITMAP_BORDER);
    if (gpAdvManager && gpAdvManager->advWindow && gpGame)
        top->SetPlayerPaletteColors(gpGame->GetLocalPlayerGamePos());
    Widgets.push_back(top);
    // In a window taller than the picture its plain sides go on, down to the corners.
    if (height > PICTURE_HEIGHT) {
        const i32 PLAIN_SIDES = 200;
        const i32 from = PICTURE_HEIGHT - CORNER_HEIGHT;
        const i32 corners = height - CORNER_HEIGHT;
        Widgets.push_back(new TPicturePiece(0, from, WIDTH, corners - from, PICTURE, 0, PLAIN_SIDES));
        Widgets.push_back(new TPicturePiece(0, corners, WIDTH, CORNER_HEIGHT - BOTTOM_EDGE, PICTURE,
                                            0, from));
    }
    Widgets.push_back(new TPicturePiece(0, edgeTop, WIDTH, BOTTOM_EDGE, PICTURE, 0,
                                        PICTURE_HEIGHT - BOTTOM_EDGE));
    const i32 TITLE_BOTTOM = 53;
    Widgets.push_back(new TLeatherArea(LEFT, TITLE_BOTTOM, 437, edgeTop - TITLE_BOTTOM));
    Widgets.push_back(new TPicturePiece(26, lineTop(), 218, 3, PICTURE, 238, 266));
    Widgets.push_back(new TPicturePiece(244, lineTop(), 217, 3, PICTURE, 244, 266));
    Widgets.push_back(new textWidget(26, 19, 432, 28, title, "bigfont.fnt",
                                     font::HEADING, NO_WIDGET_ID,
                                     font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
}

// From the picture's part without a crossing line.
void TOptionWindow::addUprightLine(i32 top)
{
    const i32 PART = 180;
    for (i32 y = top; y < lineTop(); y += PART)
        Widgets.push_back(new TPicturePiece(239, y, 4, lineTop() - y < PART ? lineTop() - y : PART,
                                            PICTURE, 232, 60));
}

// The dark box of the window's title, as small as its corners allow.
void TOptionWindow::addSection(i32 x, i32 y, i32 width, const char* heading)
{
    const i32 TITLE_TOP = 18;
    const i32 TITLE_BOTTOM = 47;
    const i32 TITLE_RIGHT = 461;
    const i32 HALF = 12;
    const i32 first = width / 2;
    const i32 second = width - first;
    for (i32 lower = 0; lower < 2; ++lower) {
        const i32 from = lower ? TITLE_BOTTOM - HALF : TITLE_TOP;
        Widgets.push_back(new TPicturePiece(x, y + lower * HALF, first, HALF, PICTURE, 24, from));
        Widgets.push_back(new TPicturePiece(x + first, y + lower * HALF, second, HALF,
                                            PICTURE, TITLE_RIGHT - second, from));
    }
    Widgets.push_back(new textWidget(x + 2, y, width - 4, 2 * HALF, heading,
                                     "medfont.fnt", font::HEADING, NO_WIDGET_ID,
                                     font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
}

void TOptionWindow::addGroup(i32 x, i32 y, const char* heading, i32 firstID,
                             const char* const* texts, i32 count, const i32* widths)
{
    static const char* const speeds[] = { "sysopb9.def", "sysob10.def", "sysob11.def" };
    const i32 HEIGHT = TOptionButton::CHOICE_HEIGHT;
    const i32 GAP = 2;
    const i32 ROOM = 3 * TOptionButton::CHOICE_WIDTH + 2 * GAP;
    const i32 equal = (ROOM - (count - 1) * GAP) / count;
    // The scroll speed's frame, which has three places.
    Widgets.push_back(new TPicturePiece(x, y, COLUMN_WIDTH, 58, PICTURE, 24, 187));
    Widgets.push_back(new textWidget(x + 2, y + 1, 193, 20, heading, "medfont.fnt", font::HEADING,
                                     NO_WIDGET_ID,
                                     font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    const bool isPlain = count == 3 && !widths;
    TOptionButton::TKind kind = isPlain ? TOptionButton::CHOICE : TOptionButton::LEATHER;
    for (i32 i = 0; texts && !isPlain && i < count; ++i) {
        if (!TOptionButton::Fits(texts[i], widths ? widths[i] : equal))
            kind = TOptionButton::SMALL_LEATHER;
    }
    i32 left = x + 4;
    for (i32 i = 0; i < count; ++i) {
        const i32 width = widths ? widths[i] : equal;
        if (texts)
            Widgets.push_back(new TOptionButton(
                kind, left, y + 23, width,
                HEIGHT, firstID + i, texts[i]));
        else
            Widgets.push_back(new button(left, y + 23, width, HEIGHT, firstID + i, speeds[i]));
        left += width + GAP;
    }
}

void TOptionWindow::addCheck(i32 x, i32 y, i32 id, const char* text)
{
    const i32 INDENT = 4;
    const i32 TEXT = INDENT + 36;
    Widgets.push_back(new iconWidget(x + INDENT, y, 32, 24, id, "sysopchk.def"));
    Widgets.push_back(new textWidget(x + TEXT, y, COLUMN_WIDTH - TEXT, 24, text, "medfont.fnt",
                                     font::PRIMARY, NO_WIDGET_ID, font::VERT_CENTER_JUSTIFIED));
}

void TOptionWindow::showCheck(i32 id, bool on)
{
    GetWidget(id)->send_message(widget::WIDGET_SET_ICON_FRAME, on);
}

void TOptionWindow::addButtons(i32 firstID, const char* firstText, i32 firstKey)
{
    const i32 top = lineTop() + 13;
    const i32 GOLD_WIDTH = TOptionButton::GOLD_WIDTH;
    const i32 GOLD_HEIGHT = TOptionButton::GOLD_HEIGHT;
    if (firstText)
        Widgets.push_back(new TOptionButton(TOptionButton::GOLD, 28, top, GOLD_WIDTH, GOLD_HEIGHT,
                                            firstID, firstText, firstKey));
    Widgets.push_back(new button(246, top, GOLD_WIDTH, GOLD_HEIGHT, DEFAULT_ID, "codefaul.def", 1,
                                 0, false, KEYCODE_D));
    // Another window or the main menu is behind this one, not the game.
    TOptionButton* const close = new TOptionButton(
        TOptionButton::GOLD, 357, top, GOLD_WIDTH, GOLD_HEIGHT, DIALOG_RETURN_OK,
        language::Tr("options.return"), KEYCODE_ESCAPE);
    close->set_hotkey(KEYCODE_ENTER);
    Widgets.push_back(close);
}

void TOptionWindow::addAll()
{
    AddWidgetsToMessageStream();
    showAll();
}

void TOptionWindow::showRow(i32 firstID, i32 count, i32 chosen)
{
    for (i32 i = 0; i < count; ++i)
        GetWidget(firstID + i)->send_message(
            i == chosen ? widget::WIDGET_SET_STATUS : widget::WIDGET_CLEAR_STATUS,
            widget::WIDGET_DIMMED_NODRAW);
}

void TOptionWindow::DoModal()
{
    m_changed = false;
    heroWindow::DoModal(false);
    if (m_changed) {
        atmosphere::SaveSettings();
        WritePrefs();
    }
}

i32 TOptionWindow::WindowHandler(message& msg)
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
        if (isSilent(id) && button::click_sample) {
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
