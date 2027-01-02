#include "Controls.h"

#include "Platform/Focus.h"
#include "Platform/Gamepad.h"
#include "Platform/Input.h"
#include "Platform/ScreenKeyboard.h"
#include "Window.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <utility>

namespace platform::controls {
namespace {

using Kind = ReplayAction::Kind;

ReplayAction pointerAction(Kind kind, Point at)
{
    ReplayAction action;
    action.kind = kind;
    action.x = static_cast<i32>(at.x);
    action.y = static_cast<i32>(at.y);
    return action;
}

ReplayAction keyAction(Kind kind, const char* name, u32 typed = 0)
{
    ReplayAction action;
    action.kind = kind;
    action.name = name;
    action.typed = typed;
    return action;
}

void pressKey(const char* key, const Give& give, u32 typed = 0)
{
    give(keyAction(Kind::KeyDown, key, typed));
    give(keyAction(Kind::KeyUp, key));
}

Screen screen()
{
    return screenShown ? screenShown() : Screen::Other;
}

// --- What each button is --------------------------------------------------------

struct KeyButton {
    u32 button;
    const char* key;
    u32 typed = 0;
};

// The same on every screen that does not name another key below. A button
// without a key does nothing: the letters of the game's shortcuts mean another
// thing in every window.
const KeyButton kKeyButtons[] = {
    { buttonBack, "Escape", kBackButton },
    { buttonStart, "Return", kForWindow },
    { buttonTop, nullptr },
    { buttonSide, nullptr },
    { buttonL, nullptr },
    { buttonR, nullptr },
    // Elsewhere Backspace, which repeats (kRepeatingButtons).
    { buttonStickL, nullptr },
    { buttonStickR, "Tab", kForWindow },
    // Where a text field has the keys, the keyboard on the screen.
    { buttonSelect, "F12", kEditWholeText },
    // Elsewhere the focus or the arrow keys (kRepeatingButtons).
    { buttonLeft, nullptr },
    { buttonUp, nullptr },
    { buttonRight, nullptr },
    { buttonDown, nullptr },
};

// In place of a key: the game has one to put a hero to sleep, another to wake it.
const char* const kSleepOrWake = "sleep or wake";
// The same for the two kinds of spells.
const char* const kOtherSpells = "other spells";

const char* keyNow(const char* key)
{
    if (key == kSleepOrWake)
        return heroSleeps && heroSleeps() ? "W" : "Z";
    if (key == kOtherSpells)
        return combatSpellsShown && combatSpellsShown() ? "A" : "C";
    return key;
}

struct ScreenButton {
    Screen screen;
    KeyButton key;
};
const ScreenButton kScreenButtons[] = {
    { Screen::Menu, { buttonSide, "G" } },   // the game that was saved last
    { Screen::Menu, { buttonStart, "O" } },  // the options
    // Escape would ask to leave the game, and a Back too many closes a window
    // and comes here. The options have that too. One that was pressed while the
    // window still closed waits for the map as Escape, which kBackButton tells.
    { Screen::Map, { buttonBack, nullptr } },
    // L and R are openByHolding's, Top and Start are tapOrHold's.
    { Screen::Map, { buttonStart, nullptr } },
    { Screen::Map, { buttonSide, "C" } },     // the spell book
    { Screen::Map, { buttonZR, "M" } },       // the hero goes on
    { Screen::Map, { buttonStickR, "Tab", kEditWholeText } },  // the chat line
    { Screen::Battle, { buttonStickR, "Tab", kEditWholeText } },
    { Screen::Map, { buttonSelect, "V" } },   // the world view
    // The cross opens what else has only a small button beside the map. The
    // arrow keys would move the hero, and a slip would cost movement.
    { Screen::Map, { buttonUp, "K" } },     // the kingdom overview
    { Screen::Map, { buttonLeft, "Q" } },   // the quest log
    { Screen::Map, { buttonRight, "A" } },  // the adventure options
    { Screen::Map, { buttonDown, kSleepOrWake } },
    // Visits the place that the hero stands on once more.
    { Screen::Map, { buttonStickL, "Space" } },
    { Screen::Battle, { buttonSide, "C" } },
    { Screen::Battle, { buttonTop, "F" } },  // a Faerie Dragon's spell
    { Screen::Battle, { buttonL, "W" } },  // wait
    { Screen::Battle, { buttonR, "D" } },  // defend
    { Screen::Battle, { buttonStart, "O" } },
    { Screen::WorldView, { buttonSelect, "Escape", kBackButton } },
    { Screen::WorldView, { buttonStart, "P" } },  // the puzzle map
    { Screen::WorldView, { buttonTop, "U" } },    // underground and back
    { Screen::Town, { buttonL, "PageUp" } },      // the previous town
    { Screen::Town, { buttonR, "PageDown" } },    // the next town
    { Screen::Town, { buttonSide, "C" } },        // the castle window
    { Screen::Castle, { buttonL, "PageUp" } },    // fewer of a creature, as long as it is held
    { Screen::Castle, { buttonR, "PageDown" } },  // more
    { Screen::Castle, { buttonSide, "A" } },      // all or none; Top is tapOrHold's
    { Screen::Hero, { buttonL, "PageUp" } },      // the hero before
    { Screen::Hero, { buttonR, "PageDown" } },    // the next hero
    { Screen::Exchange, { buttonSide, "S" } },     // swap; L and R are tapOrHold's
    // Top is tapOrHold's. Return would buy in some of these and close others.
    { Screen::Purchase, { buttonStart, nullptr } },
    { Screen::Purchase, { buttonSide, "M" } },  // as much as possible
    { Screen::Saves, { buttonTop, "Delete", kDeleteFile } },  // the game asks first
    { Screen::Overview, { buttonL, "H" } },  // heroes
    { Screen::Overview, { buttonR, "T" } },  // towns
    // The button that opened a window closes it. The adventure map's options
    // do not take Return.
    { Screen::Spellbook, { buttonSide, "Escape", kBackButton } },
    { Screen::Spellbook, { buttonL, "Left", kForWindow } },   // the page before
    { Screen::Spellbook, { buttonR, "Right", kForWindow } },  // the next page
    { Screen::Spellbook, { buttonTop, kOtherSpells } },
    { Screen::Options, { buttonStart, "Escape", kBackButton } },
};

const KeyButton* screenKey(u32 button)
{
    const Screen now = screen();
    for (const ScreenButton& at : kScreenButtons) {
        if (at.screen == now && at.key.button == button)
            return &at.key;
    }
    return nullptr;
}

// The gamepad as it is and as it was at the reading before.
struct Pad {
    Devices now;
    u32 before = 0;
    u32 down() const { return now.buttons & ~before; }
    u32 up() const { return before & ~now.buttons; }
};
Pad g_pad;
// The system's window was over the game, and what is held down since.
bool g_wasAway = false;
u32 g_unseen = 0;
std::uint64_t g_lastTime = 0;  // nanoseconds

// --- The drawn pointer ------------------------------------------------------------

// Between two pixels; the game keeps whole ones.
Point g_pointer = { window::kGameWidth / 2.0f, window::kHeight / 2.0f };

struct Place {
    i32 x = 0;
    i32 y = 0;
    bool operator!=(const Place& other) const { return x != other.x || y != other.y; }
};

Place whole(Point point)
{
    return { static_cast<i32>(point.x), static_cast<i32>(point.y) };
}

// While the focus has the mouse the pointer is drawn elsewhere (Focus.h).
Place drawnPlace()
{
    if (drawnPointer.held)
        return { drawnPointer.x, drawnPointer.y };
    const ScreenPoint mouse = pointerPosition();
    return { mouse.x, mouse.y };
}

// A mouse or the game itself may have moved it.
void followPointer()
{
    static Place s_last = { -1, -1 };
    const Place place = drawnPlace();
    if (place != s_last && place != whole(g_pointer))
        g_pointer = { static_cast<float>(place.x), static_cast<float>(place.y) };
    s_last = place;
}

void placePointer(Point at, const Give& give)
{
    const Place before = whole(g_pointer);
    const float margin = static_cast<float>(window::margin());
    g_pointer = { std::clamp(at.x, -margin, window::kGameWidth + margin - 1.0f),
                  std::clamp(at.y, 0.0f, window::kHeight - 1.0f) };
    if (whole(g_pointer) != before)
        give(pointerAction(Kind::Move, g_pointer));
}

void movePointer(float dx, float dy, const Give& give)
{
    placePointer({ g_pointer.x + dx, g_pointer.y + dy }, give);
}

void pointAt(const Aim& aim, const Give& give)
{
    placePointer({ static_cast<float>(aim.x), static_cast<float>(aim.y) }, give);
}

// --- The left stick ---------------------------------------------------------------

// A worn stick does not come back to the middle, by up to about this much.
//
//     0 ------ 0.24 --------- 0.3 ------------- 1
//       rests   |  moves what  |  also takes the
//               |  it leads    |  lead from the focus
const float kDeadZone = 0.24f;
const float kTakesLead = 0.3f;
// Pixels of the game's screen a second, with the stick all the way over: at
// first, and once it was held there for a while.
const float kPointer = 600.0f;
const float kFarPointer = 1100.0f;
const float kFarSeconds = 0.5f;
const float kSlowPace = 0.65f;
const float kFastPace = 1.5f;
// From here on a stick counts as all the way over.
const float kAllTheWay = 0.95f;

float stickWay(Stick stick)
{
    return std::min(std::hypot(stick.x, stick.y), 1.0f);
}

// While the focus leads, a stick that hardly leans does not.
bool stickIsUsed(Stick stick)
{
    return stickWay(stick) > (focusLeads ? kTakesLead : kDeadZone);
}

// How far the stick is held over, 0 to 1. It grows with the square of the
// stick's way beyond the dead zone, so that small moves stay exact.
//
//     speed |          /
//           |        _/
//           |     __/
//           +--.--------
//             dead zone 1
float stickPart(Stick stick)
{
    const float beyond = std::max(stickWay(stick) - kDeadZone, 0.0f) / (1.0f - kDeadZone);
    return beyond * beyond;
}

// A short push stays exact and a long one crosses the screen in a second.
//
//     1100 |      ______
//      600 |_____/
//          +--------------
//          0     0.5 s     all the way over
Point stickSpeed(Stick stick, float seconds)
{
    static float s_farSeconds = 0;
    const float part = stickPart(stick);
    s_farSeconds = stickWay(stick) >= kAllTheWay ? s_farSeconds + seconds : 0;
    if (part == 0)
        return { 0, 0 };
    const float held = std::min(s_farSeconds / kFarSeconds, 1.0f);
    // The player's Pointer Speed.
    const float pace = pointerPace <= 0 ? kSlowPace : pointerPace == 1 ? 1.0f : kFastPace;
    const float scale = pace * part * (kPointer + (kFarPointer - kPointer) * held * held) / stickWay(stick);
    return { stick.x * scale, stick.y * scale };
}

PointerSpot spotUnderPointer()
{
    const Place place = whole(g_pointer);
    return pointerSpot ? pointerSpot(place.x, place.y) : PointerSpot();
}

// The pointer brakes when it reaches something to click, so that a button
// or an enemy is not overshot. A stick that is held over moves on.
//
//     speed 1 |-----+           _______
//             |     |          /
//        0.25 |     +---------+
//             +-----+---------+----+---
//                   reached   0.15 0.4 s
//
// In a crowd, as in a town, only the first target brakes: the next one does
// once the stick was eased below half its way, or after 0.6 s.
const float kBraked = 0.25f;
const float kBrakeSeconds = 0.15f;
const float kReleaseSeconds = 0.25f;
const float kNextBrakeSeconds = 0.6f;
const float kEased = 0.5f;

class Brake {
public:
    // The part of its speed that the pointer keeps. way is the stick's, 0 to 1.
    float speed(std::uintptr_t target, float way, float seconds)
    {
        m_since += seconds;
        if (way < kEased)
            m_eased = true;
        if (target != m_target) {
            m_target = target;
            if (target && (m_eased || m_since > kNextBrakeSeconds)) {
                m_since = 0;
                m_eased = false;
                m_braked = target;
            }
        }
        if (!target || target != m_braked)
            return 1;
        const float released = (m_since - kBrakeSeconds) / kReleaseSeconds;
        return kBraked + (1 - kBraked) * std::clamp(released, 0.0f, 1.0f);
    }

private:
    std::uintptr_t m_target = 0;
    std::uintptr_t m_braked = 0;        // the last one that braked
    float m_since = kNextBrakeSeconds;  // that it did
    bool m_eased = true;
};

// On an enemy in battle the right stick chooses the side to attack from.
//
//     stick   \       the pointer goes to the upper left of the enemy's
//              o      hex, and the creature attacks from there
//
// On its way back to the middle a stick means no side.
const float kAimWay = 0.5f;

void aimByStick(const Give& give)
{
    const Stick stick = g_pad.now.right;
    if (!aimAttack || stickWay(stick) < kAimWay)
        return;
    const Place place = whole(g_pointer);
    const Aim aim = aimAttack(place.x, place.y, stick.x, stick.y);
    if (aim.taken)
        pointAt(aim, give);
}

void moveByStick(float seconds, const Give& give)
{
    static Brake s_brake;
    const Stick stick = stickIsUsed(g_pad.now.left) ? g_pad.now.left : Stick();
    const Point speed = stickSpeed(stick, seconds);
    if (speed.x == 0 && speed.y == 0) {
        s_brake.speed(0, 0, seconds);
        aimByStick(give);
        return;
    }
    const float kept = s_brake.speed(spotUnderPointer().target, stickWay(stick), seconds);
    movePointer(speed.x * kept * seconds, speed.y * kept * seconds, give);
}

// --- Scrolling --------------------------------------------------------------------

// Pixels a second, with the stick all the way over. The game knows the maps'
// speed, which the player sets; this one is its middle. The rows of a list are
// to be read.
const float kMapSpeed = 914.0f;
const float kListSpeed = 450.0f;
// The cross moves the world view, at this part of the stick's highest speed.
const float kCrossPart = 0.6f;
// A page of the spell book is turned once for each push. Up and down go to the
// next school of magic.
const float kPageWay = 0.6f;

bool onMap()
{
    const Screen now = screen();
    return now == Screen::Map || now == Screen::WorldView;
}

// A stick that is pushed nearly straight, up to about 14 degrees aside, moves
// the map straight.
Stick straightened(Stick stick)
{
    const float kAside = 0.25f;  // of the longer part
    if (std::abs(stick.x) < std::abs(stick.y) * kAside)
        stick.x = 0;
    else if (std::abs(stick.y) < std::abs(stick.x) * kAside)
        stick.y = 0;
    return stick;
}

// How fast the player wants to see what lies to the right and below, each
// -1 to 1.
Point scrollWay()
{
    const Stick stick = straightened(g_pad.now.right);
    if (const float part = stickPart(stick); part > 0 && stickIsUsed(stick)) {
        const float scale = part / stickWay(stick);
        return { stick.x * scale, stick.y * scale };
    }
    // On the adventure map the arrow keys move the hero.
    if (screen() != Screen::WorldView)
        return { 0, 0 };
    const u32 held = g_pad.now.buttons;
    const auto axis = [held](u32 less, u32 more) {
        return static_cast<float>(((held & more) != 0) - ((held & less) != 0));
    };
    const float x = axis(buttonLeft, buttonRight);
    const float y = axis(buttonUp, buttonDown);
    const float scale = kCrossPart / std::max(std::hypot(x, y), 1.0f);
    return { x * scale, y * scale };
}

// The film of a page is another screen, and a stick that is still held after it
// does not turn again.
void turnPages(bool inBook, const Give& give)
{
    static bool s_turned = false;
    const Stick stick = g_pad.now.right;
    const float way = std::max(std::abs(stick.x), std::abs(stick.y));
    if (way < kPageWay) {
        s_turned = s_turned && way > kDeadZone;
    } else if (inBook && !s_turned) {
        s_turned = true;
        const bool aside = std::abs(stick.x) >= std::abs(stick.y);
        pressKey(aside ? (stick.x > 0 ? "Right" : "Left") : (stick.y > 0 ? "Down" : "Up"), give, kForWindow);
    }
}

void scrollByStick(float seconds, const Give& give)
{
    static Scroller s_scroller;
    const Screen now = screen();
    turnPages(now == Screen::Spellbook, give);
    const Point way = scrollWay();
    if ((way.x == 0 && way.y == 0) || now == Screen::Battle || now == Screen::Spellbook) {
        s_scroller.stop(give);
        return;
    }
    const float mapPace = mapSpeed ? static_cast<float>(mapSpeed()) : kMapSpeed;
    const float speed = (onMap() ? mapPace : kListSpeed) * seconds;
    s_scroller.go(g_pointer, way.x * speed, way.y * speed, give);
}

// False beyond the last scale.
bool scaleWorld(i32 way, const Give& give)
{
    const char* key = scaleKey ? scaleKey(way) : nullptr;
    if (key)
        pressKey(key, give);
    return key != nullptr;
}

// --- The touchpad -----------------------------------------------------------------

// The player does not see where a finger is on it, so it works as a laptop's:
//
//     none --one---> pointing    moves the pointer
//       |  --two---> undecided --both go one way------> scrolling
//       |                      --nearer or further----> scaling
//       +<-- all up --- done <-- one of the two is up
//
// Ways count in the touchpad's width. A thumb that only rests there moves
// nothing.
class Touchpad {
public:
    void follow(float seconds, const Give& give);

private:
    enum class State { None, Pointing, Undecided, Scrolling, Scaling, Done };

