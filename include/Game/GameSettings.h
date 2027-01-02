#ifndef HOMM3_GAME_SETTINGS_H
#define HOMM3_GAME_SETTINGS_H

#include <vector>

#include "Game/additions.h"
#include "Game/atmosphere.h"
#include "Game/combatoptionswindow.h"
#include "Game/prefs.h"
#include "Game/systemoptionswindow.h"
#include "TextImport/MapSettings.h"

// The same declaration supplies the type, TOML key and default to the
// game, the options dialogs and --write-default-settings.
struct GameSettings final : textimport::MapSettings {
    explicit GameSettings(utf8::View fileName = {}) : MapSettings(fileName) { checkUnknown(); }
    using System = TSystemOptionsWindow;
    using Combat = TCombatOptionsWindow;

    Number musicVolume = range<0, 9, 5>("audio", "music_volume");
    Number soundVolume = range<0, 9, 5>("audio", "sound_volume");

    Number heroSpeed = range<System::HERO_SPEED_WALK, System::HERO_SPEED_JUMP, System::HERO_SPEED_CANTER>(
        "adventure", "hero_speed");
    Number enemySpeed = range<System::HERO_SPEED_CANTER, System::AI_SPEED_BLACKOUT_VALUE, System::HERO_SPEED_GALLOP>(
        "adventure", "enemy_speed");
    Number scrollSpeed = range<SCROLL_SPEED_SLOW, SCROLL_SPEED_FAST, SCROLL_SPEED_NORMAL>(
        "adventure", "scroll_speed");
    Flag showRoute = field("adventure", "show_route", true);
    Flag moveReminder = field("adventure", "move_reminder", true);
    Flag quickCombat = field("adventure", "quick_combat", false);
    Flag blackoutComputer = field("adventure", "blackout_computer", false);

    Number armyInfo = range<Combat::CREATURE_INFO_LEVEL_NONE, Combat::CREATURE_INFO_LEVEL_COUNT - 1,
                            Combat::CREATURE_INFO_LEVEL_NONE>(
        "combat", "army_info");
    Number combatSpeed = range<COMBAT_SPEED_SLOW, COMBAT_SPEED_FAST,
                               HOMM3_CONSOLE_DEFAULTS ? COMBAT_SPEED_NORMAL : COMBAT_SPEED_SLOW>(
        "combat", "speed");
    Flag showGrid = field("combat", "show_grid", false);
    Flag showMouseHex = field("combat", "show_mouse_hex", false);
    Flag shadeGrid = field("combat", "shade_grid", false);
    Flag autoCreatures = field("combat", "auto_creatures", true);
    Flag autoSpells = field("combat", "auto_spells", true);
    Flag autoCatapult = field("combat", "auto_catapult", true);
    Flag autoBallista = field("combat", "auto_ballista", true);
    Flag autoFirstAidTent = field("combat", "auto_first_aid_tent", true);

    Flag fullscreen = field("display", "fullscreen", true);
    Flag videoSubtitles = field("display", "video_subtitles", true);
    Flag preferBink = field("display", "prefer_bink", false);
    Flag animateSpellbook = field("display", "animate_spellbook", true);
    Flag townOutlines = field("display", "town_outlines", true);

    Flag autosave = field("game", "autosave", true);
    Flag firstRun = field("game", "first_run", true, "Measure video performance at startup.");
    Flag showIntro = field("game", "show_intro", true);
    Text language = field("game", "language", utf8::Text{}, "Leave empty for English.");

    Number decompress = field("benchmark", "decompress", 0);
    Number readTime = field("benchmark", "read", 0);
    Number blit = field("benchmark", "blit", 0);

    Text playerName = field("network", "player_name", utf8::Text("Player"));
    Text systemId = field("network", "system_id", utf8::Text{}, "Leave empty to generate a new ID.");

    // What this port adds (additions.h).
    Flag wideScreen = field("additions", "wide_screen", DefaultAdditions().wideScreen != 0);
    Flag softShadows = field("additions", "soft_shadows", DefaultAdditions().softShadows != 0);
    Flag atmosphere = field("additions", "atmosphere", DefaultAdditions().atmosphere != 0);
    Flag smoothMap = field("additions", "smooth_map", DefaultAdditions().smoothMap != 0);
    Flag freeMapScroll = field("additions", "free_map_scroll", DefaultAdditions().freeScroll != 0);
    Number autosaveTurnStart = range<0, AUTOSAVE_AT_START, DefaultAdditions().autosaveStart>("additions", "autosave_turn_start");
    Flag smoothBattle = field("additions", "smooth_battle", DefaultAdditions().smoothBattle != 0);
    Flag turnOrder = field("additions", "turn_order", DefaultAdditions().turnOrder != 0);
    Flag estimatedKills = field("additions", "estimated_kills", DefaultAdditions().killsInEstimate != 0);
    Flag enemyMovement = field("additions", "enemy_movement", DefaultAdditions().enemyReach != 0);
    Number buttonHints = range<0, HINTS_ON_BUTTONS, DefaultAdditions().buttonHints>("additions", "button_hints");
    Flag questLogPictures = field("additions", "quest_log_pictures", DefaultAdditions().questPictures != 0);
    Flag exchangeButtons = field("additions", "exchange_buttons", DefaultAdditions().exchangeButtons != 0);
    Flag recruitInCastle = field("additions", "recruit_in_castle", DefaultAdditions().castleRecruiting != 0);
    Number rumble = range<0, RUMBLE_FULL, DefaultAdditions().rumble>("additions", "rumble");
    Number pointerSpeed = range<0, POINTER_SPEED_FAST, DefaultAdditions().pointerSpeed>("additions", "pointer_speed");
    Flag usageLog = field("additions", "usage_log", false, "Note windows and presses in usage.log.");

    // In the order of atmosphere::SETTINGS.
    std::vector<Decimal> atmosphereStrengths = strengths();

private:
    std::vector<Decimal> strengths()
    {
        std::vector<Decimal> fields;
        for (const atmosphere::TSetting& setting : atmosphere::SETTINGS)
            fields.push_back(range("atmosphere", setting.name, 0, setting.largest,
                                   atmosphere::DEFAULTS.*setting.value));
        return fields;
    }
};

inline GameSettings& gameSettings()
{
    static GameSettings settings("settings.toml");
    return settings;
}

#endif
