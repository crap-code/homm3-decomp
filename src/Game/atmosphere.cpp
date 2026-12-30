#include "atmosphere.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "Platform/File.h"
#include "Platform/Overlay.h"

#include "additions.h"
#include "adventuremapwindow.h"
#include "advmgr.h"
#include "backdrop.h"
#include "battlelight.h"
#include "cleartext.h"
#include "dayhour.h"
#include "cmbtmgr.h"
#include "combatcontrolsubwindow.h"
#include "combatwindow.h"
#include "lightbatch.h"
#include "maplight.h"
#include "palette.h"
#include "particles.h"
#include "screen.h"
#include "smackmgr.h"
#include "townlight.h"
#include "townmgr.h"
#include "window.h"
#include "wingraph.h"
#include "winmgr.h"

namespace atmosphere {

namespace {

const char FILE_NAME[] = ".\\atmosphere.ini";

const AtmosphereConfig DEFAULTS = {
    1, 0.20f, 0.8f, 1, 1, 0.8f,
    1.3f, 1.5f, 0.55f, 0.32f, 0.62f, 0.35f, 0.14f, 1, 1, 1, 0.46f, 0.8f, 1, 0.7f, 33, 6,
    1, 0.45f, 1.3f, 0.30f, 0.10f, 1, 1,
    0, 0.35f, 1.3f, 0.08f
};

struct TSetting {
    const char* name;
    float AtmosphereConfig::*value;
    float largest;
    const char* note;
};

const TSetting g_settings[] = {
    { "grade", &AtmosphereConfig::grade, 2, "cool shadows and warm lights, on the map and in towns" },
    { "vignette", &AtmosphereConfig::vignette, 1, "how dark the corners are" },
    { "soft_edges", &AtmosphereConfig::softEdges, 1, "out of focus at the top and the bottom, in towns and behind a battle" },
    { "particles", &AtmosphereConfig::particles, 3, "how many embers and motes, on the map and in towns" },
    { "dim_screen", &AtmosphereConfig::dimScreen, 1, "how much of the dark goes away on a dim display" },
    { "day_cycle", &AtmosphereConfig::dayCycle, 1, "the hour follows the heroes' movement; 0 for a fixed evening" },
    { "battle_grade", &AtmosphereConfig::battleGrade, 2, "cool shadows and warm lights in battles" },
    { "battle_particles", &AtmosphereConfig::battleParticles, 3, "how many embers and flakes in battles" },
    { "battle_shadow", &AtmosphereConfig::battleShadow, 0.9f, "darkness of the stacks' shadows" },
    { "shadow_height", &AtmosphereConfig::shadowHeight, 1, "their length for each pixel of height" },
    { "shadow_lean", &AtmosphereConfig::shadowLean, 2, "and how far they lean to the side" },
    { "contact_shadow", &AtmosphereConfig::contactShadow, 0.9f, "darkness under the feet" },
    { "row_tint", &AtmosphereConfig::rowTint, 0.6f, "haze over the back rows" },
    { "spell_light", &AtmosphereConfig::spellLight, 1, "glow, rims and swinging shadows" },
    { "lightning", &AtmosphereConfig::lightning, 1, "0 plays the original's bolts" },
    { "spells", &AtmosphereConfig::spells, 1, "0 plays the original's fire, ice, missiles and stones" },
    { "strike_dim", &AtmosphereConfig::strikeDim, 0.9f, "how dark it gets around a struck stack" },
    { "battle_hour", &AtmosphereConfig::battleHour, 1, "how much of the hour reaches battles" },
    { "battle_light", &AtmosphereConfig::battleLight, 2, "torches of a besieged town, and lava" },
    { "battle_rays", &AtmosphereConfig::battleRays, 2, "beams of the sun or the moon in battles" },
    { "hit_stop", &AtmosphereConfig::hitStop, 200, "milliseconds that a blow stands still" },
    { "shake", &AtmosphereConfig::shake, 24, "pixels" },
    { "map_soft_edges", &AtmosphereConfig::mapSoftEdges, 1, "the same on the map" },
    { "map_shadow", &AtmosphereConfig::mapShadow, 0.9f, "darkness of the objects' shadows" },
    { "map_light", &AtmosphereConfig::mapLight, 2, "light at fires, lava, mines and towns" },
    { "map_dusk", &AtmosphereConfig::mapDusk, 1, "evening over the map, if day_cycle is 0" },
    { "map_clouds", &AtmosphereConfig::mapClouds, 0.5f, "darkness of the shadows of clouds" },
    { "map_water", &AtmosphereConfig::mapWater, 2, "waves, depth, glitter and foam" },
    { "map_smoke", &AtmosphereConfig::mapSmoke, 2, "volcanoes and the edge of the unknown" },
    { "town_parallax", &AtmosphereConfig::townParallax, 2, "how far the buildings follow the pointer" },
    { "town_dusk", &AtmosphereConfig::townDusk, 1, "evening over the town, if day_cycle is 0" },
    { "town_light", &AtmosphereConfig::townLight, 2, "windows and torches" },
    { "town_rays", &AtmosphereConfig::townRays, 0.5f, "beams of the sun" }
};

// The strengths of a group at the lowest and the highest level. In the middle
// they are the DEFAULTS, and off they are 0.
struct TGroupSetting {
    EGroup group;
    float AtmosphereConfig::*value;
    float subtle;
    float vivid;
};

const TGroupSetting g_groupSettings[] = {
    { GROUP_HOUR, &AtmosphereConfig::grade, 0.5f, 1.5f },
    { GROUP_HOUR, &AtmosphereConfig::vignette, 0.10f, 0.32f },
    { GROUP_HOUR, &AtmosphereConfig::dayCycle, 0.4f, 1 },
    { GROUP_HOUR, &AtmosphereConfig::battleGrade, 0.6f, 1.8f },
    { GROUP_HOUR, &AtmosphereConfig::battleHour, 0.4f, 1 },
    { GROUP_HOUR, &AtmosphereConfig::mapDusk, 0.15f, 0.42f },
    { GROUP_HOUR, &AtmosphereConfig::townDusk, 0.18f, 0.50f },
    { GROUP_SHADOWS, &AtmosphereConfig::battleShadow, 0.40f, 0.68f },
    { GROUP_SHADOWS, &AtmosphereConfig::contactShadow, 0.28f, 0.45f },
    { GROUP_SHADOWS, &AtmosphereConfig::rowTint, 0.07f, 0.22f },
    { GROUP_SHADOWS, &AtmosphereConfig::mapShadow, 0.35f, 0.58f },
    { GROUP_BLUR, &AtmosphereConfig::softEdges, 0.3f, 1 },
    { GROUP_BLUR, &AtmosphereConfig::mapSoftEdges, 0.3f, 1 },
    { GROUP_LIGHTS, &AtmosphereConfig::battleLight, 0.6f, 1.7f },
    { GROUP_LIGHTS, &AtmosphereConfig::battleRays, 0.35f, 1.25f },
    { GROUP_LIGHTS, &AtmosphereConfig::mapLight, 0.8f, 1.8f },
    { GROUP_LIGHTS, &AtmosphereConfig::townLight, 0.8f, 1.8f },
    { GROUP_LIGHTS, &AtmosphereConfig::townRays, 0.04f, 0.15f },
    { GROUP_WEATHER, &AtmosphereConfig::particles, 0.5f, 2 },
    { GROUP_WEATHER, &AtmosphereConfig::battleParticles, 0.7f, 2.5f },
    { GROUP_WEATHER, &AtmosphereConfig::mapClouds, 0.06f, 0.18f },
    { GROUP_WEATHER, &AtmosphereConfig::mapWater, 0.6f, 1.6f },
    { GROUP_WEATHER, &AtmosphereConfig::mapSmoke, 0.6f, 1.6f },
    { GROUP_SPELLS, &AtmosphereConfig::spellLight, 0.7f, 1 },
    { GROUP_SPELLS, &AtmosphereConfig::lightning, 1, 1 },
    { GROUP_SPELLS, &AtmosphereConfig::spells, 1, 1 },
    { GROUP_SPELLS, &AtmosphereConfig::strikeDim, 0.25f, 0.60f },
    { GROUP_SPELLS, &AtmosphereConfig::hitStop, 0, 50 },
    { GROUP_SPELLS, &AtmosphereConfig::shake, 2, 9 }
};

float strengthAt(const TGroupSetting& setting, i32 level)
{
    switch (level) {
    case LEVEL_SUBTLE: return setting.subtle;
    case LEVEL_NORMAL: return DEFAULTS.*setting.value;
    case LEVEL_VIVID: return setting.vivid;
    default: return 0;
    }
}

void setLevel(EGroup group, i32 level)
{
    for (const TGroupSetting& setting : g_groupSettings)
        if (setting.group == group)
            config.*setting.value = strengthAt(setting, level);
}

void writeFile()
{
    FILE* const file = platform::openFile(FILE_NAME, "w");
    if (!file)
        return;
    fprintf(file, "; The light, depth and weather of \"Atmosphere\" in More Options.\n"
                  "; 0 turns an effect off. Read again with every new screen; remove the\n"
                  "; file to begin anew.\n");
    for (const TSetting& setting : g_settings)
        fprintf(file, "%-16s = %-6g ; %s, up to %g\n", setting.name,
                static_cast<double>(config.*setting.value), setting.note,
                static_cast<double>(setting.largest));
    fclose(file);
}

// A file of before the rays has the other lights only: they get the level of
// those, and the player's choice stays what it was.
void addRays(AtmosphereConfig& read)
{
    for (i32 level = LEVEL_OFF; level < LEVEL_COUNT; ++level) {
        bool same = true;
        float rays = 0;
        for (const TGroupSetting& setting : g_groupSettings) {
            if (setting.group != GROUP_LIGHTS)
                continue;
            if (setting.value == &AtmosphereConfig::battleRays)
                rays = strengthAt(setting, level);
            else if (fabs(read.*setting.value - strengthAt(setting, level)) > 0.0005)
                same = false;
        }
        if (same)
            read.battleRays = rays;
    }
}

void readFile()
{
    // Opening a file may show the last picture: the strengths change at once.
    AtmosphereConfig read = DEFAULTS;
    FILE* const file = platform::openFile(FILE_NAME, "r");
    if (!file) {
        config = read;
        writeFile();
        return;
    }
    bool hasRays = false;
    char line[256];
    while (fgets(line, sizeof(line), file)) {
        char name[64];
        float value;
        if (sscanf(line, " %63[a-z_] = %f", name, &value) != 2 || !(value >= 0))
            continue;
        for (const TSetting& setting : g_settings) {
            if (strcmp(setting.name, name))
                continue;
            read.*setting.value = std::min(value, setting.largest);
            hasRays = hasRays || setting.value == &AtmosphereConfig::battleRays;
        }
    }
    fclose(file);
    if (!hasRays)
        addRays(read);
    config = read;
}

const i32 MOST_COVERS = 12;

// The painter may be called at any time, in the middle of the game's work. It
// has all it needs from here, as it was when the screen was last shown.
struct TShown {
    EAtmosphereView view;
    bool dark;               // a large window dims what is behind it
    i32 covers;
    RECT cover[MOST_COVERS];
};
TShown g_shown;
bool g_fading = false;
// The display was black: what shines comes up again, slowly.
bool g_wasBlack = false;
// The motes in the air are of other settings.
bool g_clearsAir = false;

// Which place the game's buffer has, and which the display. NONE is any other
// picture: a hall, a film, the loading, black.
EAtmosphereView g_buffer = ATMOSPHERE_NONE;
EAtmosphereView g_display = ATMOSPHERE_NONE;
// A small window that has drawn itself, but is not in the list.
const heroWindow* g_unlisted = NULL;
const heroWindow* g_closing = NULL;
// What the buffer had before a window that saved it.
struct TSaved {
    const heroWindow* window;
    EAtmosphereView buffer;
};
std::vector<TSaved> g_saved;
// Pictures that closed windows left on the display.
std::vector<RECT> g_left;

class TAtmosphere : public platform::Overlay {
public:
    TAtmosphere() : m_view(ATMOSPHERE_NONE), m_strength(0), m_light(0), m_dark(1), m_last(0) {}

