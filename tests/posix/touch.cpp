// What the fingers on a touch screen give the game (src/Platform/Touch.h). Time
// passes only here, in steps of a 60 Hz screen.
#include "../../src/Platform/Focus.h"
#include "../../src/Platform/Touch.h"
#include "Platform/Focus.h"
#include "Platform/Gamepad.h"
#include "Platform/Input.h"
#include "Platform/Touch.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

using platform::ReplayAction;
using platform::Screen;
using Kind = ReplayAction::Kind;

i32 g_failures = 0;

void check(bool passed, const std::string& what)
{
    if (!passed) {
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
        ++g_failures;
    }
}

std::string g_given;
i32 g_pulledX = 0;
i32 g_pulledY = 0;
i32 g_steps = 0;
i32 g_x = 0;
i32 g_y = 0;
Screen g_screen = Screen::Map;
bool g_scrolls = true;
bool g_closest = false;

void add(const std::string& what)
{
    // Moves and steps in a row are one.
    const std::size_t last = g_given.rfind(' ');
    if (g_given.substr(last == std::string::npos ? 0 : last + 1) != what)
        g_given += (g_given.empty() ? "" : " ") + what;
}

void give(const ReplayAction& action)
{
    switch (action.kind) {
    case Kind::Scroll:
        g_pulledX -= action.columns;
        g_pulledY -= action.rows;
        add("scroll");
        return;
    case Kind::Zoom:
        g_steps += action.rows;
        add("zoom");
        break;
    case Kind::ScrollEnd: add("end"); return;
    case Kind::MouseAway: add("away"); return;
    case Kind::MouseHome: add("home"); return;
    case Kind::KeyDown: add(action.name); return;
    case Kind::KeyUp: return;
    case Kind::Move: add("move"); break;
    case Kind::LeftDown: add("left"); break;
    case Kind::LeftUp: add("left-up"); break;
    case Kind::RightDown: add("right"); break;
    case Kind::RightUp: add("right-up"); break;
    default: add("?"); return;
    }
    g_x = action.x;
    g_y = action.y;
}

std::uint64_t g_now = 1000000000;

void pass(i32 milliseconds)
{
    const std::uint64_t kFrame = 16000000;
    const std::uint64_t end = g_now + static_cast<std::uint64_t>(milliseconds) * 1000000;
    while (g_now < end) {
        g_now = std::min(g_now + kFrame, end);
        platform::touch::poll(g_now, give);
    }
}

void down(i32 finger, float x, float y) { platform::touch::down(static_cast<u32>(finger), { x, y }, g_now, give); }
void move(i32 finger, float x, float y) { platform::touch::move(static_cast<u32>(finger), { x, y }, g_now, give); }
void up(i32 finger) { platform::touch::up(static_cast<u32>(finger), g_now, give); }

// One finger's way in so many pictures.
void draw(float fromX, float fromY, float toX, float toY, i32 pictures)
{
    down(1, fromX, fromY);
    for (i32 i = 1; i <= pictures; ++i) {
        pass(16);
        const float part = static_cast<float>(i) / static_cast<float>(pictures);
        move(1, fromX + (toX - fromX) * part, fromY + (toY - fromY) * part);
    }
}

void expect(const std::string& wanted, const std::string& what)
{
    check(g_given == wanted, what + ": \"" + g_given + "\", not \"" + wanted + "\"");
    g_given.clear();
}

void rest()
{
    pass(5000);
    g_given.clear();
    g_pulledX = g_pulledY = g_steps = 0;
}

void checkOneFinger()
{
    down(1, 700, 100);
    up(1);
    expect("away left left-up", "a tap that is over at once");
    check(g_x == 700 && g_y == 100, "a tap clicks where the finger is");
    pass(200);
    expect("", "the mouse stays there while the game answers");
    pass(100);
    expect("home", "and goes back");

    down(1, 700, 100);
    pass(380);
    expect("", "a finger that rests, before its time");
    pass(40);
    expect("away right", "a finger that rests");
    move(1, 500, 300);
    up(1);
    expect("right-up", "lifted");
    rest();

    g_scrolls = false;
    draw(300, 300, 400, 300, 10);
    up(1);
    expect("away left move left-up", "a finger drags where nothing scrolls");
    check(g_x == 400, "to where it lifted");
    g_scrolls = true;
    rest();

    down(1, 700, 100);
    platform::touch::cancel(1, give);
    rest();
    expect("", "a finger that the system took away");
}