    void point(Point at, float seconds, const Give& give);
    void twoFingers(Point middle, float apart, const Give& give);
    void scale(float apart, const Give& give);

    State m_state = State::None;
    Point m_at;       // the finger, or the middle of two
    float m_apart = 0;
    float m_speed = 0;
    bool m_moves = false;
    Scroller m_scroller;
};

const float kPadRest = 0.015f;
const float kPadDecides = 0.03f;
const float kPadLeastApart = 0.08f;
// Pixels for the whole width: slowly, and at kPadFastWay widths a second.
const float kPadPointer = 450.0f;
const float kPadFarPointer = 1300.0f;
const float kPadFastWay = 2.5f;
const float kPadScroll = 900.0f;
// A finger's speed counts over about this time.
const float kPadSpeedSeconds = 0.05f;
// Two fingers this much further apart, or closer, are one step.
const float kPinchStep = 1.4f;

void Touchpad::point(Point at, float seconds, const Give& give)
{
    // A press moves the finger a little, and the click is to stay in place.
    if (g_pad.down() & buttonClick) {
        m_at = at;
        m_moves = false;
    }
    const float dx = at.x - m_at.x;
    const float dy = at.y - m_at.y;
    const float way = std::hypot(dx, dy);
    if (!m_moves && way < kPadRest)
        return;
    m_at = at;
    if (!m_moves) {
        // The way that decided it is not one to go.
        m_moves = true;
        m_speed = 0;
        return;
    }
    if (seconds > 0)
        m_speed += (way / seconds - m_speed) * std::min(seconds / kPadSpeedSeconds, 1.0f);
    const float fast = std::min(m_speed / kPadFastWay, 1.0f);
    const float scale = kPadPointer + (kPadFarPointer - kPadPointer) * fast;
    movePointer(dx * scale, dy * scale, give);
}

// Closing in on the adventure map opens the world view. Spreading there beyond
// the largest scale leads back.
void Touchpad::scale(float apart, const Give& give)
{
    const i32 way = apart >= m_apart * kPinchStep ? 1 : apart <= m_apart / kPinchStep ? -1 : 0;
    if (way == 0)
        return;
    m_apart = apart;
    if (screen() == Screen::Map && way < 0)
        pressKey("V", give);
    else if (screen() == Screen::WorldView && !scaleWorld(way, give) && way > 0)
        pressKey("Escape", give, kBackButton);
}

void Touchpad::twoFingers(Point middle, float apart, const Give& give)
{
    const float dx = middle.x - m_at.x;
    const float dy = middle.y - m_at.y;
    switch (m_state) {
    case State::None:
    case State::Pointing:
        m_state = State::Undecided;
        m_at = middle;
        m_apart = apart;
        m_scroller.stop(give);
        break;
    case State::Undecided: {
        const float way = std::hypot(dx, dy);
        const float change = std::abs(apart - m_apart);
        if (std::max(way, change) >= kPadDecides)
            m_state = change <= way ? State::Scrolling : onMap() ? State::Scaling : State::Done;
        break;
    }
    case State::Scrolling:
        // What the fingers pull to the right shows what is on the left.
        m_scroller.go(g_pointer, -dx * kPadScroll, -dy * kPadScroll, give);
        m_at = middle;
        break;
    case State::Scaling:
        scale(apart, give);
        break;
    case State::Done:
        break;
    }
}

void Touchpad::follow(float seconds, const Give& give)
{
    const Devices& devices = g_pad.now;
    const Point one = devices.finger[0];
    const Point other = devices.finger[1];
    if (devices.fingers >= 2) {
        twoFingers({ (one.x + other.x) / 2, (one.y + other.y) / 2 },
                   std::max(std::hypot(one.x - other.x, one.y - other.y), kPadLeastApart), give);
    } else if (devices.fingers == 0) {
        m_scroller.stop(give);
        m_state = State::None;
    } else if (m_state == State::None) {
        m_state = State::Pointing;
        m_at = one;
        m_moves = false;
    } else if (m_state == State::Pointing) {
        point(one, seconds, give);
    } else {
        m_scroller.stop(give);
        m_state = State::Done;
    }
}

// --- Held keys --------------------------------------------------------------------

// Held, these go on as the keys of a keyboard do.
struct Repeating {
    KeyButton key;
    i32 dx, dy;
};
const Repeating kRepeatingButtons[] = {
    { { buttonLeft, "Left" }, -1, 0 },
    { { buttonUp, "Up" }, 0, -1 },
    { { buttonRight, "Right" }, 1, 0 },
    { { buttonDown, "Down" }, 0, 1 },
    { { buttonStickL, "Backspace" }, 0, 0 },
};

// As Windows repeats a key by default.
//
//     down    0.5 s    down  down  down ...      up
//      |----------------|-----|-----|---          |
//                        1/30 s
const float kRepeatDelay = 0.5f;
const float kRepeatInterval = 1.0f / 30.0f;
// Slower from thing to thing.
const float kStepInterval = 0.2f;

// The screen has another use for the button, or none.
bool isOwned(const Repeating& button)
{
    const bool cross = button.dx || button.dy;
    return screenKey(button.key.button) || (cross && screen() == Screen::WorldView);
}

// What the cross does, once for each press and repetition.
enum class Went { Nowhere, Key, Step };

Went goOn(const Repeating& button, const Give& give)
{
    const bool cross = button.dx || button.dy;
    if (cross && screen() == Screen::Battle) {
        const Place at = whole(g_pointer);
        const Aim aim = stepOnField ? stepOnField(at.x, at.y, button.dx, button.dy) : Aim();
        if (aim.taken)
            pointAt(aim, give);
        return aim.taken ? Went::Step : Went::Nowhere;
    }
    // Where the window offers a choice the arrow key begins and chooses at once,
    // as on a keyboard: a focus on what is chosen already is not to be seen.
    if (cross && !focusLeads && focusOffered && focusOffered() && !(arrowsLead && arrowsLead())) {
        ReplayAction action;
        action.kind = Kind::FocusStart;
        give(action);
        return Went::Step;
    }
    give(keyAction(Kind::KeyDown, button.key.key));
    return Went::Key;
}

void repeatingKeys(float seconds, const Give& give)
{
    // The key pressed last; as on a keyboard, only that one repeats.
    static const Repeating* s_held = nullptr;
    static float s_untilRepeat = 0;
    // Those that gave a key, whose release the game is to see.
    static u32 s_keys = 0;

    // One that is still held when its window closes is not meant for the map,
    // where the arrow key would move the hero.
    if (s_held && (!(g_pad.now.buttons & s_held->key.button) || isOwned(*s_held)))
        s_held = nullptr;
    if (s_held && (s_untilRepeat -= seconds) <= 0) {
        // One a poll at most: a busy game does not catch up.
        const Went went = goOn(*s_held, give);
        if (went == Went::Key)
            s_keys |= s_held->key.button;
        s_untilRepeat = went == Went::Key && !focusLeads ? kRepeatInterval : kStepInterval;
    }
    for (const Repeating& button : kRepeatingButtons) {
        const u32 bit = button.key.button;
        if ((g_pad.down() & bit) && !isOwned(button)) {
            if (goOn(button, give) == Went::Key)
                s_keys |= bit;
            s_held = &button;
            s_untilRepeat = kRepeatDelay;
        }
        if ((g_pad.up() & bit) && (s_keys & bit)) {
            give(keyAction(Kind::KeyUp, button.key.key));
            s_keys &= ~bit;
        }
    }
}

// --- The buttons ------------------------------------------------------------------

// What a button's press gave, so that its release fits, even when another
// screen has opened or the focus has gone.
struct Pressed {
    const char* key = nullptr;
    bool click = false;
};

void pressAs(Pressed& pressed, const char* key, u32 typed, const Give& give)
{
    pressed.key = key;
    give(keyAction(Kind::KeyDown, key, typed));
}

void releaseOf(Pressed& pressed, Kind up, const Give& give)
{
    if (pressed.key)
        give(keyAction(Kind::KeyUp, pressed.key));
    else if (pressed.click)
        give(pointerAction(up, g_pointer));
    pressed = {};
}

bool focusHasMouse()
{
    return focusLeads && focusFrame && focusFrame().exists;
}

// Use presses what has the focus, for which Return stands (Focus.h). Else it
// clicks what is under the pointer; with a message open and no button of it
// there, and on what is chosen already, it gives the answer's key instead.
void pressUse(const Give& give)
{
    static Pressed s_pressed;
    if (g_pad.down() & buttonUse) {
        if (focusHasMouse()) {
            pressAs(s_pressed, "Return", 0, give);
        } else if (const PointerSpot spot = spotUnderPointer(); spot.confirms) {
            pressAs(s_pressed, spot.answer, kForWindow, give);
        } else {
            s_pressed.click = true;
            give(pointerAction(Kind::LeftDown, g_pointer));
        }
    }
    if (g_pad.up() & buttonUse)
        releaseOf(s_pressed, Kind::LeftUp, give);
}

// ZR and the touchpad click at the drawn pointer. On the map, where Use does
// that already, ZR has a key.
void pressAtPointer(u32 button, Pressed& pressed, const Give& give)
{
    if (g_pad.down() & button) {
        if (const KeyButton* own = screenKey(button)) {
            pressAs(pressed, own->key, own->typed, give);
        } else {
            pressed.click = true;
            give(pointerAction(Kind::LeftDown, g_pointer));
        }
    }
    if (g_pad.up() & button)
        releaseOf(pressed, Kind::LeftUp, give);
}

void describe(const Give& give)
{
    static Point s_at;
    if (g_pad.down() & buttonZL) {
        s_at = g_pointer;
        if (focusHasMouse()) {
            const ScreenPoint mouse = pointerPosition();
            s_at = { static_cast<float>(mouse.x), static_cast<float>(mouse.y) };
        }
        give(pointerAction(Kind::RightDown, s_at));
    }
    if (g_pad.up() & buttonZL)
        give(pointerAction(Kind::RightUp, s_at));
}

void pressKeys(const Give& give)
{
    static Pressed s_pressed[std::size(kKeyButtons)];
    for (std::size_t i = 0; i < std::size(kKeyButtons); ++i) {
        const u32 button = kKeyButtons[i].button;
        if (g_pad.down() & button) {
            const KeyButton* own = screenKey(button);
            const KeyButton& key = own ? *own : kKeyButtons[i];
            if ((button == buttonL || button == buttonR) && screen() == Screen::WorldView)
                scaleWorld(button == buttonR ? 1 : -1, give);
            else if (const char* name = keyNow(key.key))
                pressAs(s_pressed[i], name, key.typed, give);
        }
        if (g_pad.up() & button)
            releaseOf(s_pressed[i], Kind::LeftUp, give);
    }
}

// The game draws how far it is (Platform/Gamepad.h).
void tellHeld(u32 button, float seconds, float needed)
{
    const Button which = button == buttonTop ? Button::Top
        : button == buttonStart              ? Button::Start
        : button == buttonL                  ? Button::L
                                             : Button::R;
    heldButton = { true, which, seconds, needed };
}

// Held for a while these do what a slip should not, or what is needed less
// often. A press counts that began on that screen and stays there.
//
//     down -- up                          tap
//     down ---- 0.6 s ---- hold, once ---- up
struct Holding {
    Screen screen;
    u32 button;
    const char* tap;  // or none
    const char* hold;
    float left = 0;  // seconds; 0 when no press counts
};
const float kHoldSeconds = 0.6f;

void tapOrHold(float seconds, const Give& give)
{
    static Holding s_holdings[] = {
        { Screen::Map, buttonTop, "U", "E" },    // underground and back; ends the turn
        { Screen::Map, buttonStart, "O", "S" },  // the options; saves the game
        // What has the focus goes to the left or the right hero; everything.
        { Screen::Exchange, buttonL, "PageUp", "Home" },
        { Screen::Exchange, buttonR, "PageDown", "End" },
        { Screen::Castle, buttonTop, "H", "R" },  // says how; recruits what is chosen
        { Screen::Purchase, buttonTop, nullptr, "B" },  // buys
    };
    const Screen now = screen();
    for (Holding& at : s_holdings) {
        if (g_pad.down() & at.button)
            at.left = kHoldSeconds;
        if (at.left <= 0)
            continue;
        if (now != at.screen) {
            at.left = 0;
        } else if (!(g_pad.now.buttons & at.button)) {
            at.left = 0;
            if (at.tap)
                pressKey(at.tap, give);
        } else {
            at.left -= seconds;
            if (at.left <= 0)
                pressKey(at.hold, give);
            else
                tellHeld(at.button, kHoldSeconds - at.left, kHoldSeconds);
        }
    }
}

// On the map L goes to the next hero and R to the next town. Held, they open
// the one that is chosen:
//
//     down -- up          H or T, the next one
//     down ---- 0.4 s     Return, which opens it
//
// Return opens a hero as well as a town, so with the other kind chosen H or T
// goes first, and Return follows once the game has done that. No hero is
// chosen when none can move.
struct Opener {
    u32 button;
    const char* next;
    Selected kind;
};
const Opener kOpeners[] = {
    { buttonL, "H", Selected::Hero },
    { buttonR, "T", Selected::Town },
};
const float kOpenSeconds = 0.4f;
const float kChooseSeconds = 0.5f;

struct Opening {
    enum class Step { Held, Choosing };
    const Opener* by;
    Step step = Step::Held;
    float seconds = 0;  // in this step
};

void openByHolding(float seconds, const Give& give)
{
    static std::optional<Opening> s_opening;
    const bool map = screen() == Screen::Map;
    for (const Opener& opener : kOpeners) {
        if ((g_pad.down() & opener.button) && map)
            s_opening = Opening { &opener };
    }
    if (!map)
        s_opening.reset();
    if (!s_opening)
        return;
    const Opener& by = *s_opening->by;
    s_opening->seconds += seconds;
    const bool chosen = selected && selected() == by.kind;
    if (s_opening->step == Opening::Step::Choosing) {
        if (chosen)
            pressKey("Return", give);
        if (chosen || s_opening->seconds >= kChooseSeconds)
            s_opening.reset();
    } else if (!(g_pad.now.buttons & by.button)) {
        pressKey(by.next, give);
        s_opening.reset();
    } else if (s_opening->seconds >= kOpenSeconds) {
        pressKey(chosen ? "Return" : by.next, give);
        if (chosen)
            s_opening.reset();
        else
            s_opening = Opening { &by, Opening::Step::Choosing };
    } else {
        tellHeld(by.button, s_opening->seconds, kOpenSeconds);
    }
}

// --- Who leads --------------------------------------------------------------------

// A thumb that rests on the touchpad uses nothing.
bool isUsed(const Devices& before)
{
    const Devices& now = g_pad.now;
    for (i32 i = 0; i < std::min(now.fingers, before.fingers); ++i) {
        if (std::hypot(now.finger[i].x - before.finger[i].x, now.finger[i].y - before.finger[i].y) > 0)
            return true;
    }
    return now.buttons != 0 || stickWay(now.left) > kTakesLead || stickWay(now.right) > kTakesLead;
}

void tell(Gamepad state, const char* name, const Give& give)
{
    static Gamepad s_told = Gamepad::None;
    if (s_told == state)
        return;
    s_told = state;
    ReplayAction action;
    action.kind = Kind::Gamepad;
    action.name = name;
    give(action);
}

}

void Scroller::go(Point where, float dx, float dy, const Give& give)
{
    ReplayAction action = pointerAction(Kind::Scroll, where);
    const i32 step = scrollStep ? scrollStep(action.x, action.y) : 0;
    if (step <= 0) {
        m_rest = {};
        return;
    }
    const auto take = [step](float& way) {
        const i32 steps = static_cast<i32>(way / static_cast<float>(step));
        way -= static_cast<float>(steps * step);
        return steps;
    };
    m_rest.x += dx;
    m_rest.y += dy;
    action.columns = take(m_rest.x);
    action.rows = take(m_rest.y);
    // The first one tells the game that a hand scrolls, also without a step.
    if (action.columns || action.rows || !m_scrolls) {
        m_scrolls = true;
        give(action);
    }
}

void Scroller::stop(const Give& give)
{
    m_rest = {};
    if (!m_scrolls)
        return;
    m_scrolls = false;
    ReplayAction action;
    action.kind = Kind::ScrollEnd;
    give(action);
}

void start()
{
    g_pad = {};
    g_lastTime = readDevices().time;
}

// What fingers pull to the right shows what is on the left.
void drag(const ReplayAction& action, const Give& give)
{
    static Scroller s_scroller;
    if (action.kind == Kind::ScrollEnd) {
        s_scroller.stop(give);
        return;
    }
    s_scroller.go({ static_cast<float>(action.x), static_cast<float>(action.y) },
                  static_cast<float>(-action.columns), static_cast<float>(-action.rows), give);
}

void comeBackFromKeyboard()
{
    g_wasAway = true;
}

void poll(bool others, const Give& give)
{
    const Devices before = g_pad.now;
    heldButton = {};
    g_pad.before = before.buttons;
    g_pad.now = readDevices();
    // What went down in the keyboard on the screen was not for the game.
    if (std::exchange(g_wasAway, false))
        g_unseen = g_pad.now.buttons & ~before.buttons;
    g_unseen &= g_pad.now.buttons;
    g_pad.now.buttons &= ~g_unseen;
    // A game that computed for long does not make the pointer jump.
    const float seconds = std::min(static_cast<float>(g_pad.now.time - g_lastTime) / 1e9f, 0.05f);
    g_lastTime = g_pad.now.time;

    // What is still down when the last gamepad goes is released below.
    const bool there = g_pad.now.gamepads > 0;
    if (!there && before.gamepads == 0)
        return;
    if (!there)
        tell(Gamepad::None, "none", give);
    else if (isUsed(before))
        tell(Gamepad::Leads, "leads", give);
    else if (others || before.gamepads == 0)
        tell(Gamepad::Rests, "rests", give);

    static Touchpad s_touchpad;
    static Pressed s_rightTrigger;
    static Pressed s_touchpadClick;
    followPointer();
    moveByStick(seconds, give);
    s_touchpad.follow(seconds, give);
    pressUse(give);
    pressAtPointer(buttonZR, s_rightTrigger, give);
    pressAtPointer(buttonClick, s_touchpadClick, give);
    describe(give);
    pressKeys(give);
    tapOrHold(seconds, give);
    openByHolding(seconds, give);
    scrollByStick(seconds, give);
    repeatingKeys(seconds, give);
}

}
