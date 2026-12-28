#ifndef HOMM3_PLATFORM_SCREENKEYBOARD_H
#define HOMM3_PLATFORM_SCREENKEYBOARD_H

#include <string>

#include "fixed_ints.h"

// A console has no keyboard on the desk but one on its screen, in which the
// player edits a whole text at once. It opens when a text field is clicked,
// and when the field that has the focus gets a key that types
// kEditWholeText, a character of the private use area (Gamepad.h has more). A
// Tab that types it opens the chat line and the keyboard for it.
namespace platform {

const u32 kEditWholeText = 0xe000;

// Gives the player text to edit, in Unicode and at most longest characters.
// True when the player accepts it, changed or not, and false when they cancel.
// Null where there is no such keyboard. The host sets it.
inline bool (*editText)(std::u32string& text, i32 longest) = nullptr;

}

#endif
