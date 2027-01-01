#ifndef HOMM3_MAINMENU_H
#define HOMM3_MAINMENU_H

#include "fixed_ints.h"
#include "lastgame.h"
#include "window.h"

#include <vector>

struct message;

// The front end clears the pending command after taking it from gGameCommand.
#define NO_GAME_COMMAND (-1)

struct TMainMenuButtonRect {
    i16 m_x;
    i16 m_y;
    i16 m_width;
    i16 m_height;
};

class TMainMenu : public heroWindow {
public:
    enum EGameCommandIDs {
        NEW_GAME_ID = 101,
        LOAD_GAME_ID,
        HIGH_SCORE_ID,
        CREDITS_ID,
        QUIT_ID,
        SAVE_GAME_ID,
        RESTART_ID,
        MAIN_MENU_ID,
        // Goes on with the game that was saved last (lastgame.h).
        CONTINUE_ID,
        // The ones before it, below. The menu answers with CONTINUE_ID for them too.
        EARLIER_FIRST_ID
    };
    // With Continue.
    enum { LAST_GAMES = 4 };

    virtual void MarginsChanged();

    enum EOtherWidgetIDs {
        BACKGROUND_ID = 200,
        TITLE_ID,
        VERSION_ID,
        ROLLOVER_ID
    };

    enum { NWIDGETS = 13 };

    TMainMenu();
    virtual ~TMainMenu();
    using heroWindow::DoModal;
    void DoModal();

    // Which game Continue opens, for the window that comes after the menu.
    std::string ChosenGame() const;

    friend i32 MainMenuHandler(message& msg);

private:
    // The menu keeps this slot in its layout and highlights buttons directly.
    [[maybe_unused]] widget* RolloverWidget;
    std::vector<last_game::TLastGame> m_lastGames;
    size_t m_chosenGame;
};

#endif
