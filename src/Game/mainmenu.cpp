#include "text.h"

// Declare the handler before its friend declaration to keep it local.
struct message;
static i32 MainMenuHandler(message& msg);
#include "mainmenu.h"

#include "button.h"
#include "exec.h"
#include "font.h"
#include "gametypewindow.h"
#include "hintline.h"
#include "kb.h"
#include "kbwin.h"
#include "language.h"
#include "misc.h"
#include "sidepanel.h"
#include "smackmgr.h"
#include "soundmgr.h"
#include "systemoptionswindow.h"
#include "terrain.h"
#include "widget.h"
#include "wingraph.h"
#include "winmgr.h"

TMainMenu* MainMenu;

static const TMainMenuButtonRect g_mainMenuButtonRects[5] = {
    {540,  10, 207, 121},
    {532, 132, 226, 120},
    {524, 251, 239, 106},
    {557, 359, 173, 110},
    {586, 469, 114, 102}
};

namespace {

const i32 PANEL_LEFT = side_panel::EDGE;
const i32 PANEL_TOP = 30;
const i32 PANEL_WIDTH = 124;
const i32 LINE = 16;
const i32 TITLE = 22;

// Continue, on the leather beside the menu:
//
//     +----------------+
//     |  (Y) Continue  |
//     |  +----------+  |
//     |  | picture  |  |
//     |  +----------+  |
//     |   Arrogance    |
//     |  Month 1, Day 2|
//     +----------------+
//
// Where the leather is too narrow only its key works.
class TContinuePanel : public button {
public:
    explicit TContinuePanel(const last_game::TLastGame& game)
        : button(SCREEN_WIDTH + PANEL_LEFT, PANEL_TOP, PANEL_WIDTH, heightFor(game),
                 TMainMenu::CONTINUE_ID, "gspbutt.def", 0, 1, false, KEYCODE_G),
          m_game(game), m_leather(PANEL_WIDTH, height), m_hasLeather(false),
          m_margin(-1), m_sign(false)
    {
    }

    virtual void Draw() const
    {
        m_margin = screenMargin();
        m_sign = hint_line::Wanted();
        if (!side_panel::Fits(PANEL_WIDTH))
            return;
        side_panel::Painting painting(PANEL_LEFT, PANEL_TOP, PANEL_WIDTH, height);
        Bitmap16Bit& canvas = painting.Canvas();
        const i32 left = painting.X();
        if (!m_hasLeather)
            m_leather.Grab(&canvas, left, PANEL_TOP);
        m_hasLeather = true;
        m_leather.Draw(0, 0, PANEL_WIDTH, height, &canvas, left, PANEL_TOP, false);
        canvas.Darken(left, PANEL_TOP, PANEL_WIDTH, height);
        const bool bright = (status & (WIDGET_HIGHLIGHTED | WIDGET_SELECTED)) != 0;
        const u16 gold = static_cast<u16>(bright ? RGBto16(255, 248, 200) : RGBto16(231, 206, 115));
        canvas.FrameRect(left, PANEL_TOP, PANEL_WIDTH, height, static_cast<u16>(RGBto16(33, 20, 8)));
        canvas.FrameRect(left + 1, PANEL_TOP + 1, PANEL_WIDTH - 2, height - 2, gold);

        const char* const title = language::Tr("menu.continue");
        const i32 titleWidth = medFont->get_string_width(title);
        const i32 sign = m_sign ? hint_line::SignWidth(platform::Button::Side) + 4 : 0;
        i32 x = left + (PANEL_WIDTH - titleWidth - sign) / 2;
        i32 y = PANEL_TOP + 8;
        if (m_sign)
            x = hint_line::DrawSign(platform::Button::Side, &canvas, x, y) + 4;
        medFont->DrawBoundedString(title, &canvas, x, y - 4, titleWidth + 4, TITLE,
                                   bright ? font::HEADING_HIGHLIGHT : font::HEADING,
                                   font::VERT_CENTER_JUSTIFIED);
        y += 24;
        if (!m_game.picture.empty()) {
            const i32 pictureX = left + (PANEL_WIDTH - last_game::PICTURE_WIDTH) / 2;
            last_game::DrawPicture(m_game, &canvas, pictureX, y);
            canvas.FrameRect(pictureX - 1, y - 1, last_game::PICTURE_WIDTH + 2,
                             last_game::PICTURE_HEIGHT + 2, static_cast<u16>(RGBto16(132, 99, 49)));
            y += last_game::PICTURE_HEIGHT + 6;
        }
        const i32 titleHeight = LINE * titleLines(m_game);
        smallFont->DrawBoundedString(m_game.title.c_str(), &canvas, left + 4, y, PANEL_WIDTH - 8,
                                     titleHeight, font::WHITE, font::CENTER_JUSTIFIED);
        y += titleHeight + 2;
        if (m_game.month)
            smallFont->DrawBoundedString(
                format_string(language::Tr("menu.continue.date"), m_game.month, m_game.day).c_str(),
                &canvas, left + 4, y, PANEL_WIDTH - 8, LINE, font::WHITE, font::CENTER_JUSTIFIED);
    }

