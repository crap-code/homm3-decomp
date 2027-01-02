#include "enemyreach.h"

#include <stdio.h>
#include <string.h>
#include <vector>

#include "army.h"
#include "bitmap16.h"
#include "bitmap816.h"
#include "cmbtmgr.h"
#include "drawing.h"
#include "findpath.h"
#include "language.h"

namespace {

// Of 256 parts.
const u32 MOVE_STRENGTH = 77;
const u32 LINE_STRENGTH = 154;

u16 colorOf(u32 red, u32 green, u32 blue)
{
    return static_cast<u16>((Bitmap16Bit::red_mask * red / 255 & Bitmap16Bit::red_mask)
                            | (Bitmap16Bit::green_mask * green / 255 & Bitmap16Bit::green_mask)
                            | (Bitmap16Bit::blue_mask * blue / 255 & Bitmap16Bit::blue_mask));
}

u16 mix(u16 pixel, u16 color, u32 strength)
{
    u32 mixed = 0;
    for (const u32 mask : { Bitmap16Bit::red_mask, Bitmap16Bit::green_mask, Bitmap16Bit::blue_mask })
        mixed |= (((pixel & mask) * (256 - strength) + (color & mask) * strength) >> 8) & mask;
    return static_cast<u16>(mixed);
}

// The pixels of the battlefield inside the marked hexes. The edges of two
// neighbors lie over each other, so the hexes cannot be drawn one by one.
class TArea {
public:
    TArea() : m_inside(WIDTH * HEIGHT) {}

    void Add(const hexcell& hex, const Bitmap816& shape)
    {
        for (i32 y = 0; y < COMBAT_HEX_HEIGHT; ++y) {
            const u8* const mask = shape.GetMap(0, y);
            for (i32 x = 0; x <= COMBAT_HEX_WIDTH; ++x)
                if (mask[x] && isPlace(hex.hexULX + x, hex.hexULY + y))
                    m_inside[(hex.hexULY + y) * WIDTH + hex.hexULX + x] = 1;
        }
    }

    bool Has(i32 x, i32 y) const { return m_inside[y * WIDTH + x] != 0; }

    bool IsEdge(i32 x, i32 y) const
    {
        return Has(x, y) && (isOutside(x - 1, y) || isOutside(x + 1, y)
                             || isOutside(x, y - 1) || isOutside(x, y + 1));
    }

    enum { WIDTH = 800, HEIGHT = COMBAT_AREA_HEIGHT };

private:
    static bool isPlace(i32 x, i32 y) { return x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT; }
    bool isOutside(i32 x, i32 y) const { return isPlace(x, y) && !Has(x, y); }

    std::vector<u8> m_inside;
};

}

namespace enemy_reach {

void Find(const army& stack, i32 viewer, u8* marks)
{
    memset(marks, REACH_NONE, COMBAT_GRID_CELLS);
    if (stack.Is(creatureSiegeWeapon) || stack.IsIncapacitated())
        return;

    // The search also marks the hexes that the player's stack can go to.
    struct { bool move, front; } saved[COMBAT_GRID_CELLS];
    hexcell* const cells = gpCombatManager->cell;
    i32 hex;
    for (hex = 0; hex < COMBAT_GRID_CELLS; ++hex)
        saved[hex] = { cells[hex].bValidMove, cells[hex].front_move };

    const i32 speed = max(0, stack.GetSpeed());
    const bool wide = stack.Is(creatureDoubleWide);
    const bool strikes = !stack.can_shoot(NULL);
    gpSearchArray->FindCombatPath(&stack, stack.get_controlling_side(),
                                  combatManager::INVALID_HEX_INDEX, false, speed, speed, viewer);

    for (hex = 0; hex < COMBAT_GRID_CELLS; ++hex) {
        const pathCell* const path = gpSearchArray->get_hex(hex);
        // It may fly over this hex, but cannot land there.
        if (!path->visited || path->cost > speed || path->flight_cost != 0)
            continue;
        const i32 halves[] = { hex, wide ? hex + stack.OffsetToFront() : hex };
        for (const i32 half : halves)
            if (combatManager::ValidHex(half) && !combatManager::InInvisibleColumn(half))
                marks[half] = REACH_MOVE;
        // Nobody strikes on the turn that the moat or quicksand ends.
        if (!strikes || gpSearchArray->is_moat(halves[0]) || gpSearchArray->is_moat(halves[1]))
            continue;
        for (const i32 half : halves) {
            for (i32 way = COMBAT_DIRECTION_NORTHEAST; way < COMBAT_DIRECTION_COUNT; ++way) {
                const i32 next = gpCombatManager->gAdjacentIndex[half][ECombatDirection(way)];
                if (combatManager::ValidHex(next) && !combatManager::InInvisibleColumn(next)
                    && marks[next] == REACH_NONE)
                    marks[next] = REACH_STRIKE;
            }
        }
    }

    for (hex = 0; hex < COMBAT_GRID_CELLS; ++hex) {
        cells[hex].bValidMove = saved[hex].move;
        cells[hex].front_move = saved[hex].front;
    }
}

void Draw(Bitmap16Bit& target, const u8* marks, const Bitmap816& shape)
{
    TArea moves;
    TArea all;
    bool strikes = false;
    for (i32 hex = 0; hex < COMBAT_GRID_CELLS; ++hex) {
        if (marks[hex] == REACH_NONE)
            continue;
        all.Add(gpCombatManager->cell[hex], shape);
        if (marks[hex] == REACH_MOVE)
            moves.Add(gpCombatManager->cell[hex], shape);
        else
            strikes = true;
    }

    const u16 red = colorOf(200, 30, 16);
    const u16 line = colorOf(255, 110, 70);
    for (i32 y = 0; y < TArea::HEIGHT; ++y) {
        u16* const row = target.GetMap(0, y);
        for (i32 x = 0; x < TArea::WIDTH; ++x) {
            if (moves.Has(x, y))
                row[x] = mix(row[x], red, MOVE_STRENGTH);
            if (strikes && all.IsEdge(x, y))
                row[x] = mix(row[x], line, LINE_STRENGTH);
        }
    }
}

void Describe(const army& stack, utf8::Text& text)
{
    text = language::FormatText(stack.can_shoot(NULL) ? language::Tr("combat.enemy.shooter")
                                                      : language::Tr("combat.enemy.speed"),
                                stack.numTroops, stack.GetName(), max(0, stack.GetSpeed()));
}

}
