#include "atmospherewindow.h"

#include "atmosphere.h"
#include "language.h"

namespace {

const i32 WINDOW_HEIGHT = 364;
const i32 SECTION = 55;
const i32 FIRST_GROUP = 84;
const i32 ROWS = 3;

struct TGroupText {
    const char* name;
    const char* help;
};

// In the order of atmosphere::EGroup, down the left column and then the right.
const TGroupText g_groups[atmosphere::GROUP_COUNT] = {
    { HOMM3_CODE("options.atmosphere.hour"), HOMM3_CODE("options.atmosphere.hour.help") },
    { HOMM3_CODE("options.atmosphere.shadows"), HOMM3_CODE("options.atmosphere.shadows.help") },
    { HOMM3_CODE("options.atmosphere.blur"), HOMM3_CODE("options.atmosphere.blur.help") },
    { HOMM3_CODE("options.atmosphere.lights"), HOMM3_CODE("options.atmosphere.lights.help") },
    { HOMM3_CODE("options.atmosphere.weather"), HOMM3_CODE("options.atmosphere.weather.help") },
    { HOMM3_CODE("options.atmosphere.spells"), HOMM3_CODE("options.atmosphere.spells.help") }
};

}

TAtmosphereWindow::TAtmosphereWindow() : TOptionWindow(WINDOW_HEIGHT)
{
    atmosphere::ReadSettings();
    addBackground(language::Tr("options.atmosphere"));
    addSection(LEFT, SECTION, RIGHT + COLUMN_WIDTH - LEFT,
               language::Tr("options.atmosphere.strength"));
    const char* const levels[atmosphere::LEVEL_COUNT] = { language::Tr("options.off"), "1", "2",
                                                          "3" };
    for (i32 group = 0; group < atmosphere::GROUP_COUNT; ++group)
        addGroup(group < ROWS ? LEFT : RIGHT, FIRST_GROUP + group % ROWS * GROUP_STEP,
                 language::Tr(g_groups[group].name), GROUP_FIRST_ID + group * GROUP_IDS, levels,
                 atmosphere::LEVEL_COUNT);
    addButtons(0, NULL, 0);
    addAll();
}

void TAtmosphereWindow::showAll()
{
    for (i32 group = 0; group < atmosphere::GROUP_COUNT; ++group)
        showRow(GROUP_FIRST_ID + group * GROUP_IDS, atmosphere::LEVEL_COUNT,
                atmosphere::Level(static_cast<atmosphere::EGroup>(group)));
}

bool TAtmosphereWindow::choose(i32 id)
{
    if (id == DEFAULT_ID) {
        atmosphere::SetPreset(atmosphere::LEVEL_NORMAL);
        return true;
    }
    const i32 group = (id - GROUP_FIRST_ID) / GROUP_IDS;
    const i32 level = (id - GROUP_FIRST_ID) % GROUP_IDS;
    if (id < GROUP_FIRST_ID || group >= atmosphere::GROUP_COUNT || level >= atmosphere::LEVEL_COUNT)
        return false;
    atmosphere::SetLevel(static_cast<atmosphere::EGroup>(group), level);
    return true;
}

const char* TAtmosphereWindow::helpOf(i32 id) const
{
    if (id == DEFAULT_ID)
        return language::Tr("options.default.help");
    const i32 group = (id - GROUP_FIRST_ID) / GROUP_IDS;
    return id >= GROUP_FIRST_ID && group < atmosphere::GROUP_COUNT
        ? language::Tr(g_groups[group].help) : NULL;
}
