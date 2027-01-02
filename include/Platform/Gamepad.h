#ifndef HOMM3_PLATFORM_GAMEPAD_H
#define HOMM3_PLATFORM_GAMEPAD_H

#include <cstdint>

#include "fixed_ints.h"
#include "Platform/Utf8.h"
#include "PlatformTypes.h"

// What a gamepad needs to know of the game. The host reads the gamepad and
// makes a mouse, keys and the focus of it (src/Platform/Controls.h);
// the game tells what is on the screen (src/Game/gamepad.cpp):
//
//     host                             game
//     which screen? ---- screenShown -->  the map, a battle, a town ...
//     the left stick --- pointerSpot -->  a thing to brake at
//     the cross -------- focusOffered ->  a window with a focus (Focus.h)
//                        stepOnField -->  or the next hex of a battle
//     the right stick -- scrollStep --->  what scrolls there
//                        scroll ------->  scrolls it
//
// The game sets the functions when its windows can be asked, and takes them
// back before they go. Coordinates count as those of the pointer (Input.h).
namespace platform {

// A gamepad, and what the player used last. The host sets it.
//
//     None --connected--> Rests --button or stick--> Leads
//      ^                    ^                          |
//      |                    +-----mouse or keyboard----+
//      +--gone------------- either
//
// While there is one, the windows that only Return closes take Escape too.
enum class Gamepad { None, Rests, Leads };
inline Gamepad gamepad = Gamepad::None;

// Characters of the private use area that a gamepad's keys type (Input.h),
// for what a keyboard has no key for.
//
// Delete is meant for the chosen saved game, not for the text of a field.
const u32 kDeleteFile = 0xe001;
// Escape only closes and cancels. It never asks to leave the game.
const u32 kBackButton = 0xe002;
// The key is meant for the window, not for the thing that has the focus.
const u32 kForWindow = 0xe003;

// The player's choice in the game's options. How strongly the gamepad shakes:
// 0 not at all, 1 lightly, 2 fully. How fast the left stick moves the pointer:
// 0 slowly, 1 as usual, 2 fast.
inline i32 rumbleStrength = 1;
inline i32 pointerPace = 1;

// Shakes the gamepads that the player holds: how strongly, 0 to 1, and for how
// many milliseconds. The host sets it where it knows gamepads.
inline void (*shake)(float strength, i32 milliseconds) = nullptr;

// The buttons by their place, and what is printed on them. The host tells whose
// gamepad was used last.
enum class Button { Use, Back, Side, Top, L, R, ZL, ZR, Start, Select, Up, Left, Right, Down };
enum class PadMaker { Nintendo, Xbox, PlayStation4, PlayStation5 };
inline PadMaker padMaker = PadMaker::Nintendo;
inline utf8::View buttonName(Button button)
{
    static constexpr utf8::View s_names[4][14] = {
        { "A", "B", "Y", "X", "L", "R", "ZL", "ZR", "+", "-",
          "Up", "Left", "Right", "Down" },
        { "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "Menu", "View",
          "Up", "Left", "Right", "Down" },
        { "Cross", "Circle", "Square", "Triangle", "L1", "R1", "L2", "R2", "Options", "Share",
          "Up", "Left", "Right", "Down" },
        { "Cross", "Circle", "Square", "Triangle", "L1", "R1", "L2", "R2", "Options", "Create",
          "Up", "Left", "Right", "Down" },
    };
    return s_names[static_cast<i32>(padMaker)][static_cast<i32>(button)];
}

// A button that does another thing once it was held for a while, as long as it is
// down and that thing has not come. The host sets it, and a replay has none.
struct HeldButton {
    bool isDown = false;
    Button button = Button::Use;
    float seconds = 0;  // so far
    float needed = 1;
};
inline HeldButton heldButton;

struct PointerSpot {
    // Names the small thing that a click would act on: a button, a slot, an
    // enemy. 0 for none. The same thing keeps its number.
    std::uintptr_t target = 0;
    // A click here would do nothing new: a message box waits for its answer, or
    // the thing is chosen already. The button for a click then gives the
    // answer's key.
    bool confirms = false;
    const char* answer = "Return";
};
inline PointerSpot (PLATFORM_CALL* pointerSpot)(i32 x, i32 y) = nullptr;

// The game's screens where a gamepad's buttons have a meaning of their own.
// While a text field has the keys, it is Other; but the lists of saved games
// are Saves with the field for a name, too.
enum class Screen {
    Other, Menu, Map, WorldView, Battle, Town, Spellbook, Overview, Options, Hero, Exchange, Castle, Saves,
    // Any window with a button to buy.
    Purchase
};
inline Screen (PLATFORM_CALL* screenShown)() = nullptr;

// What the player has chosen on the adventure map.
enum class Selected { None, Hero, Town };
inline Selected (PLATFORM_CALL* selected)() = nullptr;
// The chosen hero sleeps, so that the game takes the key that wakes it.
inline bool (PLATFORM_CALL* heroSleeps)() = nullptr;
// The spell book shows the spells for combat, so that the game takes the key for
// those of the adventure map.
inline bool (PLATFORM_CALL* combatSpellsShown)() = nullptr;

// A window is open whose things can have the focus.
inline bool (PLATFORM_CALL* focusOffered)() = nullptr;

struct Aim {
    // False where there is nothing to go to.
    bool taken = false;
    // The pointer's new place.
    i32 x = 0;
    i32 y = 0;
};
// The next hex of a battle, or a button below, in the direction of dx and dy.
// One of them is 1 or -1, the other 0.
inline Aim (PLATFORM_CALL* stepOnField)(i32 x, i32 y, i32 dx, i32 dy) = nullptr;
// The pointer is on an enemy that can be attacked, and a stick points to the
// side to attack from. Its way has any length but 0.
inline Aim (PLATFORM_CALL* aimAttack)(i32 x, i32 y, float dx, float dy) = nullptr;

// The pixels of one step where the map, a list or a text scrolls: under the
// pointer, or else elsewhere in the window. 0 where nothing does.
inline i32 (PLATFORM_CALL* scrollStep)(i32 x, i32 y) = nullptr;
// So many steps further to the right and down. The game carries it out between
// two messages, never in the middle of a move or a spell.
inline void (PLATFORM_CALL* scroll)(i32 x, i32 y, i32 columns, i32 rows) = nullptr;
// The stick or the fingers let go. A map that stands between two squares goes
// on to one.
inline void (PLATFORM_CALL* endScroll)() = nullptr;

// How fast a stick that is all the way over moves the maps, in pixels a second:
// the player's Map Scroll Speed.
inline i32 (PLATFORM_CALL* mapSpeed)() = nullptr;

// The key for the world view's next scale, larger with way 1 and smaller with
// -1. Null beyond the last one.
inline const char* (PLATFORM_CALL* scaleKey)(i32 way) = nullptr;

}

#endif
