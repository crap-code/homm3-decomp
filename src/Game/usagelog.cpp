#include "usagelog.h"

#include "Platform/File.h"
#include "Platform/Gamepad.h"
#include "Platform/Time.h"

#include "focusitems.h"
#include "game.h"
#include "mainmenu.h"
#include "struct.h"
#include "textntry.h"
#include "town.h"
#include "townmgr.h"
#include "widget.h"
#include "window.h"
#include "winmgr.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <iterator>
#include <map>
#include <string>
#include <typeinfo>

namespace usage_log {

namespace {

const char* const SETTING = "Usage Log";
const char* const FILE_NAME = ".\\usage.log";

bool g_isOn = false;
std::string g_waiting;
// A window that closes may be half destroyed and no longer know its class.
std::map<const heroWindow*, std::string> g_windows;
bool g_isDown[0x80];  // by scan code, all of which are below

void write(const char* format, ...)
{
    char line[256];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    g_waiting += std::to_string(GameTime::Get()) + ' ' + line + '\n';
}

heroWindow* topWindow()
{
    return gpWindowManager ? gpWindowManager->GetTopWindow() : NULL;
}

const char* nameOf(const heroWindow* window)
{
    const auto found = g_windows.find(window);
    return found == g_windows.end() ? "-" : found->second.c_str();
}

bool isTyping(const heroWindow& window)
{
    for (const widget* at = window.headWidget; at; at = at->nextWidget) {
        const textEntryWidget* const text = dynamic_cast<const textEntryWidget*>(at);
        if (text && text->focus)
            return true;
    }
    return false;
}

i32 widgetAt(const heroWindow& window, i32 x, i32 y)
{
    const widget* const found = focusitems::clicked(window, x, y);
    if (!found)
        return -1;
    // The buildings of a town lie over each other, and their shapes tell.
    if (gpTownManager && &window == gpTownManager->townWindow && found->id >= 0
        && found->id <= DWELLING_6_UPG_ID && x >= 0 && x < SCREEN_WIDTH && y >= 0 && y < SCREEN_HEIGHT)
        return gpTownManager->townWindow->zBuffer[y * SCREEN_WIDTH + x] - 1;
    return found->id;
}

void noteDevice()
{
    static i32 s_noted = -1;
    const bool pad = platform::gamepad == platform::Gamepad::Leads;
    if (s_noted == pad)
        return;
    s_noted = pad;
    write("device %s", pad ? "pad" : "mouse");
}

void noteDay()
{
    static i32 s_noted[3] = {};
    if (!gpGame || !gpGame->day)
        return;
    const i32 now[3] = { gpGame->month, gpGame->week, gpGame->day };
    if (std::equal(std::begin(now), std::end(now), s_noted))
        return;
    std::copy(std::begin(now), std::end(now), s_noted);
    write("day %d %d %d", now[0], now[1], now[2]);
}

bool isModifier(platform::Key key)
{
    return key == platform::keyLeftShift || key == platform::keyRightShift
        || key == platform::keyControl || key == platform::keyAlt;
}

void noteKey(const heroWindow* window, platform::Key key)
{
    if (isModifier(key) || g_isDown[key])
        return;
    g_isDown[key] = true;
    if (window && isTyping(*window))
        write("type %s", nameOf(window));
    else
        write("key %s %d", nameOf(window), key);
}

void noteClick(const char* button, const heroWindow* window, const platform::InputEvent& event)
{
    write("%s %s %d%s", button, nameOf(window), window ? widgetAt(*window, event.x, event.y) : -1,
          platform::isModifierDown(platform::modifierShift) ? " shift" : "");
}

}

void Start(platform::Settings key)
{
    static bool s_asked = false;
    i32 wanted = 0;
    u32 size = sizeof(wanted);
    if (s_asked || !platform::readSetting(key, SETTING, &wanted, &size))
        return;
    s_asked = true;
    g_isOn = wanted == 1;
    if (g_isOn)
        write("start %lld", static_cast<long long>(platform::currentTime()));
}

void Input(const platform::InputEvent& event)
{
    if (!g_isOn)
        return;
    switch (event.kind) {
    case platform::inputKeyDown:
    case platform::inputLeftDown:
    case platform::inputRightDown:
        noteDevice();
        noteDay();
        break;
    default:
        break;
    }
    const heroWindow* const window = topWindow();
    switch (event.kind) {
    case platform::inputKeyDown: noteKey(window, event.key); break;
    case platform::inputKeyUp: g_isDown[event.key] = false; break;
    case platform::inputLeftDown: noteClick("click", window, event); break;
    case platform::inputRightDown: noteClick("right", window, event); break;
    // The keys come up elsewhere.
    case platform::inputFocusLost:
        std::fill(std::begin(g_isDown), std::end(g_isDown), false);
        Flush();
        break;
    default: break;
    }
}

void FocusStep()
{
    if (!g_isOn)
        return;
    noteDevice();
    write("step %s", nameOf(topWindow()));
}

void Opened(const heroWindow* window)
{
    if (!g_isOn)
        return;
    g_windows[window] = typeid(*window).name();
    write("open %s", nameOf(window));
    if (dynamic_cast<const TMainMenu*>(window))
        Flush();
}

void Closed(const heroWindow* window)
{
    if (!g_isOn || !g_windows.count(window))
        return;
    write("close %s", nameOf(window));
    g_windows.erase(window);
}

void Split(i32 source, i32 destination, i32 destinationAfter)
{
    if (g_isOn)
        write("split %d %d %d", source, destination, destinationAfter);
}

void Merge(i32 destination, i32 source)
{
    if (g_isOn)
        write("merge %d %d", destination, source);
}

void Flush()
{
    if (g_waiting.empty())
        return;
    // Closed each time: a program that is stopped leaves the file whole. What
    // could not be written waits for the next time.
    std::FILE* const file = platform::openFile(FILE_NAME, "ab");
    if (!file)
        return;
    std::fwrite(g_waiting.data(), 1, g_waiting.size(), file);
    std::fclose(file);
    g_waiting.clear();
}

}
