#include "sidepanel.h"

#include "additions.h"
#include "army.h"
#include "cmbtmgr.h"
#include "font.h"
#include "language.h"
#include "resourcemanager.h"
#include "screen.h"
#include "csprite.h"
#include "wingraph.h"
#include "winmgr.h"

#include <cstdio>
#include <vector>

namespace side_panel {

namespace {

const i32 PORTRAIT_WIDTH = 58;
const i32 PORTRAIT_HEIGHT = 64;
const i32 ROW = 70;
const i32 FIRST_ROW = 30;
const i32 ROWS = 8;
const i32 ORDER_WIDTH = PORTRAIT_WIDTH + 8;

struct TShownTurn {
    i32 creature;
    i32 count;
    i32 side;
    bool operator==(const TShownTurn& other) const
    {
        return creature == other.creature && count == other.count && side == other.side;
    }
};
std::vector<TShownTurn> g_shownOrder;

u16 shade(i32 red, i32 green, i32 blue)
{
    return static_cast<u16>(RGBto16(red, green, blue));
}

void drawOrder(const std::vector<TShownTurn>& order)
{
    // Between the picture's edge and the end of the display.
    const i32 left = EDGE + (screenMargin() - EDGE - PORTRAIT_WIDTH) / 2;
    Painting painting(EDGE, 0, screenMargin() - EDGE, SCREEN_HEIGHT);
    Bitmap16Bit& canvas = painting.Canvas();
    const i32 x = painting.X() - EDGE + left;
    smallFont->DrawBoundedString(language::Tr("battle.turn_order"), &canvas, x - 4, 10,
                                 PORTRAIT_WIDTH + 8, 16, font::HEADING, font::CENTER_JUSTIFIED);
    CSprite* const portraits = ResourceManager::GetSprite("twcrport.def");
    for (size_t i = 0; i < order.size(); ++i) {
        const i32 y = FIRST_ROW + static_cast<i32>(i) * ROW;
        portraits->DrawInterface(order[i].creature + 2, 0, 0, PORTRAIT_WIDTH, PORTRAIT_HEIGHT,
                                 &canvas, x, y, false);
        const u16 frame = i ? shade(132, 99, 49) : shade(255, 226, 140);
        canvas.FrameRect(x - 1, y - 1, PORTRAIT_WIDTH + 2, PORTRAIT_HEIGHT + 2, frame);
        if (!i)
            canvas.FrameRect(x - 2, y - 2, PORTRAIT_WIDTH + 4, PORTRAIT_HEIGHT + 4, frame);
        char count[16];
        snprintf(count, sizeof(count), "%d", order[i].count);
        smallFont->DrawBoundedString(count, &canvas, x, y + PORTRAIT_HEIGHT - 16,
                                     PORTRAIT_WIDTH - 3, 16, font::WHITE, font::RIGHT_JUSTIFIED);
    }
    ResourceManager::Dispose(portraits);
    painting.Show();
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
    if (gAdditions.turnOrder && Fits(ORDER_WIDTH) && gpCombatManager->mainWindow
        && !gpCombatManager->IsQuickCombat() && !gpCombatManager->InPlacementPhase) {
        for (const army* stack : gpCombatManager->TurnOrder(ROWS)) {
            const TShownTurn turn = { stack->armyType, stack->numTroops, stack->group };
            order.push_back(turn);
        }
    }
    if (order == g_shownOrder)
        return;
    g_shownOrder = order;
    if (!Fits(0))
        return;
    gpWindowManager->FrameMargins();
    if (order.empty())
        gpWindowManager->UpdateScreen(SCREEN_WIDTH, 0, screenMargin(), SCREEN_HEIGHT);
    else
        drawOrder(order);
}

void ForgetTurnOrder()
{
    g_shownOrder.clear();
}

}
