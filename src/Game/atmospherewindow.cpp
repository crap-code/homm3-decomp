#include "atmospherewindow.h"

#include "atmosphere.h"
#include "language.h"
#include "optionparts.h"

namespace {

const i32 WINDOW_HEIGHT = 489;
const i32 UPPER_SECTION = 55;
const i32 FIRST_ROW = 84;
const i32 SPELL_SECTION = 176;
const i32 FIRST_SPELL_ROW = 205;

struct TGroupText {
    const char* name;
    const char* help;
};

// In the order of atmosphere::EGroup: down the left column, and then the spells.
const TGroupText g_groups[atmosphere::GROUP_COUNT] = {
    { HOMM3_CODE("options.atmosphere.hour"), HOMM3_CODE("options.atmosphere.hour.help") },
    { HOMM3_CODE("options.atmosphere.shadows"), HOMM3_CODE("options.atmosphere.shadows.help") },
    { HOMM3_CODE("options.atmosphere.blur"), HOMM3_CODE("options.atmosphere.blur.help") },
    { HOMM3_CODE("options.atmosphere.lights"), HOMM3_CODE("options.atmosphere.lights.help") },
    { HOMM3_CODE("options.atmosphere.weather"), HOMM3_CODE("options.atmosphere.weather.help") },
    { HOMM3_CODE("options.atmosphere.pictures"), HOMM3_CODE("options.atmosphere.pictures.help") },
    { HOMM3_CODE("options.atmosphere.spell_light"), HOMM3_CODE("options.atmosphere.spell_light.help") },
    { HOMM3_CODE("options.atmosphere.impact"), HOMM3_CODE("options.atmosphere.impact.help") }
};

struct TPlaceText {
    EAtmosphereView place;
    const char* name;
    const char* help;
};

const TPlaceText g_places[] = {
    { ATMOSPHERE_MAP, HOMM3_CODE("options.atmosphere.map"), HOMM3_CODE("options.atmosphere.map.help") },
    { ATMOSPHERE_TOWN, HOMM3_CODE("options.atmosphere.towns"), HOMM3_CODE("options.atmosphere.towns.help") },
    { ATMOSPHERE_BATTLE, HOMM3_CODE("options.atmosphere.battles"),
      HOMM3_CODE("options.atmosphere.battles.help") }
};
const i32 PLACE_COUNT = sizeof(g_places) / sizeof(g_places[0]);

// The pictures of spells are the original's or the new ones.
i32 choicesOf(i32 group)
{
    return group == atmosphere::GROUP_SPELL_PICTURES ? 2 : atmosphere::LEVEL_COUNT;
}

}

TAtmosphereWindow::TAtmosphereWindow() : TOptionWindow(WINDOW_HEIGHT)
{
    atmosphere::ReadSettings();
    addBackground(language::Tr("options.atmosphere"));
    addUprightLine(UPPER_SECTION);
    addSection(LEFT, UPPER_SECTION, COLUMN_WIDTH, language::Tr("options.atmosphere.strength"));
    addSection(RIGHT, UPPER_SECTION, COLUMN_WIDTH, language::Tr("options.atmosphere.places"));
    addSection(RIGHT, SPELL_SECTION, COLUMN_WIDTH, language::Tr("options.atmosphere.spells"));
    const char* const levels[atmosphere::LEVEL_COUNT] = { language::Tr("options.off"), "1", "2",
                                                          "3" };
    const char* const pictures[] = { language::Tr("options.atmosphere.pictures.original"),
                                     language::Tr("options.atmosphere.pictures.new") };
    const i32 pictureWidths[] = { 110, 78 };
    for (i32 group = 0; group < atmosphere::GROUP_COUNT; ++group) {
        const bool pictured = group == atmosphere::GROUP_SPELL_PICTURES;
        const i32 row = group - atmosphere::GROUP_SPELL_PICTURES;
        addGroup(row < 0 ? LEFT : RIGHT,
                 row < 0 ? FIRST_ROW + group * GROUP_STEP : FIRST_SPELL_ROW + row * GROUP_STEP,
                 language::Tr(g_groups[group].name), GROUP_FIRST_ID + group * GROUP_IDS,
                 pictured ? pictures : levels, choicesOf(group), pictured ? pictureWidths : NULL);
    }
    for (i32 i = 0; i < PLACE_COUNT; ++i)
        addCheck(RIGHT, FIRST_ROW + i * CHECK_STEP, PLACE_FIRST_ID + i, language::Tr(g_places[i].name));
    addButtons(0, NULL, 0);
    addAll();
}

void TAtmosphereWindow::showAll()
{
    for (i32 group = 0; group < atmosphere::GROUP_COUNT; ++group)
        showRow(GROUP_FIRST_ID + group * GROUP_IDS, choicesOf(group),
                atmosphere::Level(static_cast<atmosphere::EGroup>(group)));
    for (i32 i = 0; i < PLACE_COUNT; ++i)
        showCheck(PLACE_FIRST_ID + i, atmosphere::In(g_places[i].place));
}

bool TAtmosphereWindow::choose(i32 id)
{
    if (id == DEFAULT_ID) {
        atmosphere::SetDefault();
        return true;
    }
    if (isSilent(id)) {
        const EAtmosphereView place = g_places[id - PLACE_FIRST_ID].place;
        atmosphere::SetIn(place, !atmosphere::In(place));
        return true;
    }
    const i32 group = (id - GROUP_FIRST_ID) / GROUP_IDS;
    const i32 level = (id - GROUP_FIRST_ID) % GROUP_IDS;
    if (id < GROUP_FIRST_ID || group >= atmosphere::GROUP_COUNT || level >= choicesOf(group))
        return false;
    atmosphere::SetLevel(static_cast<atmosphere::EGroup>(group), level);
    return true;
}

const char* TAtmosphereWindow::helpOf(i32 id) const
{
    if (id == DEFAULT_ID)
        return language::Tr("options.default.help");
    if (isSilent(id))
        return language::Tr(g_places[id - PLACE_FIRST_ID].help);
    const i32 group = (id - GROUP_FIRST_ID) / GROUP_IDS;
    return id >= GROUP_FIRST_ID && group < atmosphere::GROUP_COUNT
        ? language::Tr(g_groups[group].help) : NULL;
}

bool TAtmosphereWindow::isSilent(i32 id) const
{
    return id >= PLACE_FIRST_ID && id < PLACE_FIRST_ID + PLACE_COUNT;
}
