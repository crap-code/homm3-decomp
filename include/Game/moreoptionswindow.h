#ifndef HOMM3_MOREOPTIONSWINDOW_H
#define HOMM3_MOREOPTIONSWINDOW_H

#include "Platform/Utf8.h"
#include "additions.h"
#include "fixed_ints.h"
#include "optionwindow.h"

class TOptionButton;

// What this port adds to the original (additions.h) outside of a battle, and
// two settings of the original that it shows nowhere: the opening movies and
// the autosave. Those of a battle are in Combat Options.
//
//     +------------- More Options -------------+
//     |                Picture                 |
//     | [v] Wide Screen     [v] Opening Movies |
//     | [v] Soft Shadows    [v] Recr. in Castle|
//     | [v] Quest Log Pict. [v] Exchange Btns. |
//     |               Atmosphere               |
//     |  OFF  SUBTLE  NORMAL  VIVID  CUSTOM    |
//     |  Adventure Map    |    Controller      |
//     | Smooth Movement   | Pointer Speed      |
//     | Autosave          | Rumble             |
//     |                   | Button Hints       |
//     +----------------------------------------+
//     | ORIGINAL GAME        DEFAULT    RETURN |
//     +----------------------------------------+
//
// System Options opens it. A change shows at once, the
// width of the screen too. Custom opens a window of its own (atmospherewindow.h).
class TMoreOptionsWindow : public TOptionWindow {
public:
    TMoreOptionsWindow();
    virtual bool LetsScreenFit() const { return true; }

    enum EWidgetIDs {
        // The check boxes, in the order of g_checks.
        CHECK_FIRST_ID = 300,
        ATMOSPHERE_FIRST_ID = 310,
        // A row for each of these.
        MAP_FIRST_ID = 320,
        AUTOSAVE_FIRST_ID = 330,
        RUMBLE_FIRST_ID = 340,
        POINTER_SPEED_FIRST_ID = 350,
        ORIGINAL_ID = 360,
        // 361 is DEFAULT_ID.
        HINTS_FIRST_ID = 370
    };

protected:
    virtual void showAll();
    virtual bool choose(i32 id);
    virtual utf8::View helpOf(i32 id) const;
    virtual bool isSilent(i32 id) const;

private:
    TOptionButton* m_custom;
};

#endif
