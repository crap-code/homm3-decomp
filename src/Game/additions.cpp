#include "additions.h"

#include "Platform/Gamepad.h"
#include "Platform/Window.h"

#include "GameSettings.h"
#include "advmgr.h"
#include "atmosphere.h"
#include "winmgr.h"

TAdditions gAdditions = DefaultAdditions();

namespace {

// Each setting with its value in the game, which has switches as integers.
template<class Settings, class Additions, class Visit>
void each(Settings& settings, Additions& additions, Visit visit)
{
    visit(settings.wideScreen, additions.wideScreen);
    visit(settings.softShadows, additions.softShadows);
    visit(settings.atmosphere, additions.atmosphere);
    visit(settings.smoothMap, additions.smoothMap);
    visit(settings.freeMapScroll, additions.freeScroll);
    visit(settings.autosaveTurnStart, additions.autosaveStart);
    visit(settings.smoothBattle, additions.smoothBattle);
    visit(settings.turnOrder, additions.turnOrder);
    visit(settings.estimatedKills, additions.killsInEstimate);
    visit(settings.enemyMovement, additions.enemyReach);
    visit(settings.buttonHints, additions.buttonHints);
    visit(settings.questLogPictures, additions.questPictures);
    visit(settings.exchangeButtons, additions.exchangeButtons);
    visit(settings.recruitInCastle, additions.castleRecruiting);
    visit(settings.rumble, additions.rumble);
    visit(settings.pointerSpeed, additions.pointerSpeed);
}

// What the platform has to know.
void tellPlatform()
{
    platform::setWideWindow(gAdditions.wideScreen != 0);
    platform::rumbleStrength = gAdditions.rumble;
    platform::pointerPace = gAdditions.pointerSpeed;
}

}

TAdditions WithBattleOf(TAdditions additions, const TAdditions& others)
{
    additions.smoothBattle = others.smoothBattle;
    additions.turnOrder = others.turnOrder;
    additions.killsInEstimate = others.killsInEstimate;
    additions.enemyReach = others.enemyReach;
    return additions;
}

void ReadAdditions(const GameSettings& settings)
{
    each(settings, gAdditions, [](const auto& option, i32& value) { value = option.get(); });
    tellPlatform();
}

void WriteAdditions(GameSettings& settings)
{
    each(settings, gAdditions, [](auto& option, i32 value) {
        option.set(static_cast<decltype(option.get())>(value));
    });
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
