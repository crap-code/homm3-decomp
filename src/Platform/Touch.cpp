#include "Touch.h"

#include "Platform/Gamepad.h"
#include "Platform/Touch.h"

#include <algorithm>
#include <cmath>
#include <variant>
#include <vector>

namespace platform::touch {
namespace {

using Kind = ReplayAction::Kind;

const float kRestSeconds = 0.4f;
const float kRestPixels = 10.0f;
// The way that turns a page of the spell book or changes the school.
const float kPageWay = 60.0f;

// Two fingers this much further apart, or closer, are one step.
const float kPinchStep = 1.4f;
// Closer fingers are too near for a ratio.
const float kLeastApart = 30.0f;

// A finger's speed counts over about this time.
const float kSpeedSeconds = 0.05f;
// In pixels a second. Slower ones leave the map where it is.
const float kRunsOn = 250.0f;
const float kStops = 60.0f;
const float kFastestRun = 3000.0f;
// In this time a scroll that runs on loses two thirds of its speed.
const float kRunSeconds = 0.35f;

// What the fingers are doing.
//
//     none --down--> resting --up--------> left click
//                       |----moves-------> scrolling or a page, where there is
//                       |                  something to scroll, or else
//                       |                  dragging  (left button held)
//                       |----0.4 s-------> describing (right button held)
//                       |----second one--> pinching
//
// A scroll that is let go in motion runs on by itself. After a pinch no finger
// counts until all are up.
struct None {};
struct Resting {
    Point start;
    std::uint64_t since;
};
struct Dragging {};
struct Describing {};
struct Scrolling {
    Point start;
    Point at;
    Point speed;
    std::uint64_t last;
};
struct Paging {
    Point start;
    bool turned = false;
};
struct Pinching {
    float apart;  // at the last step
};
struct RunningOn {
    Point start;
    Point speed;
    std::uint64_t last;
};
struct Ignored {};
std::variant<None, Resting, Dragging, Describing, Scrolling, Paging, Pinching, RunningOn, Ignored> g_state;

struct Held {
    Finger finger;
    Point at;
};
std::vector<Held> g_held;

controls::Scroller g_scroller;

// The game takes a click where it last saw the mouse, so that one goes to the
// finger. The player's pointer has its own place, and the mouse comes back to
// it once the game had the time to answer:
//
//     finger          down   up
//     mouse     home ---------| at it, 0.25 s |-- home
//     drawn     home --------------------------------
const std::uint64_t kHomeTime = 250000000;
bool g_away = false;
std::uint64_t g_lifted = 0;

bool g_wasAway = false;

ReplayAction plainAction(Kind kind)
{
    ReplayAction action;
    action.kind = kind;
    return action;
}

ReplayAction pointerAction(Kind kind, Point at)
{
    ReplayAction action = plainAction(kind);
    action.x = static_cast<i32>(std::floor(at.x));
    action.y = static_cast<i32>(std::floor(at.y));
    return action;
}

void pressKey(const char* key, u32 typed, const Give& give)
{
    ReplayAction action = plainAction(Kind::KeyDown);
    action.name = key;
    action.typed = typed;
    give(action);
    action.kind = Kind::KeyUp;
    action.typed = 0;
    give(action);
}

Screen screen()
{
    return screenShown ? screenShown() : Screen::Other;
}

float secondsBetween(std::uint64_t before, std::uint64_t now)
{
    return now > before ? static_cast<float>(now - before) / 1e9f : 0.0f;
}

void press(Kind kind, Point at, const Give& give)
{
    give(plainAction(Kind::MouseAway));
    g_away = true;
    give(pointerAction(kind, at));
}

// --- Scrolling --------------------------------------------------------------------

// The map stays under the finger.
void follow(Scrolling& scrolling, Point at, std::uint64_t time, const Give& give)
{
    const Point way = { at.x - scrolling.at.x, at.y - scrolling.at.y };
    if (const float seconds = secondsBetween(scrolling.last, time); seconds > 0) {
        const float fresh = std::min(seconds / kSpeedSeconds, 1.0f);
        scrolling.speed.x += (way.x / seconds - scrolling.speed.x) * fresh;
        scrolling.speed.y += (way.y / seconds - scrolling.speed.y) * fresh;
        scrolling.last = time;
    }
    scrolling.at = at;
    g_scroller.go(scrolling.start, -way.x, -way.y, give);
}

void letGo(Scrolling scrolling, std::uint64_t time, const Give& give)
{
    // A finger that rested before it lifted has no speed left.
    follow(scrolling, scrolling.at, time, give);
    const float speed = std::hypot(scrolling.speed.x, scrolling.speed.y);
    if (speed < kRunsOn) {
        g_scroller.stop(give);
        g_state = None();
        return;
    }
    const float kept = std::min(1.0f, kFastestRun / speed);
    g_state = RunningOn { scrolling.start, { scrolling.speed.x * kept, scrolling.speed.y * kept }, time };
}

void runOn(RunningOn& running, std::uint64_t time, const Give& give)
{
    // A game that computed for long does not make the map jump.
    const float seconds = std::min(secondsBetween(running.last, time), 0.05f);
    running.last = time;
    g_scroller.go(running.start, -running.speed.x * seconds, -running.speed.y * seconds, give);
    const float kept = std::exp(-seconds / kRunSeconds);
    running.speed.x *= kept;
    running.speed.y *= kept;
    if (std::hypot(running.speed.x, running.speed.y) < kStops) {
        g_scroller.stop(give);
        g_state = None();
    }
}

void turnPage(Paging& paging, Point at, const Give& give)
{
    const float x = at.x - paging.start.x;
    const float y = at.y - paging.start.y;
    if (paging.turned || std::max(std::abs(x), std::abs(y)) < kPageWay)
        return;
    paging.turned = true;
    const bool aside = std::abs(x) >= std::abs(y);
    pressKey(aside ? (x < 0 ? "Right" : "Left") : (y < 0 ? "Down" : "Up"), kForWindow, give);
}

// --- Two fingers ------------------------------------------------------------------

float fingersApart()
{
    const Point one = g_held[0].at;
    const Point other = g_held[1].at;
    return std::max(std::hypot(one.x - other.x, one.y - other.y), kLeastApart);
}

// The whole steps from one distance to another. The first goes along with them.
i32 pinchSteps(float& from, float to)
{
    i32 steps = 0;
    for (; to >= from * kPinchStep; ++steps)
        from *= kPinchStep;
    for (; to <= from / kPinchStep; --steps)
        from /= kPinchStep;
    return steps;
}

void pinch(Pinching& pinching, const Give& give)
{
    const i32 steps = pinchSteps(pinching.apart, fingersApart());
    const Screen now = screen();
    if (steps < 0 && now == Screen::Map)
        pressKey("V", 0, give);
    if (steps == 0 || now != Screen::WorldView)
        return;
    const bool leaves = steps > 0 && scaleKey && !scaleKey(1);
    ReplayAction action = pointerAction(Kind::Zoom, { (g_held[0].at.x + g_held[1].at.x) / 2,
                                                      (g_held[0].at.y + g_held[1].at.y) / 2 });
    action.rows = steps;
    give(action);
    if (leaves)
        pressKey("Escape", kBackButton, give);
}

// --- One finger -------------------------------------------------------------------

// It moved away from where it was put.
void begin(const Resting& resting, Point at, std::uint64_t time, const Give& give)
{
    const Point start = resting.start;
    const ReplayAction place = pointerAction(Kind::Move, start);
    if (!scrollsAt || !scrollsAt(place.x, place.y)) {
        press(Kind::LeftDown, start, give);
        give(pointerAction(Kind::Move, at));
        g_state = Dragging();
    } else if (screen() == Screen::Spellbook) {
        Paging paging = { start };
        turnPage(paging, at, give);
        g_state = paging;
    } else {
        // The way so far counts, so that the map stays under the finger. It
        // says nothing about the finger's speed.
        Scrolling scrolling = { start, start, {}, time };
        follow(scrolling, at, time, give);
        g_state = scrolling;
    }
}

void lift(Point at, bool clicks, std::uint64_t time, const Give& give)
{
    if (const Resting* resting = std::get_if<Resting>(&g_state)) {
        if (clicks) {
            press(Kind::LeftDown, resting->start, give);
            give(pointerAction(Kind::LeftUp, resting->start));
        }
    } else if (std::holds_alternative<Dragging>(g_state)) {
        give(pointerAction(Kind::LeftUp, at));
    } else if (std::holds_alternative<Describing>(g_state)) {
        give(pointerAction(Kind::RightUp, at));
    } else if (const Scrolling* scrolling = std::get_if<Scrolling>(&g_state)) {
        letGo(*scrolling, time, give);
        return;
    }
    g_state = None();
}

void remove(Finger finger, bool clicks, std::uint64_t time, const Give& give)
{
    const auto held = std::find_if(g_held.begin(), g_held.end(),
                                   [finger](const Held& one) { return one.finger == finger; });
    if (held == g_held.end())
        return;
    const Point at = held->at;
    const bool leads = held == g_held.begin();
    g_held.erase(held);
    if (std::holds_alternative<Pinching>(g_state))
        g_state = Ignored();
    // A second finger beside a drag or a description did nothing.
    if (leads && !std::holds_alternative<Ignored>(g_state)) {
        lift(at, clicks, time, give);
        if (!g_held.empty() && std::holds_alternative<None>(g_state))
            g_state = Ignored();
    }
    if (g_held.empty()) {
        if (std::holds_alternative<Ignored>(g_state))
            g_state = None();
        g_lifted = time;
    }
}

}

void comeBackFromKeyboard()
{
    g_wasAway = true;
}

void down(Finger finger, Point at, std::uint64_t time, const Give& give)
{
    if (g_wasAway)
        return;
    remove(finger, false, time, give);
    g_held.push_back({ finger, at });
    if (g_held.size() == 1) {
        if (std::holds_alternative<RunningOn>(g_state))
            g_scroller.stop(give);
        g_state = Resting { at, time };
    } else if (g_held.size() == 2
               && (std::holds_alternative<Resting>(g_state) || std::holds_alternative<Scrolling>(g_state))) {
        g_scroller.stop(give);
        g_state = Pinching { fingersApart() };
    }
}

void move(Finger finger, Point at, std::uint64_t time, const Give& give)
{
    const auto held = std::find_if(g_held.begin(), g_held.end(),
                                   [finger](const Held& one) { return one.finger == finger; });
    if (held == g_held.end())
        return;
    held->at = at;
    if (Pinching* pinching = std::get_if<Pinching>(&g_state)) {
        pinch(*pinching, give);
        return;
    }
    if (held != g_held.begin())
        return;
    if (const Resting* resting = std::get_if<Resting>(&g_state)) {
        if (std::hypot(at.x - resting->start.x, at.y - resting->start.y) > kRestPixels)
            begin(Resting(*resting), at, time, give);
    } else if (std::holds_alternative<Dragging>(g_state)) {
        give(pointerAction(Kind::Move, at));
    } else if (Scrolling* scrolling = std::get_if<Scrolling>(&g_state)) {
        follow(*scrolling, at, time, give);
    } else if (Paging* paging = std::get_if<Paging>(&g_state)) {
        turnPage(*paging, at, give);
    }
}

void up(Finger finger, std::uint64_t time, const Give& give)
{
    remove(finger, true, time, give);
}

void cancel(Finger finger, const Give& give)
{
    remove(finger, false, g_lifted, give);
}

void poll(std::uint64_t time, const Give& give)
{
    g_wasAway = false;
    if (const Resting* resting = std::get_if<Resting>(&g_state)) {
        if (secondsBetween(resting->since, time) >= kRestSeconds) {
            press(Kind::RightDown, resting->start, give);
            g_state = Describing();
        }
    } else if (RunningOn* running = std::get_if<RunningOn>(&g_state)) {
        runOn(*running, time, give);
    }
    if (g_away && g_held.empty() && time >= g_lifted + kHomeTime) {
        g_away = false;
        give(plainAction(Kind::MouseHome));
    }
}

}
