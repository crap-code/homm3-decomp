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
const i32 PANEL_GAP = 6;

// Continue and the games before it, on the leather beside the menu:
//
//     +----------------+
//     |  (Y) Continue  |   gold
//     |  +----------+  |
//     |  | picture  |  |
//     |  +----------+  |
//     |   Arrogance    |
//     |  Month 1, Day 2|
//     +----------------+
//     +----------------+
//     |  +----------+  |   the earlier ones: a darker frame, no heading
//     |  | picture  |  |
//     |  +----------+  |
//     |   Arrogance    |
//     |  Month 1, Day 1|
//     +----------------+
//     |   porttest     |   one without a picture: its file's name
//     +----------------+
//
// Where the leather is too narrow only the key of Continue works.
class TGamePanel : public button {
public:
    TGamePanel(const last_game::TLastGame& game, i32 id, i32 top)
        : button(SCREEN_WIDTH + PANEL_LEFT, top, PANEL_WIDTH,
                 HeightFor(game, id == TMainMenu::CONTINUE_ID), id, "gspbutt.def", 0, 1, false,
                 id == TMainMenu::CONTINUE_ID ? KEYCODE_G : 0),
          m_game(game), m_isContinue(id == TMainMenu::CONTINUE_ID),
          m_leather(PANEL_WIDTH, height), m_hasLeather(false), m_margin(-1), m_sign(0)
    {
        LieDown();
    }

    // An earlier game without a place takes no focus.
    void LieDown()
    {
        if (!m_isContinue)
            send_message(side_panel::Fits(PANEL_WIDTH) ? widget::WIDGET_SET_STATUS
                                                       : widget::WIDGET_CLEAR_STATUS,
                         widget::WIDGET_ACTIVE);
    }

    static i32 HeightFor(const last_game::TLastGame& game, bool isContinue)
    {
        return (isContinue ? 32 : 6)
            + (game.picture.empty() ? 0 : last_game::PICTURE_HEIGHT + 6)
            + LINE * titleLines(game) + 2 + (game.month ? LINE : 0) + (isContinue ? 6 : 4);
    }

