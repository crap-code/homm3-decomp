#include "hintline.h"

#include "additions.h"
#include "advmgr.h"
#include "cmbtmgr.h"
#include "combatwindow.h"
#include "font.h"
#include "language.h"
#include "spellbookwindow.h"
#include "textntry.h"
#include "textwdgt.h"
#include "townmgr.h"
#include "window.h"
#include "wingraph.h"
#include "winmgr.h"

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
const THint g_town[] = {
    { Button::L, HOMM3_CODE("hint.previous_town") },
    { Button::R, HOMM3_CODE("hint.next_town") },
    { Button::ZL, HOMM3_CODE("hint.info") },
    { Button::Back, HOMM3_CODE("hint.leave") }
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

const i32 TEXT_GAP = 4;
const i32 HINT_GAP = 12;

u16 shade(i32 red, i32 green, i32 blue)
{
    return static_cast<u16>(RGBto16(red, green, blue));
}

// In a battle a button that is dimmed has no hint.
bool isOfUse(EHints which, Button button)
{
    if (which != BATTLE_HINTS)
        return true;
    i32 id;
    switch (button) {
    case Button::Side: id = TCombatWindow::COMBAT_CAST_SPELL_ID; break;
    case Button::L: id = TCombatWindow::COMBAT_WAIT_ID; break;
    case Button::R: id = TCombatWindow::COMBAT_DEFEND_ID; break;
    case Button::Start: id = TCombatWindow::COMBAT_OPTIONS_ID; break;
    default: return true;
    }
    const widget* at = gpCombatManager->mainWindow->GetWidget(id);
    const i32 off = widget::WIDGET_DISABLED | widget::WIDGET_DIMMED | widget::WIDGET_DIMMED_NODRAW;
    return at && !(at->status & off);
}

std::vector<THint> hintsOf(EHints which)
{
    const THint* first = NULL;
    size_t count = 0;
    switch (which) {
    case MAP_HINTS: first = g_map; count = std::size(g_map); break;
    case TOWN_HINTS: first = g_town; count = std::size(g_town); break;
    case BATTLE_HINTS:
        // Nothing to press while the other side acts.
        if (gpCombatManager->InPlacementPhase || !gpCombatManager->mainWindow
            || gpCombatManager->currArmyIndex < 0 || gpCombatManager->is_computer_action())
            break;
        first = g_battle;
        count = std::size(g_battle);
        break;
    case SPELLBOOK_HINTS: first = g_spellbook; count = std::size(g_spellbook); break;
    case NO_HINTS: break;
    }
    std::vector<THint> hints;
    for (size_t i = 0; i < count; ++i) {
        if (isOfUse(which, first[i].button))
            hints.push_back(first[i]);
    }
    return hints;
}

i32 widthOf(const std::vector<THint>& hints)
{
    i32 width = 0;
    for (const THint& hint : hints)
        width += SignWidth(hint.button) + TEXT_GAP
            + smallFont->get_string_width(language::Tr(hint.text)) + HINT_GAP;
    return width - HINT_GAP;
}

}

bool Wanted()
{
    return gAdditions.buttonHints && platform::gamepad == platform::Gamepad::Leads;
}

i32 SignWidth(Button button)
{
    const i32 width = smallFont->get_string_width(platform::buttonName(button)) + 9;
    return width < SIGN_HEIGHT ? SIGN_HEIGHT : width;
}

// A pill of dark brown with a gold edge. Every pixel is opaque, so that drawing
// it twice changes nothing.
i32 DrawSign(Button button, Bitmap16Bit* bitmap, i32 x, i32 y)
{
    // How far each row stands in from the side of the pill.
    static const i32 inset[SIGN_HEIGHT] = { 5, 3, 2, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 2, 3, 5 };
    const i32 width = SignWidth(button);
    const u16 gold = shade(231, 206, 115);
    const u16 dark = shade(58, 36, 16);
    for (i32 row = 0; row < SIGN_HEIGHT; ++row)
        bitmap->FillRect(x + inset[row], y + row, width - 2 * inset[row], 1, gold);
    for (i32 row = 1; row < SIGN_HEIGHT - 1; ++row) {
        const i32 above = inset[row - 1];
        const i32 below = inset[row + 1];
        i32 in = above > below ? above : below;
        if (in < inset[row] + 1)
            in = inset[row] + 1;
        bitmap->FillRect(x + in, y + row, width - 2 * in, 1, dark);
    }
    smallFont->DrawBoundedString(platform::buttonName(button), bitmap, x, y, width, SIGN_HEIGHT,
                                 font::HEADING,
                                 font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED);
    return x + width;
}

void Draw(EHints which, Bitmap16Bit* bitmap, i32 x, i32 y, i32 width, i32 height)
{
    if (!Wanted())
        return;
    std::vector<THint> hints = hintsOf(which);
    // A longer language loses the last ones.
    while (!hints.empty() && widthOf(hints) > width)
        hints.pop_back();
    if (hints.empty())
        return;
    i32 at = x + (width - widthOf(hints)) / 2;
    const i32 top = y + (height - SIGN_HEIGHT) / 2;
    for (const THint& hint : hints) {
        at = DrawSign(hint.button, bitmap, at, top) + TEXT_GAP;
        const char* const text = language::Tr(hint.text);
        const i32 textWidth = smallFont->get_string_width(text);
        smallFont->DrawBoundedString(text, bitmap, at, top, textWidth + 2, SIGN_HEIGHT,
                                     font::PRIMARY, font::VERT_CENTER_JUSTIFIED);
        at += textWidth + HINT_GAP;
    }
}

void Refresh()
{
    static bool s_wanted = false;
    if (s_wanted == Wanted())
        return;
    s_wanted = Wanted();
    heroWindow* const top = gpWindowManager->GetTopWindow();
    if (!top)
        return;
    for (widget* at = top->headWidget; at; at = at->nextWidget) {
        const textWidget* line = dynamic_cast<const textWidget*>(at);
        // The chat's field lies on the line and would cover its text.
        if (!line || dynamic_cast<const textEntryWidget*>(at) || line->Hints() == NO_HINTS || !line->Text.empty())
            continue;
        // It has its own background.
        line->Draw();
        gpWindowManager->UpdateScreen(top->x + line->x, top->y + line->y, line->width, line->height);
    }
}

}