void checkScrolling()
{
    draw(500, 300, 300, 200, 30);
    pass(200);
    up(1);
    pass(500);
    expect("scroll end", "a scroll");
    check(g_pulledX == -200 && g_pulledY == -100,
          "it goes as far as the finger, not " + std::to_string(g_pulledX) + " " + std::to_string(g_pulledY));

    rest();
    draw(500, 300, 300, 300, 6);
    const i32 pulled = g_pulledX;
    up(1);
    pass(100);
    check(g_pulledX < pulled - 30 && g_pulledY == 0, "let go in motion it runs on");
    expect("scroll", "running on");
    pass(3000);
    expect("scroll end", "it runs out");

    draw(500, 300, 300, 300, 6);
    up(1);
    pass(40);
    down(1, 500, 300);
    const i32 stopped = g_pulledX;
    pass(40);
    expect("scroll end", "a finger stops it");
    check(g_pulledX == stopped, "at once");
    up(1);
    rest();

    // Less than a step waits for the rest of its way.
    platform::scrollStep = [](i32, i32) PLATFORM_CALL { return 32; };
    draw(500, 300, 460, 300, 40);
    check(g_pulledX == -1, "whole squares");
    move(1, 430, 300);
    check(g_pulledX == -2, "and what was left of them");
    pass(200);
    up(1);
    platform::scrollStep = [](i32, i32) PLATFORM_CALL { return 1; };
    rest();

    g_screen = Screen::Spellbook;
    draw(500, 300, 300, 300, 20);
    up(1);
    rest();
    draw(500, 300, 480, 400, 20);
    expect("Up", "a page of the spell book, and its schools");
    up(1);
    g_screen = Screen::Map;
    rest();
}

void pinch(float from, float to)
{
    down(1, 300, 300);
    down(2, 300 + from, 300);
    for (i32 i = 1; i <= 10; ++i) {
        pass(16);
        move(2, 300 + from + (to - from) * static_cast<float>(i) / 10, 300);
    }
    up(1);
    // The other one alone does nothing.
    move(2, 100, 100);
    pass(500);
    up(2);
}

void checkTwoFingers()
{
    pinch(100, 60);
    expect("V", "fingers that close in open the world view");
    pinch(100, 300);
    expect("", "nothing is closer than the map");
    g_screen = Screen::WorldView;
    pinch(300, 200);
    expect("zoom", "the world view goes away");
    check(g_steps == -1, "by one step");
    rest();
    pinch(100, 150);
    expect("zoom", "and comes closer");
    check(g_steps == 1, "by one step");
    rest();
    g_closest = true;
    pinch(100, 150);
    expect("zoom Escape", "until it is the map");
    g_closest = false;
    g_screen = Screen::Map;
    rest();

    // In the middle of a scroll.
    draw(500, 300, 400, 300, 10);
    down(2, 600, 300);
    expect("scroll end", "a second finger ends a scroll");
    up(1);
    up(2);
    rest();
}

// With the drawn pointer (src/Platform/Focus.cpp).
void checkPointer()
{
    const platform::ScreenPoint home = platform::pointerPosition();
    const auto take = [](Kind kind, i32 x, i32 y) {
        ReplayAction action;
        action.kind = kind;
        action.x = x;
        action.y = y;
        platform::focus::take(action, false, give);
    };
    take(Kind::MouseAway, 0, 0);
    take(Kind::LeftDown, 700, 100);
    take(Kind::Move, 710, 100);
    take(Kind::LeftUp, 710, 100);
    const platform::DrawnPointer& drawn = platform::drawnPointer;
    check(drawn.held && drawn.x == home.x && drawn.y == home.y, "the pointer is drawn where it was");
    take(Kind::MouseHome, 0, 0);
    check(!drawn.held && g_x == home.x && g_y == home.y, "the mouse is back");

    take(Kind::MouseAway, 0, 0);
    take(Kind::LeftDown, 700, 100);
    take(Kind::LeftUp, 700, 100);
    take(Kind::Move, 500, 400);
    take(Kind::MouseHome, 0, 0);
    check(!drawn.held && g_x == 500 && g_y == 400, "a mouse that moves meanwhile keeps its place");
    g_given.clear();
}

}

i32 main()
{
    platform::screenShown = []() PLATFORM_CALL { return g_screen; };
    platform::scrollsAt = [](i32, i32) PLATFORM_CALL { return g_scrolls; };
    platform::scrollStep = [](i32, i32) PLATFORM_CALL { return 1; };
    platform::scaleKey = [](i32) PLATFORM_CALL -> const char* { return g_closest ? nullptr : "4"; };
    checkOneFinger();
    checkScrolling();
    checkTwoFingers();
    checkPointer();
    if (g_failures == 0)
        std::puts("touch: passed");
    return g_failures ? 1 : 0;
}
