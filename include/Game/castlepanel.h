#ifndef HOMM3_CASTLEPANEL_H
#define HOMM3_CASTLEPANEL_H

#include "Platform/Utf8.h"
#include <string>
#include <vector>

#include "fixed_ints.h"
#include "recruitorder.h"

class TCastleWindow;
class widget;
struct message;

// Recruiting from all dwellings at once, in the castle window:
//
//     +-----------+                                    +-----+-----+
//     |  picture  |   | hints or text  | Recruit: 88 o | hand| off |
//     | <-  3  -> |   +----------------+---------------+     |     |
//     +-----------+   | resources                 | day|     |     |
//      a dwelling     +--------------------------------+-----+-----+
//
// The window opens with a choice (TRecruitOrder::Suggest), and the hand with the
// coins buys it. A click elsewhere on a creature still opens the original's
// window for it. The resource line closes its gaps to make room for the second
// button (TResourceDisplay).
//
// The keys, which a gamepad gives too (src/Platform/Controls.h):
//
//     Page Up, Page Down   fewer, more of the creature that is pointed at; held,
//                          on and on and faster
//     A                    all of it, or none
//     R, Return            buys
//     H                    only says how to buy
class TCastlePanel {
public:
    enum {
        FIRST_ARROW_ID = 0x90,
        LAST_ARROW_ID = FIRST_ARROW_ID + 2 * TRecruitOrder::ROW_COUNT - 1,
        BUY_ID,
        // How much of the line under the creatures is left for hints and text.
        LINE_WIDTH = 431
    };

    // Whether the player can recruit here and wants it this way.
    static bool IsWanted();

    explicit TCastlePanel(TCastleWindow& window);
    // After the widgets of the window, over which these lie.
    void AddWidgets(std::vector<widget*>& widgets);

    // True when the message is done with.
    bool Handle(message& msg);
    // After a purchase in the original's window.
    void Refresh();

    const TRecruitOrder& Order() const { return m_order; }

private:
    void hold(i32 row, i32 step);
    void goOn();
    void buy();
    void show();
    bool hover();
    // For some seconds.
    void note(const utf8::Text& text);
    utf8::Text textOf(i32 row) const;
    utf8::Text textOf(const std::vector<TRecruitOrder::TBought>& bought) const;
    i32 rowAt(i32 x, i32 y) const;

    TCastleWindow& m_window;
    TRecruitOrder m_order;
    // What the mouse or the focus is on.
    i32 m_row;
    bool m_isOnHand;
    // The arrow or the key that is held down. m_step is 0 for none.
    i32 m_heldRow;
    i32 m_step;
    u32 m_heldSince;
    i32 m_stepsDone;
    bool m_notes;
    u32 m_noteSince;
};

#endif