    // The leather was drawn again, or the player took the gamepad.
    bool IsOutdated() const { return m_margin != screenMargin() || m_sign != hint_line::Wanted(); }

    void Redraw() const
    {
        Draw();
        gpWindowManager->UpdateScreen(x, y, width, height);
    }

private:
    static i32 titleLines(const last_game::TLastGame& game)
    {
        return smallFont->LineLength(game.title.c_str(), PANEL_WIDTH - 8) > 1 ? 2 : 1;
    }

    static i32 heightFor(const last_game::TLastGame& game)
    {
        return 32 + (game.picture.empty() ? 0 : last_game::PICTURE_HEIGHT + 6)
            + LINE * titleLines(game) + 2 + (game.month ? LINE : 0) + 6;
    }

    const last_game::TLastGame& m_game;
    // What lies below it.
    mutable Bitmap16Bit m_leather;
    mutable bool m_hasLeather;
    mutable i32 m_margin;
    mutable bool m_sign;
};

TContinuePanel* g_continue;

// The System Options, with More Options in them. True if the player chose there
// to load a game or to quit; dialogReturn has which.
bool openOptions()
{
    VideoPause();
    {
        TSystemOptionsWindow options(true);
        options.DoModal();
    }
    VideoResume();
    return gpWindowManager->dialogReturn == TMainMenu::LOAD_GAME_ID
        || gpWindowManager->dialogReturn == TMainMenu::QUIT_ID;
}

}

// The panel lies on the leather.
void TMainMenu::MarginsChanged()
{
    if (g_continue)
        g_continue->Draw();
}

TMainMenu::TMainMenu()
    : heroWindow(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, 0)
{
    MainMenu = this;

    Widgets.reserve(NWIDGETS);
    Widgets.push_back(new button(
        g_mainMenuButtonRects[0].m_x, g_mainMenuButtonRects[0].m_y,
        g_mainMenuButtonRects[0].m_width, g_mainMenuButtonRects[0].m_height,
        NEW_GAME_ID, "mmenung.def", button::eButtonNormal, button::eButtonSelected,
        false, KEYCODE_N));
    Widgets.push_back(new button(
        g_mainMenuButtonRects[1].m_x, g_mainMenuButtonRects[1].m_y,
        g_mainMenuButtonRects[1].m_width, g_mainMenuButtonRects[1].m_height,
        LOAD_GAME_ID, "mmenulg.def", button::eButtonNormal, button::eButtonSelected,
        false, KEYCODE_L));
    Widgets.push_back(new button(
        g_mainMenuButtonRects[2].m_x, g_mainMenuButtonRects[2].m_y,
        g_mainMenuButtonRects[2].m_width, g_mainMenuButtonRects[2].m_height,
        HIGH_SCORE_ID, "mmenuhs.def", button::eButtonNormal, button::eButtonSelected,
        false, KEYCODE_H));
    Widgets.push_back(new button(
        g_mainMenuButtonRects[3].m_x, g_mainMenuButtonRects[3].m_y,
        g_mainMenuButtonRects[3].m_width, g_mainMenuButtonRects[3].m_height,
        CREDITS_ID, "mmenucr.def", button::eButtonNormal, button::eButtonSelected,
        false, KEYCODE_C));
    Widgets.push_back(new button(
        g_mainMenuButtonRects[4].m_x, g_mainMenuButtonRects[4].m_y,
        g_mainMenuButtonRects[4].m_width, g_mainMenuButtonRects[4].m_height,
        QUIT_ID, "mmenuqt.def", button::eButtonNormal, button::eButtonSelected,
        false, KEYCODE_ESCAPE));
    m_lastGame = last_game::Read();
    g_continue = m_lastGame.file.empty() ? NULL : new TContinuePanel(m_lastGame);
    if (g_continue)
        Widgets.push_back(g_continue);

    for (std::vector<widget*>::iterator it = Widgets.begin(); it != Widgets.end(); ++it) {
        if (*it)
            AddWidget(*it, APPEND_PRIORITY);
        else
            MemError();
    }
}

TMainMenu::~TMainMenu()
{
    MainMenu = NULL;
    if (g_continue)
        side_panel::Clear();
    g_continue = NULL;
    for (std::vector<widget*>::iterator it = Widgets.begin(); it != Widgets.end(); ++it) {
        delete *it;
    }
}

void TMainMenu::DoModal()
{
    gpSoundManager->StartMP3("MainMenu");
    gpWindowManager->DoDialog(this, MainMenuHandler);
}

