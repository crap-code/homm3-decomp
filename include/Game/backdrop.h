#ifndef HOMM3_BACKDROP_H
#define HOMM3_BACKDROP_H

#include <vector>

#include "fixed_ints.h"
#include "platform.h"

// The dark and blurred screen behind a large window, while the player has
// soft shadows on. The game's buffer never has it: the pixels are put
// there for a copy to the display and taken away again. So the game may draw
// below an open window, and nothing is to be restored when it closes.
//
//     buffer   map | window | map
//     display  dim | window | dim
//
// The window is the topmost large one. It and all that stands on it stay as
// they are, and what lies below, windows too, goes dim once.
//
// The first large window brings the backdrop in and the last takes it away,
// each over a moment. The windows themselves come and go at once, and the
// game does not wait: it draws a step whenever it has no input to handle.

// The backdrop comes or goes, over a moment or at once.
void SetBackdrop(bool shown, bool fade);
// Ends a fade at once, before the whole screen fades.
void FinishBackdrop();
// Whether the display has any of it.
bool BackdropShown();
// How much of it the display has, 0 to 1.
//
//     map --> its light --> backdrop --> window
//
// The picture is dimmed and blurred before the light goes over it. For the
// colors of the evening that is the same. A fire or a spark would be sharp over
// the blurred picture, as if it hung before the backdrop: those go out as it
// comes.
float BackdropLevel();
// What it leaves of the light, 1 without it.
float BackdropLight();
// The windows or the screen changed while it comes or goes.
void RenewBackdropPicture();
// The game waits for input: show the next step, if it is time.
void StepBackdrop();

// The pixels beside a changed area that change with it.
void WidenForBackdrop(RECT* area);

// Has the backdrop in an area of the buffer for as long as it lives.
class BackdropInBuffer {
public:
    explicit BackdropInBuffer(const RECT& area);
    ~BackdropInBuffer();

private:
    void drawWhole();
    void drawStep();
    BackdropInBuffer(const BackdropInBuffer&);
    BackdropInBuffer& operator=(const BackdropInBuffer&);

    RECT m_area;
    std::vector<u16> m_saved;
};

#endif
