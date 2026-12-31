#include "Focus.h"

#include "Controls.h"
#include "Host.h"
#include "InputReplay.h"
#include "Platform/Focus.h"
#include "Platform/Gamepad.h"
#include "Platform/Input.h"
#include "Platform/Touch.h"
#include "Window.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <string>

namespace platform::focus {
namespace {

using Kind = ReplayAction::Kind;

ReplayAction pointerAction(Kind kind, i32 x, i32 y)
{
    ReplayAction action;
    action.kind = kind;
    action.x = x;
    action.y = y;
    return action;
}

ReplayAction keyAction(Kind kind, const std::string& name)
{
    ReplayAction action;
    action.kind = kind;
    action.name = name;
    return action;
}

// A finger has the mouse (Touch.h), and it is drawn where the player left it.
bool g_withFinger = false;
// Until the button is up, what the mouse does is the finger's.
bool g_fingerPresses = false;

void moveMouse(i32 x, i32 y, const Give& give)
{
    const ScreenPoint now = pointerPosition();
    if (x != now.x || y != now.y)
        give(pointerAction(Kind::Move, x, y));
}

void clickAtMouse(Kind kind, const Give& give)
{
    const ScreenPoint now = pointerPosition();
    give(pointerAction(kind, now.x, now.y));
}

// The mouse goes to the focus, and the drawn pointer stays:
//
//     focus     --| there |-- none, on the map --| there
//     mouse     home  at it   home                 at it
//     drawn     home ----------------------------------
//
// On the battlefield they go together.
void moveTo(const FocusStep& step, const Give& give)
{
    if (step.pointer) {
        drawnPointer.held = false;
    } else if (!drawnPointer.held) {
        const ScreenPoint now = pointerPosition();
        drawnPointer.x = now.x;
        drawnPointer.y = now.y;
        drawnPointer.held = true;
    }
    moveMouse(step.x, step.y, give);
}

// What the press of the focused thing gave, for its release.
enum class Pressed { Nothing, Click, Key };
Pressed g_pressed = Pressed::Nothing;
std::string g_pressedKey;

// The right button is down on the focused thing, whose description is shown.
bool g_describes = false;

// The last step was a key for a list.
bool g_movedList = false;

bool carryOut(const FocusStep& step, const char* arrow, const Give& give)
{
    if (!step.taken)
        return false;
    moveTo(step, give);
    g_movedList = step.key;
    if (step.click) {
        clickAtMouse(Kind::LeftDown, give);
        clickAtMouse(Kind::LeftUp, give);
    }
    if (step.key && arrow) {
        give(keyAction(Kind::KeyDown, arrow));
        give(keyAction(Kind::KeyUp, arrow));
    }
    return true;
}

}

bool pointsWithArrows()
{
    return arrowsPoint && arrowsPoint();
}

bool start(const Give& give)
{
    if (!keepFocus || !focusFrame)
        return false;
    g_withFinger = false;
    const ScreenPoint now = pointerPosition();
    const bool led = focusLeads;
    focusLeads = true;
    if (carryOut(keepFocus(now.x, now.y), nullptr, give) || focusFrame().exists || pointsWithArrows())
        return true;
    focusLeads = led;
    return false;
}

bool step(i32 dx, i32 dy, const Give& give)
{
    if (!focusLeads || !focusStep)
        return false;
    // The mouse may still be where a window had its focus.
    if (pointsWithArrows())
        keep(give);
    const char* arrow = dx < 0 ? "Left" : dx > 0 ? "Right" : dy < 0 ? "Up" : "Down";
    return carryOut(focusStep(dx, dy), arrow, give);
}

bool stepInOrder(i32 way, const Give& give)
{
    return focusLeads && focusNext && carryOut(focusNext(way), nullptr, give);
}

bool press(const Give& give)
{
    if (!focusLeads || !focusPress || g_pressed != Pressed::Nothing)
        return false;
    keep(give);
    const FocusPress what = focusPress();
    if (!what.taken)
        return false;
    if (what.key) {
        g_pressed = Pressed::Key;
        g_pressedKey = what.key;
        give(keyAction(Kind::KeyDown, g_pressedKey));
    } else {
        g_pressed = Pressed::Click;
        clickAtMouse(Kind::LeftDown, give);
    }
    return true;
}

// Where the mouse is now: a button that is held ends a drag there.
void release(const Give& give)
{
    const Pressed pressed = g_pressed;
    g_pressed = Pressed::Nothing;
    if (pressed == Pressed::Key)
        give(keyAction(Kind::KeyUp, g_pressedKey));
    else if (pressed == Pressed::Click)
        clickAtMouse(Kind::LeftUp, give);
}

void leave()
{
    focusLeads = false;
    if (!g_withFinger)
        drawnPointer.held = false;
}

void keep(const Give& give)
{
    // A button that is down is released where it was pressed.
    if (!focusLeads || g_pressed != Pressed::Nothing || g_describes || !keepFocus || !focusFrame)
        return;
    const ScreenPoint now = pointerPosition();
    if (carryOut(keepFocus(now.x, now.y), nullptr, give) || !drawnPointer.held || focusFrame().exists)
        return;
    // The map has no focus, and its mouse is the drawn pointer.
    drawnPointer.held = false;
    moveMouse(drawnPointer.x, drawnPointer.y, give);
}

// --- The keyboard -------------------------------------------------------------

//     Tab, Shift+Tab    the focus leads; then on and back in reading order
//     arrows            the next thing in that direction
//     Return, Space     press it
//
// Until then the keys are the game's, and so they are again after the mouse has
// moved. An arrow begins as Tab does where the window has no use for it, and
// where it offers a choice the arrow also makes that at once.
//
// On the battlefield Tab, Space, up and down have uses of their own. There left
// and right begin, and Tab and Space stay the game's.
namespace {

// The key that pressed the focused thing and is still down.
std::string g_pressedBy;
// The keys that are down, by who got them. A key stays with that one until its
// release, also when a window opens or closes meanwhile.
std::vector<std::string> g_taken;
std::vector<std::string> g_given;

// The host repeats a held key about 30 times a second. A list goes on as fast,
// the focus does not.
const std::uint32_t kStepInterval = 100;  // milliseconds
std::uint32_t g_steppedAt = 0;

struct Arrow {
    const char* name;
    i32 dx, dy;
};
const Arrow kArrows[] = { { "Left", -1, 0 }, { "Right", 1, 0 }, { "Up", 0, -1 }, { "Down", 0, 1 } };

bool has(const std::vector<std::string>& keys, const std::string& name)
{
    return std::find(keys.begin(), keys.end(), name) != keys.end();
}

void remove(std::vector<std::string>& keys, const std::string& name)
{
    keys.erase(std::remove(keys.begin(), keys.end(), name), keys.end());
}

// Too soon after the last step for a key that repeats.
bool waits(bool repeats)
{
    const std::uint32_t now = host::ticks();
    if (repeats && now - g_steppedAt < kStepInterval)
        return true;
    g_steppedAt = now;
    return false;
}

bool takesKeyDown(const std::string& name, bool repeats, const Give& give)
{
    // The game has shortcuts with these two.
    if (isModifierDown(modifierControl) || isModifierDown(modifierAlt))
        return false;
    const bool points = pointsWithArrows();
    if (points && (name == "Tab" || name == "Space"))
        return false;
    if (name == "Tab") {
        if (!focusLeads)
            return !(fieldTakes && fieldTakes(FieldKey::Tab)) && start(give);
        const i32 way = isModifierDown(modifierShift) ? -1 : 1;
        return waits(repeats) || stepInOrder(way, give);
    }
    const Arrow* const pressed = std::find_if(std::begin(kArrows), std::end(kArrows),
                                              [&name](const Arrow& arrow) { return name == arrow.name; });
    const bool isArrow = pressed != std::end(kArrows);
    const bool begins = points ? name == "Left" || name == "Right"
                               : isArrow && arrowsLead && arrowsLead();
    // The first one only shows where the focus is.
    if (!focusLeads && !begins && !points && isArrow && arrowIsFree && arrowIsFree(pressed->dx, pressed->dy)) {
        if (!start(give))
            return false;
        g_steppedAt = host::ticks();
        return true;
    }
    if (!focusLeads && !(begins && start(give)))
        return false;
    const bool types = fieldTakes && fieldTakes(FieldKey::Text);
    for (const Arrow& arrow : kArrows) {
        if (name != arrow.name)
            continue;
        if (arrow.dx && types)
            return false;
        if (g_pressed != Pressed::Nothing)
            return true;
        return (!(repeats && g_movedList) && waits(repeats)) || step(arrow.dx, arrow.dy, give);
    }
    if (name == "Return" || name == "Keypad Enter" || (name == "Space" && !types)) {
        // Neither a held key nor a second one presses again.
        if (repeats || g_pressed != Pressed::Nothing)
            return true;
        if (!press(give))
            return false;
        g_pressedBy = name;
        return true;
    }
    return false;
}

}

bool key(const ReplayAction& action, const Give& give)
{
    const std::string& name = action.name;
    if (action.typed == kForWindow)
        return false;
    const bool taken = has(g_taken, name);
    if (action.kind == Kind::KeyUp) {
        remove(g_taken, name);
        remove(g_given, name);
        if (taken && g_pressedBy == name) {
            g_pressedBy.clear();
            release(give);
        }
        return taken;
    }
    if (has(g_given, name))
        return false;
    if (takesKeyDown(name, taken, give) || taken) {
        if (!taken)
            g_taken.push_back(name);
        return true;
    }
    g_given.push_back(name);
    return false;
}

// --- All of the input -----------------------------------------------------------

namespace {

bool atMouse(const ReplayAction& action)
{
    const ScreenPoint now = pointerPosition();
    return action.x == now.x && action.y == now.y;
}

void lendMouse()
{
    focusLeads = false;
    g_withFinger = true;
    if (drawnPointer.held)
        return;
    const ScreenPoint now = pointerPosition();
    drawnPointer.held = true;
    drawnPointer.x = now.x;
    drawnPointer.y = now.y;
}

void bringMouseHome(const Give& toGame)
{
    g_withFinger = false;
    g_fingerPresses = false;
    if (!drawnPointer.held)
        return;
    drawnPointer.held = false;
    toGame(pointerAction(Kind::Move, drawnPointer.x, drawnPointer.y));
}

}

void take(const ReplayAction& action, bool asks, const Give& toGame)
{
    switch (action.kind) {
    case Kind::Move:
        // A mouse that is only touched stays where the pointer is drawn.
        if (focusLeads && drawnPointer.held && action.x == drawnPointer.x && action.y == drawnPointer.y)
            return;
        // The player's own mouse or stick.
        if (!g_fingerPresses)
            g_withFinger = false;
        leave();
        break;
    case Kind::LeftDown:
        g_fingerPresses = g_withFinger;
        leave();
        break;
    case Kind::LeftUp:
        g_fingerPresses = false;
        break;
    case Kind::RightDown:
        g_fingerPresses = g_withFinger;
        // A gamepad asks about the focused thing.
        g_describes = focusLeads && drawnPointer.held && atMouse(action);
        if (!g_describes)
            leave();
        break;
    case Kind::RightUp:
        g_describes = false;
        g_fingerPresses = false;
        break;
    case Kind::KeyDown:
    case Kind::KeyUp:
        if (asks && key(action, toGame))
            return;
        break;
    case Kind::FocusStart:
        if (asks)
            start(toGame);
        return;
    case Kind::Scroll:
        // What the frame marks moves away beneath it.
        bringMouseHome(toGame);
        leave();
        if (asks && scroll)
            scroll(action.x, action.y, action.columns, action.rows);
        return;
    case Kind::Drag:
        if (asks)
            controls::drag(action, [&](const ReplayAction& made) { take(made, asks, toGame); });
        return;
    case Kind::ScrollEnd:
        controls::drag(action, [](const ReplayAction&) {});
        if (endScroll)
            endScroll();
        return;
    case Kind::Zoom:
        if (asks && zoom)
            zoom(action.x, action.y, action.rows);
        return;
    case Kind::MouseAway:
        lendMouse();
        return;
    case Kind::MouseHome:
        // Not when something else took it over meanwhile.
        if (g_withFinger)
            bringMouseHome(toGame);
        return;
    case Kind::Gamepad:
        gamepad = action.name == "leads" ? Gamepad::Leads
            : action.name == "rests"     ? Gamepad::Rests
                                         : Gamepad::None;
        return;
    default:
        break;
    }
    toGame(action);
}

// --- The frame ----------------------------------------------------------------

namespace {

FocusFrame g_frame;
std::uint64_t g_askedAt = 0;

// A click may start something long, such as loading a game. The game asks for
// no input then, so nobody tells where the focus is, but its pictures are
// still shown:
//
//     click --- window closes --- files are read --- next window --- input
//                    |<------------ no frame ------------------->|
//
// A window that closes takes its frame along at once. One that stays loses it
// after this time, which is longer than an ordinary click takes.
const std::uint64_t kBusy = 50000000;  // nanoseconds

}

bool followFrame()
{
    focusEnded = false;
    FocusFrame frame;
    if (focusLeads && focusFrame) {
        g_askedAt = SDL_GetTicksNS();
        frame = focusFrame();
    }
    if (!frame.shown)
        frame = {};
    if (frame == g_frame)
        return false;
    g_frame = frame;
    return true;
}

bool dropOldFrame()
{
    if (!g_frame.shown || (!focusEnded && SDL_GetTicksNS() - g_askedAt < kBusy))
        return false;
    g_frame = {};
    return true;
}

bool hasFrame()
{
    return g_frame.shown;
}

void drawFrame(std::vector<std::uint16_t>& picture)
{
    // Its coordinates count from the left end of the picture between the margins.
    drawLight({ picture.data() + window::margin(), window::width(), -window::margin(), 0,
                window::kGameWidth + window::margin(), window::kHeight },
              g_frame.x, g_frame.y, g_frame.width, g_frame.height);
}

}

