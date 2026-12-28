#ifndef HOMM3_MAPSCROLL_H
#define HOMM3_MAPSCROLL_H

#include "additions.h"
#include "fixed_ints.h"

class heroWindow;
struct tilePoint;

// How the adventure map and the world view scroll. As in Complete they jump by
// squares. With smooth movement they go by the pixel at the same
// pace, and come to rest on a whole square.
inline bool ScrollsByPixel() { return gAdditions.smoothMap != 0; }
// With free scrolling too, they stay where they stop, also between two
// squares.
inline bool StaysBetweenSquares() { return ScrollsByPixel() && gAdditions.freeScroll; }

// A step of a hand that scrolls the maps, in pixels.
i32 MapScrollStep(i32 square);
// So many of these steps to the east and south. False where the maps have to
// wait for the display first, or window is neither of them.
bool ScrollMapWindow(heroWindow& window, i32 columns, i32 rows);

// The adventure map's own ways to scroll, by the pixel. A step is so many
// squares in its direction.
//
// The pointer is at the map's edge; to be told again in every loop. False
// when the map ends in that direction.
bool ScrollMapAtEdge(const tilePoint& direction, i32 squares);
// A key was pressed or repeats: one step more.
void ScrollMapByKey(const tilePoint& direction, i32 squares);

// Moves the map that is shown on. For every loop that takes messages. While
// held is true a hand scrolls, and the map neither moves by itself nor
// settles on a square.
void MoveMapsOn(heroWindow* top, bool held);

#endif