static i32 MainMenuHandler(message& msg)
{
    static i32 lastIMHoverID = NO_WIDGET_ID;
    bool done = false;
    bool updatePlease = false;
    static bool check_disk_space = true;

    if (check_disk_space) {
        if (get_available_disk_space() < 5 * 1024 * 1024) {
            NormalDialog((*GameText)[GENERAL_TEXT_MAIN_MENU_LOW_DISK],
                         NORMAL_DIALOG_DEFAULT);
            gpWindowManager->dialogReturn = TMainMenu::QUIT_ID;
            done = true;
        }
        check_disk_space = false;
    }

    PollSound();
    if (gpWindowManager->isWaitingForFadeIn)
        gpWindowManager->FadeScreen(FADE_FROM_BLACK, DEFAULT_FADE_SPEED, false);

    if (msg.qualifier & MESSAGE_MODIFIER_RIGHT) {
        if (msg.codeX == widget::WIDGET_SELECT ||
            msg.codeX == widget::WIDGET_RIGHT_SELECT) {
            i32 helpID;
            switch (msg.codeY) {
            case TMainMenu::NEW_GAME_ID:  helpID = 0; break;
            case TMainMenu::LOAD_GAME_ID: helpID = 1; break;
            case TMainMenu::HIGH_SCORE_ID: helpID = 2; break;
            case TMainMenu::CREDITS_ID: helpID = 3; break;
            case TMainMenu::QUIT_ID: helpID = 4; break;
            case TMainMenu::CONTINUE_ID:
                NormalDialog(language::Tr("menu.continue.help"), NORMAL_DIALOG_POPUP);
                // fall through
            default: helpID = -1; break;
            }
            if (helpID >= 0)
                NormalDialog(gMainMenuHelp[helpID].RightClick, NORMAL_DIALOG_POPUP);
        }
    } else if (msg.id == MESSAGE_WIDGET) {
        if ((msg.codeY < TMainMenu::NEW_GAME_ID || msg.codeY > TMainMenu::QUIT_ID)
            && msg.codeY != TMainMenu::CONTINUE_ID)
            return 0;

        switch (msg.codeX) {
        case widget::WIDGET_DESELECT:
            if (msg.codeY == TMainMenu::QUIT_ID) {
                VideoPause();
                NormalDialog((*GameText)[GENERAL_TEXT_QUIT_PROMPT], NORMAL_DIALOG_YESNO);
                VideoResume();
                if (gpWindowManager->dialogReturn != DIALOG_RETURN_ACCEPT) {
                    done = false;
                    break;
                }
            }
            gpWindowManager->dialogReturn = msg.codeY;
            done = true;
            break;
        }
    } else if (msg.id == MESSAGE_KEY_DOWN && msg.codeX == KEYCODE_O) {
        done = openOptions();
        // It may have changed the language.
        updatePlease = true;
        if (g_continue)
            g_continue->Redraw();
    } else if (msg.id == MESSAGE_MOUSE_MOVE) {
        i32 hoverID = MainMenu->findWidget(msg.mouseX, msg.mouseY);
        const i32& hoverRef = hoverID;
        if (hoverRef != lastIMHoverID) {
            updatePlease = true;
            lastIMHoverID = hoverID;
            for (i32 id = TMainMenu::NEW_GAME_ID;
                 id <= TMainMenu::QUIT_ID; ++id) {
                widget* w = MainMenu->GetWidget(id);
                if (w)
                    w->send_message(widget::WIDGET_CLEAR_STATUS,
                                    widget::WIDGET_HIGHLIGHTED);
            }
            if (g_continue)
                g_continue->send_message(widget::WIDGET_CLEAR_STATUS, widget::WIDGET_HIGHLIGHTED);
            if (hoverID != NO_WIDGET_ID) {
                MainMenu->GetWidget(hoverID)->send_message(
                    widget::WIDGET_SET_STATUS, widget::WIDGET_HIGHLIGHTED);
            }
            if (g_continue)
                g_continue->Redraw();
        }
    }

    if (g_continue && g_continue->IsOutdated())
        g_continue->Redraw();
    if (VideoNeedsUpdate() || updatePlease) {
        MainMenu->DrawWindow(false, TMainMenu::NEW_GAME_ID,
                               TMainMenu::QUIT_ID);
        // The buttons of a language can be larger than the English ones.
        MainMenu->ShowWidgets(TMainMenu::NEW_GAME_ID, TMainMenu::QUIT_ID);
        VideoDrawRects();
    }

    if (done) {
        msg.id = MESSAGE_WIDGET;
        msg.codeY = widget::WIDGET_END_DIALOG;
        msg.codeX = widget::WIDGET_END_DIALOG;
        return MESSAGE_DISPATCH_FORWARD;
    }
    return MESSAGE_DISPATCH_CONSUME;
}
