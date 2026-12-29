#ifndef HOMM3_MOREOPTIONSWINDOW_H
#define HOMM3_MOREOPTIONSWINDOW_H

#include "additions.h"
#include "advmgr_popup.h"
#include "fixed_ints.h"

// What this port adds to the original (additions.h) outside of a battle, and
// two settings of the original that it shows nowhere: the opening movies and
// the autosave. Those of a battle are in Combat Options.
//
//     +------------- More Options -------------+
//     |                Picture                 |
//     | [v] Wide Screen     [v] Opening Movies |
//     | [v] Soft Shadows    [v] Button Hints   |
//     |  Adventure Map    |    Controller      |
//     | Smooth Movement   | Pointer Speed      |
//     | Autosave          | Rumble             |
//     +----------------------------------------+
//     | ORIGINAL GAME        DEFAULT    RETURN |
//     +----------------------------------------+
//
// System Options opens it, and the main menu. A change shows at once, the
// width of the screen too.
class TMoreOptionsWindow : public CAdvPopup {
public:
    TMoreOptionsWindow();
    virtual ~TMoreOptionsWindow();
    using CAdvPopup::DoModal;
    // Shows the window and saves what the player changed.
    void DoModal();
    virtual i32 WindowHandler(message& msg);
    virtual bool LetsScreenFit() const { return true; }

    enum EWidgetIDs {
        // The check boxes, in the order of g_checks.
        CHECK_FIRST_ID = 300,
        // Three in a row for each of these.
        MAP_FIRST_ID = 320,
        AUTOSAVE_FIRST_ID = 330,
        RUMBLE_FIRST_ID = 340,
        POINTER_SPEED_FIRST_ID = 350,
        ORIGINAL_ID = 360,
        DEFAULT_ID = 361
    };

private:
    void addBackground();
    void addSection(i32 x, i32 y, i32 width, const char* heading);
    void addGroup(i32 x, i32 y, const char* heading, i32 firstID,
                  const char* const* texts);
    void showAll();
    void showRow(i32 firstID, i32 chosen);
    // False for a widget that sets nothing.
    bool choose(i32 id);
    const char* helpOf(i32 id) const;

    bool m_changed;
};

#endif
