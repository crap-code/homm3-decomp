#include "hintline.h"

#include "additions.h"
#include "adventuremapwindow.h"
#include "advmgr.h"
#include "cmbtmgr.h"
#include "combatwindow.h"
#include "font.h"
#include "game.h"
#include "hero.h"
#include "kbwin.h"
#include "language.h"
#include "spellbookwindow.h"
#include "swapmgr.h"
#include "textntry.h"
#include "textwdgt.h"
#include "town.h"
#include "townmgr.h"
#include "viewwrld.h"
#include "window.h"
#include "winmgr.h"

#include <algorithm>
#include <iterator>
#include <vector>

namespace hint_line {

namespace {

using platform::Button;

struct THint {
    Button button;
    const char* text;
};

const THint g_map[] = {
    { Button::Side, HOMM3_CODE("hint.spells") },
    { Button::ZR, HOMM3_CODE("hint.move") },
    { Button::L, HOMM3_CODE("hint.heroes") },
    { Button::R, HOMM3_CODE("hint.towns") },
    { Button::Select, HOMM3_CODE("hint.world") },
    { Button::Start, HOMM3_CODE("hint.options") }
};
const THint g_world[] = {
    { Button::L, HOMM3_CODE("hint.zoom_out") },
    { Button::R, HOMM3_CODE("hint.zoom_in") },
    { Button::Top, HOMM3_CODE("hint.other_level") },
    { Button::Start, HOMM3_CODE("hint.puzzle") },
    { Button::Back, HOMM3_CODE("hint.close") }
};
const THint g_town[] = {
    { Button::Side, HOMM3_CODE("hint.recruit") },
    { Button::L, HOMM3_CODE("hint.previous_town") },
    { Button::R, HOMM3_CODE("hint.next_town") },
    { Button::ZL, HOMM3_CODE("hint.info") },
    { Button::Back, HOMM3_CODE("hint.leave") }
};
const THint g_hero[] = {
    { Button::L, HOMM3_CODE("hint.previous_hero") },
    { Button::R, HOMM3_CODE("hint.next_hero") },
    { Button::ZL, HOMM3_CODE("hint.info") },
    { Button::Back, HOMM3_CODE("hint.close") }
};
const THint g_overview[] = {
    { Button::L, HOMM3_CODE("hint.heroes") },
    { Button::R, HOMM3_CODE("hint.towns") },
    { Button::ZL, HOMM3_CODE("hint.info") },
    { Button::Back, HOMM3_CODE("hint.close") }
};
const THint g_battle[] = {
    { Button::Side, HOMM3_CODE("hint.spells") },
    { Button::L, HOMM3_CODE("hint.wait") },
    { Button::R, HOMM3_CODE("hint.defend") },
    { Button::ZL, HOMM3_CODE("hint.info") },
    { Button::Start, HOMM3_CODE("hint.options") }
};
const THint g_spellbook[] = {
    { Button::L, HOMM3_CODE("hint.previous_page") },
    { Button::R, HOMM3_CODE("hint.next_page") },
    { Button::Top, HOMM3_CODE("hint.other_spells") },
    { Button::Back, HOMM3_CODE("hint.close") }
};
const THint g_exchange[] = {
    { Button::L, HOMM3_CODE("hint.give_left") },
    { Button::R, HOMM3_CODE("hint.give_right") },
    { Button::Side, HOMM3_CODE("exchange.swap") },
    { Button::ZL, HOMM3_CODE("hint.info") },
    { Button::Back, HOMM3_CODE("hint.close") }
};
const THint g_castle[] = {
    { Button::L, HOMM3_CODE("hint.fewer") },
    { Button::R, HOMM3_CODE("hint.more") },
    { Button::Side, HOMM3_CODE("hint.all_or_none") },
    { Button::Use, HOMM3_CODE("hint.details") },
    { Button::Back, HOMM3_CODE("hint.close") }
};

// The game clears a line and writes it again when a button goes down or up over
// something, and as the pointer goes from one thing to the next. Hints in
// between would flash.
const u32 EMPTY_FOR = 350;  // milliseconds

// The lines of the open windows.
std::vector<const textWidget*> g_lines;

struct TSignedWidget {
    const widget* on;
    Button button;
    EHold hold;
    ESignPlace place;
    u32 shown;  // lookNow when it was drawn last
};
// Of all windows.
std::vector<TSignedWidget> g_signs;

const i32 TEXT_GAP = 4;
const i32 HINT_GAP = 12;

heroWindow* topWindow()
{
    return gpWindowManager ? gpWindowManager->GetTopWindow() : NULL;
}

// View World leaves the map's line in view below it, and has none of its own.
bool isWorldShown()
{
    return dynamic_cast<const TViewWorldWindow*>(topWindow()) != NULL;
}

EHints kindOf(const textWidget& line)
{
    return line.Hints() == MAP_HINTS && isWorldShown() ? WORLD_HINTS : line.Hints();
}

const i32 OFF = widget::WIDGET_DISABLED | widget::WIDGET_DIMMED | widget::WIDGET_DIMMED_NODRAW;

bool isOn(heroWindow* window, i32 id)
{
    const widget* const at = window ? window->GetWidget(id) : NULL;
    return at && !(at->status & OFF);
}

bool hasTownBeside(i32 step)
{
    const playerData* const player = gpGame->GetLocalPlayer();
    for (i32 i = 0; i < player->numTowns; ++i)
        if (gpTownManager->currTown && player->towns[i] == gpTownManager->currTown->id)
            return i + step >= 0 && i + step < player->numTowns;
    return false;
}

// Whether the button does something now. The game dims its own buttons for the
// same.
bool isOfUse(EHints which, Button button)
{
    const i32 step = button == Button::L ? -1 : 1;
    const bool isShoulder = button == Button::L || button == Button::R;
    switch (which) {
    case MAP_HINTS: {
        const playerData* const player = gpGame->GetLocalPlayer();
        switch (button) {
        case Button::Side: return isOn(gpAdvManager->advWindow, TAdventureMapWindow::CAST_SPELL_ID);
        case Button::ZR: return isOn(gpAdvManager->advWindow, TAdventureMapWindow::MOVE_ID);
        case Button::L: return player->numHeroes > 0;
        case Button::R: return player->numTowns > 0;
        default: return true;
        }
    }
    case WORLD_HINTS:
        if (isShoulder)
            return platform::scaleKey && platform::scaleKey(step);
        return button != Button::Top || gpGame->worldMap.GetNumLevels() > 1;
    case TOWN_HINTS:
        if (button == Button::Side)
            return gpTownManager->CanOpenCastle();
        return !isShoulder || hasTownBeside(step);
    case HERO_HINTS: return !isShoulder || HasHeroBeside(step);
    case SPELLBOOK_HINTS: {
        const TSpellbookWindow* const book = dynamic_cast<const TSpellbookWindow*>(topWindow());
        return !isShoulder || !book || book->HasPageBeside(step);
    }
    case BATTLE_HINTS: {
        heroWindow* const window = gpCombatManager->mainWindow;
        switch (button) {
        case Button::Side: return isOn(window, TCombatWindow::COMBAT_CAST_SPELL_ID);
        case Button::L: return isOn(window, TCombatWindow::COMBAT_WAIT_ID);
        case Button::R: return isOn(window, TCombatWindow::COMBAT_DEFEND_ID);
        case Button::Start: return isOn(window, TCombatWindow::COMBAT_OPTIONS_ID);
        default: return true;
        }
    }
    case EXCHANGE_HINTS: {
        const i32 action = button == Button::L ? exchange::TO_LEFT
            : button == Button::R              ? exchange::TO_RIGHT
                                               : exchange::SWAP;
        return (!isShoulder && button != Button::Side)
            || isOn(topWindow(), kSwapPanelFirst + action);
    }
    default: return true;
    }
}

// Nothing to press on the map while another player's turn goes on.
bool isPlayersMap()
{
    return gpAdvManager && gpGame && gpCurPlayer && gpCurPlayer->IsLocalHuman();
}

// Nor in a battle while the other side acts.
bool isPlayersBattle()
{
    return !gpCombatManager->InPlacementPhase && gpCombatManager->mainWindow
        && gpCombatManager->currArmyIndex >= 0 && !gpCombatManager->is_computer_action();
}

bool showsOnButtons()
{
    return Wanted() && gAdditions.buttonHints == HINTS_ON_BUTTONS;
}

// Whether a button of the screen has the sign, so that the line need not.
bool hasSignElsewhere(EHints which, Button button)
{
    if (!showsOnButtons())
        return false;
    switch (which) {
    case MAP_HINTS:
        return button == Button::Side || button == Button::ZR || button == Button::L
            || button == Button::Start;
    case BATTLE_HINTS: return button != Button::ZL;
    // The line tells more of L and R than their signs do.
    case EXCHANGE_HINTS: return button == Button::Side;
    default: return false;
    }
}

EHold holdOf(EHints which, Button button)
{
    const bool isShoulder = button == Button::L || button == Button::R;
    return isShoulder && (which == MAP_HINTS || which == EXCHANGE_HINTS) ? CAN_BE_HELD : TAPPED;
}

std::vector<THint> hintsOf(EHints which)
{
    const THint* first = NULL;
    size_t count = 0;
    switch (which) {
    case MAP_HINTS:
        if (!isPlayersMap())
            break;
        first = g_map;
        count = std::size(g_map);
        break;
    case WORLD_HINTS: first = g_world; count = std::size(g_world); break;
    case TOWN_HINTS: first = g_town; count = std::size(g_town); break;
    case HERO_HINTS: first = g_hero; count = std::size(g_hero); break;
    case OVERVIEW_HINTS: first = g_overview; count = std::size(g_overview); break;
    case BATTLE_HINTS:
        if (!isPlayersBattle())
            break;
        first = g_battle;
        count = std::size(g_battle);
        break;
    case SPELLBOOK_HINTS: first = g_spellbook; count = std::size(g_spellbook); break;
    case EXCHANGE_HINTS: first = g_exchange; count = std::size(g_exchange); break;
    case CASTLE_HINTS: first = g_castle; count = std::size(g_castle); break;
    case NO_HINTS: break;
    }
    std::vector<THint> hints;
    for (size_t i = 0; i < count; ++i) {
        if (isOfUse(which, first[i].button) && !hasSignElsewhere(which, first[i].button))
            hints.push_back(first[i]);
    }
    return hints;
}

// What a line should show now; none while it has a text or had one just now.
std::vector<THint> wantedOn(const textWidget& line)
{
    const EHints kind = kindOf(line);
    // The map's line keeps its last text under View World, about something that
    // is no longer in view.
    const bool isFree = kind == WORLD_HINTS
        || (line.Text.empty() && !line.m_hintState.hadText
            && (!line.m_hintState.waits
                || GameTime::ElapsedSince(line.m_hintState.emptySince) >= static_cast<i32>(EMPTY_FOR)));
    return Wanted() && isFree ? hintsOf(kind) : std::vector<THint>();
}

// Tells two rows of hints apart, and their signs; 0 for none.
u32 signatureOf(EHints kind, const std::vector<THint>& hints)
{
    u32 signature = 0;
    for (const THint& hint : hints)
        signature = signature * 16777619u
            + (static_cast<u32>(hint.button) + 1) * 256 + SignLook(hint.button, holdOf(kind, hint.button));
    return signature;
}

const textWidget* lineOf(EHints which)
{
    for (const textWidget* line : g_lines)
        if (line->Hints() == which && !dynamic_cast<const textEntryWidget*>(line))
            return line;
    return NULL;
}

// Whether the chat has the place of the line.
bool isTyping(EHints which)
{
    for (const textWidget* line : g_lines) {
        const textEntryWidget* const chat = dynamic_cast<const textEntryWidget*>(line);
        if (chat && line->Hints() == which && (chat->focus || !chat->Text.empty()))
            return true;
    }
    return false;
}

i32 widthOf(const std::vector<THint>& hints)
{
    i32 width = 0;
    for (const THint& hint : hints)
        width += SignWidth(hint.button) + TEXT_GAP
            + smallFont->get_string_width(language::Tr(hint.text)) + HINT_GAP;
    return width - HINT_GAP;
}

TSignedWidget* signOf(const widget& on)
{
    for (TSignedWidget& sign : g_signs)
        if (sign.on == &on)
            return &sign;
    return NULL;
}

// 0 when there is no sign now.
u32 lookNow(const TSignedWidget& sign)
{
    if (sign.place == SIGN_WITHOUT_LINE && (sign.on->status & OFF))
        return 0;
    if (sign.place == SIGN_IN_CORNER) {
        const heroWindow* const window = sign.on->parentWindow;
        if (!showsOnButtons() || (sign.on->status & OFF)
            || (gpAdvManager && window == gpAdvManager->advWindow && !isPlayersMap())
            || (gpCombatManager && window == gpCombatManager->mainWindow && !isPlayersBattle()))
            return 0;
    }
    return Wanted() ? SignLook(sign.button, sign.hold) + 1 : 0;
}

}

bool Wanted()
{
    return gAdditions.buttonHints && platform::gamepad == platform::Gamepad::Leads;
}

void AddSign(const widget* on, Button button, EHold hold, ESignPlace place)
{
    g_signs.push_back({ on, button, hold, place, 0 });
}

void RemoveSign(const widget* on)
{
    g_signs.erase(std::remove_if(g_signs.begin(), g_signs.end(),
                                 [on](const TSignedWidget& at) { return at.on == on; }),
                  g_signs.end());
}

bool NoteSign(const widget& on)
{
    TSignedWidget* const sign = signOf(on);
    if (!sign)
        return false;
    sign->shown = lookNow(*sign);
    return sign->shown != 0;
}

void DrawCornerSign(const widget& on, bool isDark)
{
    const TSignedWidget* const sign = signOf(on);
    if (!sign || sign->place == SIGN_OF_ITS_OWN || !NoteSign(on) || isDark)
        return;
    const TSignBox box = { on.parentWindow->x + on.x, on.parentWindow->y + on.y, on.width, on.height };
    DrawSignInCorner(sign->button, gpWindowManager->screenBitmap, box, sign->hold);
}

bool BuysHere(const heroWindow& window)
{
    for (const TSignedWidget& sign : g_signs)
        if (sign.place == SIGN_WITHOUT_LINE && sign.hold == MUST_BE_HELD
            && sign.on->parentWindow == &window && (sign.on->status & widget::WIDGET_DRAWN))
            return true;
    return false;
}

void AddLine(const textWidget* line)
{
    if (std::find(g_lines.begin(), g_lines.end(), line) == g_lines.end())
        g_lines.push_back(line);
}

void RemoveLine(const textWidget* line)
{
    g_lines.erase(std::remove(g_lines.begin(), g_lines.end(), line), g_lines.end());
}

bool Draw(const textWidget& shown, Bitmap16Bit* bitmap, i32 x, i32 y, i32 width, i32 height)
{
    const textWidget* const line = lineOf(shown.Hints());
    if (!line)
        return shown.Text.empty();
    TState& state = line->m_hintState;
    if (&shown == line) {
        if (!line->Text.empty()) {
            state.hadText = true;
        } else if (state.hadText) {
            state.hadText = false;
            state.waits = true;
            state.emptySince = GameTime::Get();
        }
    }
    std::vector<THint> hints = wantedOn(*line);
    const EHints kind = kindOf(*line);
    state.shown = signatureOf(kind, hints);
    // A longer language loses the last ones.
    while (!hints.empty() && widthOf(hints) > width)
        hints.pop_back();
    if (hints.empty())
        return shown.Text.empty();
    i32 at = x + (width - widthOf(hints)) / 2;
    const i32 top = y + (height - SIGN_HEIGHT) / 2;
    const TSignBox box = { x, y, width, height };
    for (const THint& hint : hints) {
        at = DrawSign(hint.button, bitmap, at, top, holdOf(kind, hint.button), &box) + TEXT_GAP;
        const char* const text = language::Tr(hint.text);
        const i32 textWidth = smallFont->get_string_width(text);
        smallFont->DrawBoundedString(text, bitmap, at, top, textWidth + 2, SIGN_HEIGHT,
                                     font::PRIMARY, font::VERT_CENTER_JUSTIFIED);
        at += textWidth + HINT_GAP;
    }
    return true;
}

void Refresh()
{
    heroWindow* const top = topWindow();
    if (!top)
        return;
    for (const textWidget* line : g_lines) {
        if (dynamic_cast<const textEntryWidget*>(line) || !line->parentWindow || isTyping(line->Hints())
            || (line->parentWindow != top && kindOf(*line) != WORLD_HINTS)
            || signatureOf(kindOf(*line), wantedOn(*line)) == line->m_hintState.shown)
            continue;
        if (const widget* const back = line->HintsBack())
            back->Draw();
        line->Draw();
        gpWindowManager->UpdateScreen(line->parentWindow->x + line->x, line->parentWindow->y + line->y,
                                      line->width, line->height);
    }
    for (const TSignedWidget& sign : g_signs) {
        const widget& on = *sign.on;
        if (on.parentWindow != top || !(on.status & widget::WIDGET_DRAWN) || lookNow(sign) == sign.shown)
            continue;
        on.Draw();
        gpWindowManager->UpdateScreen(top->x + on.x, top->y + on.y, on.width, on.height);
    }
}

}
