// A touch screen as the mouse and keyboard the game was written for. C++17,
// platform only.
//
//     tap                  a left click there
//     rest for 0.4 s       holds the right button: the description
//     move                 pulls along the map, a list or a text, which runs on
//                          when the finger lifts in motion. In the spell book it
//                          turns one page, or up and down changes the school.
//                          Elsewhere it holds the left button
//     two fingers          closing in, the world view opens and shows more; and
//                          spreading, less, until they lead back to the map
//
// What a gesture means depends on what lies under it (Platform/Touch.h). The
// touchpad of a gamepad, where the player sees no place under the finger, is in
// Controls.h.
#ifndef HOMM3_PLATFORM_TOUCH_INPUT_H
#define HOMM3_PLATFORM_TOUCH_INPUT_H

#include "Controls.h"

#include <cstdint>

namespace platform::touch {

using controls::Give;
using controls::Point;
using Finger = std::uint64_t;

// Places count as those of the pointer (Input.h), and times in nanoseconds of a
// clock that never goes back.
void down(Finger finger, Point at, std::uint64_t time, const Give& give);
void move(Finger finger, Point at, std::uint64_t time, const Give& give);
void up(Finger finger, std::uint64_t time, const Give& give);
// The system took the finger away, and it does not click.
void cancel(Finger finger, const Give& give);

// The system had a window of its own over the game. A finger that is still down
// from there does nothing.
void comeBackFromKeyboard();

// To be called often, for what only takes time.
void poll(std::uint64_t time, const Give& give);

}

#endif
