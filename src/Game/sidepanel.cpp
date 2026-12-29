#include "sidepanel.h"

#include "additions.h"
#include "army.h"
#include "cmbtmgr.h"
#include "font.h"
#include "game.h"
#include "language.h"
#include "resourcemanager.h"
#include "screen.h"
#include "csprite.h"
#include "wingraph.h"
#include "winmgr.h"

#include "Platform/Focus.h"

#include <cstdio>
#include <vector>

namespace side_panel {

namespace {

const i32 PORTRAIT_WIDTH = 58;
const i32 PORTRAIT_HEIGHT = 64;
const i32 ROW = 70;
const i32 FIRST_ROW = 30;
const i32 ROWS = 8;
const i32 BAND = 6;
// A portrait and, on both sides, its frame of 1 and a band. A display of 16:10
// has room for just that.
const i32 ORDER_WIDTH = PORTRAIT_WIDTH + 2 * (BAND + 1);
// How far the two sides stand apart, where there is room.
const i32 LONGEST_SHIFT = 40;

struct TShownTurn {
    const army* stack;
    i32 creature;
    i32 count;
    i32 side;
    bool acts;  // now; nobody shown does while a tower shoots
    bool pointedAt;  // it has the outline of the stack under the pointer
    bool operator==(const TShownTurn& other) const
    {
        return stack == other.stack && creature == other.creature && count == other.count
            && side == other.side && acts == other.acts && pointedAt == other.pointedAt;
    }
};
std::vector<TShownTurn> g_shownOrder;
i32 g_shownSide = COMBAT_ATTACKER;  // whose turn the heading names

u16 shade(i32 red, i32 green, i32 blue)
{
    return static_cast<u16>(RGBto16(red, green, blue));
}

// The colors of the players' flags; creatures without a player are grey.
u16 colorOf(i32 side)
{
    static const u8 s_colors[][3] = { { 255, 0, 0 }, { 49, 82, 255 }, { 156, 115, 82 },
                                      { 66, 148, 41 }, { 255, 132, 0 }, { 140, 41, 165 },
                                      { 8, 156, 165 }, { 198, 123, 140 }, { 148, 148, 148 } };
    const i32 NOBODY = 8;
    const i32 player = gpCombatManager->iPlayer[side];
    const u8* const color = s_colors[player >= 0 && player < NOBODY ? player : NOBODY];
    return shade(color[0], color[1], color[2]);
}

bool isLocal(i32 side)
{
    const i32 player = gpCombatManager->iPlayer[side];
    return player >= 0 && player < kNumPlayers && gpGame->IsLocalHuman(player);
}

// Who acts now. Two players at one computer are told apart by their names.
const char* headingOf(i32 side)
{
    if (isLocal(COMBAT_ATTACKER) && isLocal(COMBAT_DEFENDER))
        return gpGame->player[gpCombatManager->iPlayer[side]].GetName();
    return isLocal(side) ? language::Tr("battle.your_turn") : language::Tr("battle.enemy_turn");
}

// The sides stand as on the battlefield, each with its player's color:
//
//     Your Turn
//     |[portrait]
//     |[portrait]
//           [portrait]|
//     |[portrait]
//
// The frame is gold around the one that acts. The one under the pointer has the
// light of the focus around it, in each of its turns.
void drawOrder(const std::vector<TShownTurn>& order)
{
    // Between the picture's edge and the end of the display.
    const i32 room = screenMargin() - EDGE - ORDER_WIDTH;
    const i32 shift = room < LONGEST_SHIFT ? room : LONGEST_SHIFT;
    const i32 left = EDGE + (screenMargin() - EDGE - PORTRAIT_WIDTH - shift) / 2;
    Painting painting(EDGE, 0, screenMargin() - EDGE, SCREEN_HEIGHT);
    Bitmap16Bit& canvas = painting.Canvas();
    const i32 first = painting.X() - EDGE + left;
    smallFont->DrawBoundedString(headingOf(g_shownSide), &canvas, painting.X(), 10,
                                 screenMargin() - EDGE, 16, font::HEADING,
                                 font::CENTER_JUSTIFIED);
    CSprite* const portraits = ResourceManager::GetSprite("twcrport.def");
    for (size_t i = 0; i < order.size(); ++i) {
        const i32 y = FIRST_ROW + static_cast<i32>(i) * ROW;
        const bool defends = order[i].side == COMBAT_DEFENDER;
        const i32 x = first + (defends ? shift : 0);
        portraits->DrawInterface(order[i].creature + 2, 0, 0, PORTRAIT_WIDTH, PORTRAIT_HEIGHT,
                                 &canvas, x, y, false);
        const u16 frame = order[i].acts ? shade(255, 226, 140) : colorOf(order[i].side);
        canvas.FrameRect(x - 1, y - 1, PORTRAIT_WIDTH + 2, PORTRAIT_HEIGHT + 2, frame);
        canvas.FillRect(defends ? x + PORTRAIT_WIDTH + 1 : x - 1 - BAND, y - 1, BAND,
                        PORTRAIT_HEIGHT + 2, colorOf(order[i].side));
        char count[16];
        snprintf(count, sizeof(count), "%d", order[i].count);
        smallFont->DrawBoundedString(count, &canvas, x, y + PORTRAIT_HEIGHT - 16,
                                     PORTRAIT_WIDTH - 3, 16, font::WHITE, font::RIGHT_JUSTIFIED);
    }
    ResourceManager::Dispose(portraits);
    // Over the portraits beside it, too.
    const platform::LitPicture lit = { canvas.GetMap(), canvas.GetPitch() / static_cast<i32>(sizeof(u16)),
                                       painting.X(), 0, painting.X() + screenMargin() - EDGE, SCREEN_HEIGHT };
    for (size_t i = 0; i < order.size(); ++i) {
        if (!order[i].pointedAt)
            continue;
        const i32 x = first + (order[i].side == COMBAT_DEFENDER ? shift : -BAND);
        platform::drawLight(lit, x - 1, FIRST_ROW + static_cast<i32>(i) * ROW - 1,
                            PORTRAIT_WIDTH + 2 + BAND, PORTRAIT_HEIGHT + 2);
    }
    painting.Show();
}

void show(const std::vector<TShownTurn>& order, i32 side)
{
    if (order == g_shownOrder && side == g_shownSide)
        return;
    g_shownOrder = order;
    g_shownSide = side;
    if (!Fits(0))
        return;
    gpWindowManager->FrameMargins();
    if (order.empty())
        gpWindowManager->UpdateScreen(SCREEN_WIDTH, 0, screenMargin(), SCREEN_HEIGHT);
    else
        drawOrder(order);
}

}

bool Fits(i32 width)
{
    return gpWindowManager && gpWindowManager->screenBitmap && !Bitmap16Bit::marginsOpen
        && screenMargin() >= EDGE + width;
}

Painting::Painting(i32 left, i32 top, i32 width, i32 height)
    : m_canvas(0, 0), m_left(left), m_top(top), m_width(width), m_height(height)
{
    gpWindowManager->ReferenceCanvas(m_canvas);
}

i32 Painting::X() const
{
    return screenMargin() + SCREEN_WIDTH + m_left;
}

void Painting::Show() const
{
    gpWindowManager->UpdateScreen(SCREEN_WIDTH + m_left, m_top, m_width, m_height);
}

void Clear()
{
    if (!Fits(0))
        return;
    gpWindowManager->FrameMargins();
    gpWindowManager->UpdateScreen(SCREEN_WIDTH, 0, screenMargin(), SCREEN_HEIGHT);
}

void ShowTurnOrder()
{
    std::vector<TShownTurn> order;
    const army* const acting = gpCombatManager->currArmyIndex < 0 ? NULL
        : &gpCombatManager->Armies[gpCombatManager->currArmyGroup][gpCombatManager->currArmyIndex];
    const i32 side = acting ? acting->get_controlling_side() : gpCombatManager->currArmyGroup;
    if (gAdditions.turnOrder && Fits(ORDER_WIDTH) && gpCombatManager->mainWindow
        && !gpCombatManager->IsQuickCombat() && !gpCombatManager->InPlacementPhase) {
        for (const army* stack : gpCombatManager->TurnOrder(ROWS)) {
            const TShownTurn turn = { stack, stack->armyType, stack->numTroops,
                                      stack->get_controlling_side(),
                                      stack == acting && order.empty(),
                                      stack == gpCombatManager->HighlightedStack() };
            order.push_back(turn);
        }
    }
    show(order, side);
}

void MarkPointedAt()
{
    std::vector<TShownTurn> order = g_shownOrder;
    for (TShownTurn& turn : order)
        turn.pointedAt = turn.stack == gpCombatManager->HighlightedStack();
    show(order, g_shownSide);
}

void ForgetTurnOrder()
{
    g_shownOrder.clear();
}

}
