#ifndef HOMM3_SIDEPANEL_H
#define HOMM3_SIDEPANEL_H

#include "bitmap16.h"
#include "fixed_ints.h"

// What stands in the leather to the right of a window that fills the game's
// screen (heroWindowManager::FrameMargins):
//
//     leather | main menu | Continue        leather | battle | who acts next
//             0          800                        0       800
//
// Nothing of it is there on a display too narrow for it.
namespace side_panel {

// The gold edge of the picture stands in the leather's first pixels.
const i32 EDGE = 4;

// A panel so wide finds its place now.
bool Fits(i32 width);

// Draws on the leather and shows it. The canvas is the whole surface: x counts
// from the left end of the display.
class Painting {
public:
    // The place, counted from the right edge of the picture.
    Painting(i32 left, i32 top, i32 width, i32 height);
    Bitmap16Bit& Canvas() { return m_canvas; }
    i32 X() const;
    void Show() const;

private:
    Bitmap16Bit m_canvas;
    i32 m_left;
    i32 m_top;
    i32 m_width;
    i32 m_height;
};

// Puts the leather back, and shows it.
void Clear();

// Which stacks act next in the battle, the one that acts now first. Draws only
// what changed.
void ShowTurnOrder();
// The pointer has come to another stack, or left one: marks it in the order as
// it was shown last. An action can be under way, which the order waits for.
void MarkPointedAt();
// The battle is over.
void ForgetTurnOrder();

}

#endif