    virtual void Draw() const
    {
        m_margin = screenMargin();
        m_sign = signNow();
        if (!side_panel::Fits(PANEL_WIDTH))
            return;
        side_panel::Painting painting(PANEL_LEFT, this->y, PANEL_WIDTH, height);
        Bitmap16Bit& canvas = painting.Canvas();
        const i32 left = painting.X();
        if (!m_hasLeather)
            m_leather.Grab(&canvas, left, this->y);
        m_hasLeather = true;
        m_leather.Draw(0, 0, PANEL_WIDTH, height, &canvas, left, this->y, false);
        canvas.Darken(left, this->y, PANEL_WIDTH, height);
        const bool bright = (status & (WIDGET_HIGHLIGHTED | WIDGET_SELECTED)) != 0;
        const u16 gold = static_cast<u16>(bright ? RGBto16(255, 248, 200)
                                          : m_isContinue ? RGBto16(231, 206, 115)
                                                         : RGBto16(132, 99, 49));
        canvas.FrameRect(left, this->y, PANEL_WIDTH, height, static_cast<u16>(RGBto16(33, 20, 8)));
        canvas.FrameRect(left + 1, this->y + 1, PANEL_WIDTH - 2, height - 2, gold);

        i32 y = this->y + 6;
        if (m_isContinue) {
            drawHeading(canvas, left, this->y + 8, bright);
            y = this->y + 32;
        }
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
    bool IsOutdated() const
    {
        return m_margin != screenMargin() || m_sign != signNow();
    }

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

    // 0 for none, and another number for each look.
    u32 signNow() const
    {
        return m_isContinue && hint_line::Wanted()
            ? hint_line::SignLook(platform::Button::Side, hint_line::TAPPED) + 1
            : 0;
    }

    void drawHeading(Bitmap16Bit& canvas, i32 left, i32 y, bool bright) const
    {
        const char* const title = language::Tr("menu.continue");
        const i32 titleWidth = medFont->get_string_width(title);
        const i32 sign = m_sign ? hint_line::SignWidth(platform::Button::Side) + 4 : 0;
        i32 x = left + (PANEL_WIDTH - titleWidth - sign) / 2;
        if (m_sign)
            x = hint_line::DrawSign(platform::Button::Side, &canvas, x, y) + 4;
        medFont->DrawBoundedString(title, &canvas, x, y - 4, titleWidth + 4, TITLE,
                                   bright ? font::HEADING_HIGHLIGHT : font::HEADING,
                                   font::VERT_CENTER_JUSTIFIED);
    }

    const last_game::TLastGame& m_game;
    const bool m_isContinue;
    // What lies below it.
    mutable Bitmap16Bit m_leather;
    mutable bool m_hasLeather;
    mutable i32 m_margin;
    mutable u32 m_sign;
};

// The first is Continue.
std::vector<TGamePanel*> g_panels;

void redrawPanels()
{
    for (const TGamePanel* panel : g_panels)
        panel->Redraw();
}

bool isGame(i32 id)
{
    return id >= TMainMenu::CONTINUE_ID
        && id < TMainMenu::CONTINUE_ID + static_cast<i32>(g_panels.size());
}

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

// The panels lie on the leather.
void TMainMenu::MarginsChanged()
{
    for (TGamePanel* panel : g_panels) {
        panel->LieDown();
        panel->Draw();
    }
}

std::string TMainMenu::ChosenGame() const
{
    return m_chosenGame < m_lastGames.size() ? m_lastGames[m_chosenGame].file : std::string();
}

TMainMenu::TMainMenu()
    : heroWindow(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, 0), m_chosenGame(0)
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
    m_lastGames = last_game::Read(LAST_GAMES);
    i32 top = PANEL_TOP;
    for (size_t i = 0; i < m_lastGames.size(); ++i) {
        const i32 bottom = top + TGamePanel::HeightFor(m_lastGames[i], i == 0);
        // Long names take two lines each.
        if (bottom > SCREEN_HEIGHT - PANEL_GAP)
            break;
        g_panels.push_back(new TGamePanel(m_lastGames[i], CONTINUE_ID + static_cast<i32>(i), top));
        Widgets.push_back(g_panels.back());
        top = bottom + PANEL_GAP;
    }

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
    if (!g_panels.empty())
        side_panel::Clear();
    g_panels.clear();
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
            if (msg.codeY != TMainMenu::CONTINUE_ID && isGame(msg.codeY))
                NormalDialog(language::Tr("menu.earlier.help"), NORMAL_DIALOG_POPUP);
            if (helpID >= 0)
                NormalDialog(gMainMenuHelp[helpID].RightClick, NORMAL_DIALOG_POPUP);
        }
    } else if (msg.id == MESSAGE_WIDGET) {
        if ((msg.codeY < TMainMenu::NEW_GAME_ID || msg.codeY > TMainMenu::QUIT_ID)
            && !isGame(msg.codeY))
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
            if (isGame(msg.codeY)) {
                MainMenu->m_chosenGame = msg.codeY - TMainMenu::CONTINUE_ID;
                msg.codeY = TMainMenu::CONTINUE_ID;
            }
            gpWindowManager->dialogReturn = msg.codeY;
            done = true;
            break;
        }
    } else if (msg.id == MESSAGE_KEY_DOWN && msg.codeX == KEYCODE_O) {
        done = openOptions();
        // It may have changed the language.
        updatePlease = true;
        redrawPanels();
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
            for (TGamePanel* panel : g_panels)
                panel->send_message(widget::WIDGET_CLEAR_STATUS, widget::WIDGET_HIGHLIGHTED);
            if (hoverID != NO_WIDGET_ID) {
                MainMenu->GetWidget(hoverID)->send_message(
                    widget::WIDGET_SET_STATUS, widget::WIDGET_HIGHLIGHTED);
            }
            redrawPanels();
        }
    }

    for (const TGamePanel* panel : g_panels) {
        if (panel->IsOutdated())
            panel->Redraw();
    }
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
