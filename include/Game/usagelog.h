#ifndef HOMM3_USAGELOG_H
#define HOMM3_USAGELOG_H

#include "Platform/Input.h"

class heroWindow;
struct GameSettings;

// A log of what the player does, to see which windows take the most time and
// presses. It is a file in the player's folder, usage.log, and goes nowhere
// else. It is off unless usage_log is true in settings.toml (docs/porting.md), and
// tools/usage_report.py sums it up.
//
// The lines wait in memory for a moment when a write to a slow card is not felt:
//
//     lines --> memory --> usage.log
//                       ^
//                       after a save, as the player's turn ends, as the main
//                       menu opens, when the window loses the focus, at the end
//
// The Switch does not say that HOME was pressed, so what a game that is closed
// from there loses is the turn.
//
// Each line is the game's clock in milliseconds, a name and its arguments:
//
//     0 start 1766400000         the program started, seconds since 1970
//     5200 device pad            what the player uses now: pad or mouse
//     5210 day 1 2 3             month, week and day
//     5300 open 13TSwapWindow    a window by its class, as the compiler has it
//     5900 click 13TSwapWindow 27 shift     on its widget 27, -1 for none
//     6100 right 13TSwapWindow 27           the right button
//     6300 key 13TSwapWindow 32  a key by its scan code, once while it is held
//     6400 type 13TSwapWindow    a key in a text field, which is not named
//     6500 step 13TSwapWindow    the focus goes on, by the cross or an arrow
//     7000 split 20 0 1          20 and 0 creatures before, 1 in the second after
//     8000 merge 19 1            two stacks became one
//     9000 close 13TSwapWindow
namespace usage_log {

// Begins the log if the setting wants it. Only the first call counts.
void Start(const GameSettings& settings);

void Input(const platform::InputEvent& event);
void FocusStep();
void Opened(const heroWindow* window);
void Closed(const heroWindow* window);
void Split(i32 source, i32 destination, i32 destinationAfter);
void Merge(i32 destination, i32 source);

// Writes what waits, if there is a log.
void Flush();

}

#endif