    i32 period() override;
    void makeTextures(platform::OverlayPainter& painter) override { MakeLightTextures(painter); }
    bool displaces() override;
    void displace(u16* pixels, i32 width, i32 height) override;
    void paint(platform::OverlayPainter& painter) override;

private:
    RECT area() const;
    void soften(platform::OverlayPainter& painter, const RECT& area) const;
    void grade(const RECT& area);

    TLightBatch m_batch;
    TParticles m_particles;
    EAtmosphereView m_view;
    // Of what makes the picture brighter. What makes it darker is always whole,
    // so that a screen comes out of the black in the tone that it keeps.
    float m_strength;
    // Of glows, clouds and particles, which stay out of the backdrop.
    float m_light;
    float m_dark;
    u32 m_last;
};

// It holds arrays of a fixed size, too large to be there while it is off.
std::unique_ptr<TAtmosphere> g_overlay;

i32 TAtmosphere::period()
{
    if (g_shown.view == ATMOSPHERE_NONE)
        return 0;
    if (g_shown.view == ATMOSPHERE_BATTLE && battle_light::Busy(platform::overlayClock()))
        return 16;
    return 33;
}

bool TAtmosphere::displaces()
{
    return g_shown.view == ATMOSPHERE_BATTLE && !g_shown.covers && !g_fading
        && battle_light::Shakes(platform::overlayClock());
}

void TAtmosphere::displace(u16* pixels, i32 width, i32)
{
    battle_light::Displace(pixels, width, platform::overlayClock());
}

// The part of the screen that is a place and not a panel.
RECT TAtmosphere::area() const
{
    const i32 margin = screenMargin();
    RECT area = { margin, 0, margin + SCREEN_WIDTH, COMBAT_AREA_HEIGHT };
    if (m_view == ATMOSPHERE_MAP) {
        area.left = margin + mapViewLeft();
        area.right = margin + mapViewRight();
        area.top = ADVENTURE_VIEW_TOP;
        area.bottom = ADVENTURE_VIEW_BOTTOM;
    } else if (m_view == ATMOSPHERE_TOWN) {
        area.bottom = TOWN_VIEW_HEIGHT;
    }
    return area;
}

// How much of the evening and of the dark corners is left. A dim display is dark
// enough by itself:
//
//     light of the display   0 .. 0.1    0.35    0.6 .. 1
//     left                     0         0.5       1
float darkness()
{
    if (config.dimScreen <= 0)
        return 1;
    const float DIM = 0.1f;
    const float BRIGHT = 0.6f;
    const float light = (platform::displayBrightness() - DIM) / (BRIGHT - DIM);
    return 1 - config.dimScreen * (1 - std::clamp(light, 0.0f, 1.0f));
}

// Out of focus at the top and the bottom, as a small thing is close by. It
// replaces the picture there, so it comes before every light.
void TAtmosphere::soften(platform::OverlayPainter& painter, const RECT& area) const
{
    // In a battle only the ground is (battle_light::ShadeGround): the heroes'
    // heads and the archers in the towers reach up there.
    const float soft = m_view == ATMOSPHERE_BATTLE ? 0
        : m_view == ATMOSPHERE_MAP ? config.mapSoftEdges : config.softEdges;
    if (soft > 0) {
        // Two steps, so that it ends without a line to be seen.
        const float middle = soft * 0.5f;
        const i32 edge = (area.bottom - area.top) / 18;
        const RECT above[] = { { area.left, area.top, area.right, area.top + edge },
                               { area.left, area.top + edge, area.right, area.top + 2 * edge } };
        const RECT below[] = { { area.left, area.bottom - 2 * edge, area.right, area.bottom - edge },
                               { area.left, area.bottom - edge, area.right, area.bottom } };
        painter.blur(above[0], soft, middle);
        painter.blur(above[1], middle, 0);
        painter.blur(below[0], 0, middle);
        painter.blur(below[1], middle, soft);
    }
}

// Highlights gain more from a factor and shadows more from a sum:
//
//     red    x 1.08  + 0
//     blue   x 0.99  + 9
void TAtmosphere::grade(const RECT& area)
{
    const float left = static_cast<float>(area.left - screenMargin());
    const float right = static_cast<float>(area.right - screenMargin());
    const float top = static_cast<float>(area.top);
    const float bottom = static_cast<float>(area.bottom);
    const float strength = m_view == ATMOSPHERE_BATTLE ? config.battleGrade : config.grade;
    if (strength > 0) {
        const auto part = [strength](float gain) {
            return static_cast<u32>(255 * (0.8f + (gain - 1) * strength) + 0.5f);
        };
        // With an alpha of 0.8 the factor is the color and 0.2 more.
        const u32 gain = part(1.08f) << 16 | part(1.04f) << 8 | part(0.985f);
        m_batch.Use(LIGHT_PLAIN, platform::overlayMultiplies);
        m_batch.Rect(left, top, right, bottom, lightColor(gain, 0.8f), lightColor(gain, 0.8f));
        m_batch.Use(LIGHT_PLAIN, platform::overlayAdds);
        const u32 cool = lightColor(0x200c58, 0.11f * strength * m_strength);
        m_batch.Rect(left, top, right, bottom, cool, cool);
    }
    if (config.vignette > 0) {
        m_batch.Use(LIGHT_VIGNETTE, platform::overlayBlends);
        const u32 dark = lightColor(0xffffff, config.vignette * m_dark);
        m_batch.Rect(left, top, right, bottom, dark, dark);
    }
}

void TAtmosphere::paint(platform::OverlayPainter& painter)
{
    const u32 now = platform::overlayClock();
    float passed = static_cast<float>(now - m_last) / 1000;
    // After a pause the particles go on where they were.
    const float seconds = std::min<float>(passed, 0.1f);
    m_last = now;
    const bool begins = m_view != g_shown.view || g_wasBlack;
    if (g_clearsAir)
        m_particles.Clear();
    g_clearsAir = false;
    if (begins) {
        g_wasBlack = false;
        // Nothing was lit since, and the light begins now.
        passed = 0;
        m_view = g_shown.view;
        m_strength = m_light = 0;
        m_dark = darkness();
        m_particles.Clear();
    }
    if (m_view == ATMOSPHERE_NONE)
        return;
    const auto follow = [passed](float& strength, bool on) {
        strength = on ? std::min<float>(1.0f, strength + passed * 5)
                      : std::max<float>(0.0f, strength - passed * 10);
    };
    follow(m_strength, !g_fading);
    follow(m_light, !g_fading && !g_shown.dark);

    // Slowly, as the light of the display changes by itself.
    m_dark += (darkness() - m_dark) * std::min<float>(1.0f, passed * 2);

    day_hour::Follow(passed, begins);

    const RECT view = area();
    painter.clip(view);
    soften(painter, view);
    m_batch.Begin(painter, static_cast<float>(screenMargin()));
    if (m_view == ATMOSPHERE_MAP)
        map_light::PaintDusk(m_batch, m_dark);
    else if (m_view == ATMOSPHERE_TOWN)
        town_light::PaintDusk(m_batch, m_dark);
    else
        battle_light::PaintDusk(m_batch, m_dark);
    grade(view);
    m_particles.Update(seconds);
    float shiftX = 0;
    float shiftY = 0;
    if (m_view == ATMOSPHERE_BATTLE) {
        battle_light::Emit(m_particles, seconds, now);
        battle_light::Shake(now, shiftX, shiftY);
    } else if (m_view == ATMOSPHERE_MAP) {
        map_light::Emit(m_particles, seconds);
        map_light::Paint(m_batch, m_light, now);
    } else if (m_view == ATMOSPHERE_TOWN) {
        town_light::Emit(m_particles, seconds);
        town_light::Paint(m_batch, m_light, now);
        town_light::ParticleShift(shiftX, shiftY);
    }
    m_particles.Draw(m_batch, shiftX, shiftY, m_light);
    if (m_view == ATMOSPHERE_BATTLE)
        battle_light::Paint(m_batch, m_light, now);
    m_batch.Flush();
    clear_text::ShowAgain(painter, displaces());
    if (g_shown.covers)
        painter.pictureAgain(g_shown.cover, g_shown.covers);
}

EAtmosphereView viewOf(const heroWindow* window)
{
    if (gpCombatManager && window == gpCombatManager->mainWindow)
        return ATMOSPHERE_BATTLE;
    if (gpTownManager && window == gpTownManager->townWindow)
        return ATMOSPHERE_TOWN;
    if (gpAdvManager && window == gpAdvManager->advWindow)
        return ATMOSPHERE_MAP;
    return ATMOSPHERE_NONE;
}

// The choice of a place for a spell fills the screen and draws nothing. It has
// the margins of the map below it; BACKDROP alone does not tell, as the exchange
// between two heroes has it too, and that one covers the map.
bool coversAll(const heroWindow& window)
{
    return window.IsFullScreen() && !(window.type & heroWindow::WIDE_MAP);
}

RECT rectOf(const heroWindow& window)
{
    const RECT rect = { window.x, window.y, window.x + window.width, window.y + window.height };
    return rect;
}

bool contains(const RECT& outer, const RECT& inner)
{
    return outer.left <= inner.left && outer.top <= inner.top && outer.right >= inner.right
        && outer.bottom >= inner.bottom;
}

void addCover(TShown& shown, i32 x, i32 y, i32 width, i32 height)
{
    const i32 left = std::max(0, x + screenMargin());
    const i32 right = std::min(canvasWidth(), x + width + screenMargin());
    const i32 top = std::max(0, y);
    const i32 bottom = std::min(static_cast<i32>(SCREEN_HEIGHT), y + height);
    if (shown.covers == MOST_COVERS || left >= right || top >= bottom)
        return;
    const RECT cover = { left, top, right, bottom };
    shown.cover[shown.covers++] = cover;
}

void addCover(TShown& shown, const RECT& rect)
{
    addCover(shown, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top);
}

}

AtmosphereConfig config = DEFAULTS;

void ReadSettings()
{
    readFile();
}

i32 Level(EGroup group)
{
    for (i32 level = LEVEL_OFF; level < LEVEL_COUNT; ++level) {
        bool same = true;
        // The file has the digits that a player would write.
        for (const TGroupSetting& setting : g_groupSettings)
            if (setting.group == group
                && fabs(config.*setting.value - strengthAt(setting, level)) > 0.0005)
                same = false;
        if (same)
            return level;
    }
    return LEVEL_OTHER;
}

i32 Preset()
{
    const i32 level = Level(GROUP_HOUR);
    for (i32 group = 0; group < GROUP_COUNT; ++group)
        if (Level(static_cast<EGroup>(group)) != level)
            return LEVEL_OTHER;
    return level;
}

void SetLevel(EGroup group, i32 level)
{
    setLevel(group, level);
    writeFile();
    Changed();
}

void SetPreset(i32 level)
{
    for (i32 group = 0; group < GROUP_COUNT; ++group)
        setLevel(static_cast<EGroup>(group), level);
    writeFile();
    Changed();
}

bool On()
{
    return gAdditions.atmosphere != 0;
}

EAtmosphereView View()
{
    return g_shown.view;
}

void SceneDrawn(EAtmosphereView view)
{
    g_buffer = view;
}

void WindowDrawn(const heroWindow& window, bool opened)
{
    // An open place is drawn by itself, and its window adds only the panels.
    const bool isPlace = viewOf(&window) != ATMOSPHERE_NONE;
    if (isPlace ? !opened : coversAll(window))
        g_buffer = ATMOSPHERE_NONE;
    else if (!opened && !window.IsFullScreen())
        g_unlisted = &window;
}

void WindowOpens(const heroWindow& window)
{
    const TSaved saved = { &window, g_buffer };
    if (window.IsFullScreen() && window.type & heroWindow::SAVEBACK)
        g_saved.push_back(saved);
}

void WindowOpened()
{
    g_unlisted = NULL;
}

void WindowCloses(const heroWindow& window)
{
    g_closing = &window;
    for (size_t i = g_saved.size(); i-- > 0;) {
        if (g_saved[i].window != &window)
            continue;
        g_buffer = g_saved[i].buffer;
        g_saved.erase(g_saved.begin() + static_cast<ptrdiff_t>(i));
    }
    if (!window.IsFullScreen() && !(window.type & heroWindow::SAVEBACK))
        g_left.push_back(rectOf(window));
}

void WindowClosed()
{
    g_closing = NULL;
}

void WindowDeleted(const heroWindow& window)
{
    if (g_unlisted == &window)
        g_unlisted = NULL;
    for (size_t i = g_saved.size(); i-- > 0;)
        if (g_saved[i].window == &window)
            g_saved.erase(g_saved.begin() + static_cast<ptrdiff_t>(i));
}

void ScreenShown(const RECT& area)
{
    if (!gpWindowManager)
        return;
    // The old picture goes dark, with the light that it had.
    if (g_fading)
        return;
    // What a closed window left is drawn over.
    for (size_t i = g_left.size(); i-- > 0;)
        if (contains(area, g_left[i]))
            g_left.erase(g_left.begin() + static_cast<ptrdiff_t>(i));

    TShown shown = TShown();
    if (g_unlisted)
        addCover(shown, rectOf(*g_unlisted));
    for (const RECT& left : g_left)
        addCover(shown, left);
    EAtmosphereView open = ATMOSPHERE_NONE;
    for (const heroWindow* w = gpWindowManager->GetTopWindow(); w; w = w->prevWindow) {
        if (w == g_closing)
            continue;
        open = viewOf(w);
        if (open != ATMOSPHERE_NONE || coversAll(*w))
            break;
        if (!w->IsFullScreen())
            addCover(shown, rectOf(*w));
    }
    // A film fills the screen without a window.
    if (VideoPlaying() && !shown.covers)
        g_buffer = g_display = ATMOSPHERE_NONE;
    // A small part of the new picture, as a text, leaves the old one there.
    const i32 LARGE = SCREEN_WIDTH * SCREEN_HEIGHT / 2;
    if ((area.right - area.left) * (area.bottom - area.top) >= LARGE)
        g_display = g_buffer == open ? open : ATMOSPHERE_NONE;

    if (!On()) {
        platform::setOverlay(NULL);
        g_overlay.reset();
        g_shown = TShown();
        return;
    }
    shown.view = g_display;
    shown.dark = BackdropShown();
    map_light::ScreenShown();
    if (shown.view == ATMOSPHERE_BATTLE && gpCombatManager->mainWindow) {
        // Panels with numbers lie on the battlefield.
        const TCombatWindow& window = *gpCombatManager->mainWindow;
        for (const auto& panel : window.m_heroSubWindows)
            if (panel && panel->IsShown())
                addCover(shown, panel->X, panel->Y, panel->Width, panel->Height);
        for (const auto& panel : window.m_creatureSubWindows)
            if (panel && panel->IsShown())
                addCover(shown, panel->X, panel->Y, panel->Width, panel->Height);
    }
    const bool another = shown.view != ATMOSPHERE_NONE && shown.view != g_shown.view;
    g_shown = shown;
    if (another)
        readFile();
    day_hour::ScreenShown();
    if (!g_overlay)
        g_overlay.reset(new TAtmosphere());
    platform::setOverlay(g_overlay.get());
}

void FadesOut()
{
    g_fading = true;
}

void FadedOut(bool bufferIsKept)
{
    g_fading = false;
    g_wasBlack = true;
    g_shown = TShown();
    g_display = ATMOSPHERE_NONE;
    g_left.clear();
    if (!bufferIsKept)
        g_buffer = ATMOSPHERE_NONE;
}

void Changed()
{
    g_clearsAir = true;
    if (gpCombatManager) {
        // The haze is in the kept background.
        gpCombatManager->bBackgroundDrawn = 0;
    }
}

float Chance()
{
    static u32 seed = 0x9e3779b9;
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed >> 8) / 16777216.0f;
}

float Between(float low, float high)
{
    return low + (high - low) * Chance();
}

void BlendPalette(u16* palette, u16 over, u32 strength)
{
    for (i32 i = 0; i < PALETTE_COLOR_COUNT; ++i)
        palette[i] = Blend(palette[i], over, strength);
}

}
