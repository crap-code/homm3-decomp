#include "additions.h"

#include "Platform/Gamepad.h"
#include "Platform/Window.h"

#include "advmgr.h"
#include "atmosphere.h"
#include "winmgr.h"

TAdditions gAdditions = DefaultAdditions();

namespace {

struct TSetting {
    const char* name;
    i32 TAdditions::*value;
    i32 largest;
};

const TSetting g_settings[] = {
    { "Wide Screen", &TAdditions::wideScreen, 1 },
    { "Soft Shadows", &TAdditions::softShadows, 1 },
    { "Atmosphere", &TAdditions::atmosphere, 1 },
    { "Smooth Map", &TAdditions::smoothMap, 1 },
    { "Free Map Scroll", &TAdditions::freeScroll, 1 },
    { "Autosave Turn Start", &TAdditions::autosaveStart, AUTOSAVE_AT_START },
    { "Smooth Battle", &TAdditions::smoothBattle, 1 },
    { "Show Turn Order", &TAdditions::turnOrder, 1 },
    { "Show Estimated Kills", &TAdditions::killsInEstimate, 1 },
    { "Show Enemy Movement", &TAdditions::enemyReach, 1 },
    { "Button Hints", &TAdditions::buttonHints, HINTS_ON_BUTTONS },
    { "Quest Log Pictures", &TAdditions::questPictures, 1 },
    { "Exchange Buttons", &TAdditions::exchangeButtons, 1 },
    { "Recruit in Castle", &TAdditions::castleRecruiting, 1 },
    { "Rumble", &TAdditions::rumble, RUMBLE_FULL },
    { "Pointer Speed", &TAdditions::pointerSpeed, POINTER_SPEED_FAST }
};

// What the platform has to know.
void tellPlatform()
{
    platform::setWideWindow(gAdditions.wideScreen != 0);
    platform::rumbleStrength = gAdditions.rumble;
    platform::pointerPace = gAdditions.pointerSpeed;
}

}

TAdditions DefaultAdditions()
{
    TAdditions additions = OriginalAdditions();
    additions.wideScreen = HOMM3_WIDE_SCREEN;
    additions.softShadows = HOMM3_DIALOG_EFFECTS;
    additions.atmosphere = HOMM3_ATMOSPHERE;
    additions.smoothMap = HOMM3_SMOOTH_MAP;
    additions.freeScroll = HOMM3_FREE_MAP_SCROLL;
    additions.autosaveStart = HOMM3_CONSOLE_DEFAULTS ? AUTOSAVE_AT_BOTH : AUTOSAVE_AT_END;
    additions.smoothBattle = HOMM3_SMOOTH_BATTLE;
    additions.enemyReach = 1;
    additions.buttonHints = HINTS_IN_LINE;
    additions.questPictures = 1;
    additions.exchangeButtons = 1;
    additions.castleRecruiting = 1;
    additions.rumble = RUMBLE_LIGHT;
    return additions;
}

TAdditions OriginalAdditions()
{
    TAdditions additions = TAdditions();
    additions.pointerSpeed = POINTER_SPEED_NORMAL;
    return additions;
}

TAdditions WithBattleOf(TAdditions additions, const TAdditions& others)
{
    additions.smoothBattle = others.smoothBattle;
    additions.turnOrder = others.turnOrder;
    additions.killsInEstimate = others.killsInEstimate;
    additions.enemyReach = others.enemyReach;
    return additions;
}

void ReadAdditions(platform::Settings key)
{
    gAdditions = DefaultAdditions();
    for (const TSetting& setting : g_settings) {
        i32 value;
        u32 size = sizeof(value);
        if (platform::readSetting(key, setting.name, &value, &size) && value >= 0
            && value <= setting.largest)
            gAdditions.*setting.value = value;
    }
    tellPlatform();
}

void WriteAdditions(platform::Settings key)
{
    for (const TSetting& setting : g_settings)
        platform::writeNumber(key, setting.name, &(gAdditions.*setting.value));
}

void SetAdditions(const TAdditions& additions)
{
    const bool effects = gAdditions.softShadows != additions.softShadows;
    const bool light = gAdditions.atmosphere != additions.atmosphere;
    gAdditions = additions;
    tellPlatform();
    if (!gAdditions.smoothMap && gpAdvManager && gpAdvManager->IsBetweenSquares())
        gpAdvManager->AlignMap();
    if (light)
        atmosphere::Changed();
    if (effects && gpWindowManager)
        gpWindowManager->DialogEffectsChanged();
}