namespace platform {

void drawLight(const LitPicture& picture, i32 left, i32 top, i32 width, i32 height)
{
    const i32 kReach = 6;
    // Of 32 parts, by the distance from the edge.
    const i32 kStrength[kReach] = { 23, 18, 13, 8, 4, 2 };
    const i32 kRed = 31, kGreen = 59, kBlue = 18;  // as 5, 6 and 5 bits
    const i32 right = left + width;
    const i32 bottom = top + height;
    for (i32 y = std::max(top - kReach, picture.top); y < std::min(bottom + kReach, picture.bottom); ++y) {
        for (i32 x = std::max(left - kReach, picture.left); x < std::min(right + kReach, picture.right); ++x) {
            const i32 dx = std::max({ left - x, x - right + 1, 0 });
            const i32 dy = std::max({ top - y, y - bottom + 1, 0 });
            // Rounded at the corners.
            const i32 distance = std::max(dx, dy) + std::min(dx, dy) / 2;
            if (distance == 0 || distance > kReach)
                continue;
            const i32 light = kStrength[distance - 1];
            const auto mix = [light](i32 from, i32 to) { return from + (to - from) * light / 32; };
            u16& dot = picture.pixels[y * picture.pitch + x];
            dot = static_cast<u16>(mix(dot >> 11, kRed) << 11 | mix(dot >> 5 & 63, kGreen) << 5
                                   | mix(dot & 31, kBlue));
        }
    }
}

}
