#ifndef HOMM3_OPTIONWINDOW_H
#define HOMM3_OPTIONWINDOW_H

#include "Platform/Utf8.h"
#include "advmgr_popup.h"
#include "fixed_ints.h"

// A window of settings that the original has no picture of, in the look of its
// System Options (optionparts.h). A change shows at once, and is saved when the
// window closes.
//
//     +---------------- title -----------------+
//     | [------------- section --------------] |
//     | [ group  ]              [ group  ]     |
//     | [ OFF|1|2|3 ]           [ OFF|1|2|3 ]  |
//     +----------------------------------------+  lineTop
//     | first button         DEFAULT    RETURN |
//     +----------------------------------------+
class TOptionWindow : public CAdvPopup {
public:
    virtual ~TOptionWindow();
    using CAdvPopup::DoModal;
    // Shows the window and saves what the player changed.
    void DoModal();
    virtual i32 WindowHandler(message& msg);

protected:
    enum {
        WIDTH = 481,
        // Two columns.
        LEFT = 24,
        RIGHT = 259,
        COLUMN_WIDTH = 198,
        // From one group, or one row of check boxes, to the next.
        GROUP_STEP = 63,
        CHECK_STEP = 29,
        // Below the line with the buttons.
        FOOT_HEIGHT = 86
    };
    enum { DEFAULT_ID = 361 };

    explicit TOptionWindow(i32 height);
    // The frame, the title and the line above the buttons.
    void addBackground(utf8::View title);
    void addUprightLine(i32 top);
    // A dark box with a heading in it.
    void addSection(i32 x, i32 y, i32 width, utf8::View heading);
    // A heading over choices in a row, whose ids follow each other. Without
    // texts they are the arrows of the scroll speed. Texts of unlike length may
    // have widths of their own, 190 with the gaps of 2.
    void addGroup(i32 x, i32 y, utf8::View heading, i32 firstID, const utf8::View* texts,
                  i32 count = 3, const i32* widths = NULL);
    // A check box with its text; showCheck ticks it.
    void addCheck(i32 x, i32 y, i32 id, utf8::View text);
    void showCheck(i32 id, bool on);
    // Default and Return. The first button's place is at the left of the line.
    void addButtons(i32 firstID, utf8::View firstText, i32 firstKey);
    // Puts all widgets into the window, at the end of a constructor.
    void addAll();
    // Lights one choice of a row, or none for -1.
    void showRow(i32 firstID, i32 count, i32 chosen);

    virtual void showAll() = 0;
    // False for a widget that sets nothing.
    virtual bool choose(i32 id) = 0;
    virtual utf8::View helpOf(i32 id) const = 0;
    // A widget that makes no sound of its own when it is pressed.
    virtual bool isSilent(i32) const { return false; }

private:
    i32 lineTop() const;

    bool m_changed;
};

#endif
