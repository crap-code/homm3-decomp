#include "exchangepanel.h"

#include <algorithm>
#include <cstdlib>

#include "bitmap16.h"
#include "bitmap816.h"
#include "font.h"
#include "hintline.h"
#include "language.h"
#include "resourcemanager.h"
#include "textwdgt.h"
#include "window.h"
#include "wingraph.h"
#include "winmgr.h"

namespace exchange {

namespace {

const i32 GROUP_STEP = 156;
const i32 HEADING_HEIGHT = 20;
const i32 ARROWS_Y = PANEL_Y + 26;
const i32 ARROW_WIDTH = 70;
const i32 ARROW_HEIGHT = 50;
const i32 SWAP_Y = ARROWS_Y + 54;
const i32 SWAP_HEIGHT = 42;

// The arrows have the shape of the four in the original's picture, in the gold
// of the game's other arrows; those that give have one head.
//
//          /|            |\          /|
//         / |____________| \        / |______
//        /                  \      /         |
//        \   ____________   /      \   ______|
//         \ |            | /        \ |
//          \|            |/          \|
const i32 SWAP_LENGTH = 52;
const i32 GIVE_LENGTH = 34;
const i32 GLYPH_MIDDLE = 14;
const i32 GLYPH_HEIGHT = 2 * GLYPH_MIDDLE + 1;
const i32 HEAD_LENGTH = 15;
const i32 SHAFT_HALF = 6;

i32 lengthOf(EAction action)
{
    return action == SWAP ? SWAP_LENGTH : GIVE_LENGTH;
}

bool isInArrow(EAction action, i32 column, i32 row)
{
    const i32 away = std::abs(row - GLYPH_MIDDLE);
    const i32 fromRight = lengthOf(action) - 1 - column;
    if (away > GLYPH_MIDDLE || column < 0 || fromRight < 0)
        return false;
    // From the nearest end that has a head.
    const i32 fromTip = action == TO_LEFT ? column
        : action == TO_RIGHT              ? fromRight
                                          : std::min(column, fromRight);
    return fromTip >= away && (away <= SHAFT_HALF || fromTip < HEAD_LENGTH);
}

u16 pixelOf(i32 red, i32 green, i32 blue)
{
    return static_cast<u16>((red * PixelFormat.red / 255 & PixelFormat.red)
                            | (green * PixelFormat.green / 255 & PixelFormat.green)
                            | (blue * PixelFormat.blue / 255 & PixelFormat.blue));
}

// Lit from above.
void drawArrow(EAction action, Bitmap16Bit* to, i32 x, i32 y)
{
    for (i32 row = 0; row < GLYPH_HEIGHT; ++row) {
        const i32 down = row * 64 / (GLYPH_HEIGHT - 1);
        const u16 face = pixelOf(243 - down, 211 - down * 5 / 4, 115 - down);
        for (i32 column = 0; column < lengthOf(action); ++column) {
            if (!isInArrow(action, column, row))
                continue;
            *to->GetMap(x + column, y + row) =
                !isInArrow(action, column, row - 1)  ? pixelOf(255, 235, 173)
                : !isInArrow(action, column, row + 1) ? pixelOf(123, 105, 57)
                                                      : face;
        }
    }
}

// Of a gamepad.
platform::Button buttonOf(EAction action)
{
    return action == TO_LEFT ? platform::Button::L
        : action == TO_RIGHT ? platform::Button::R
                             : platform::Button::Side;
}

i32 xOf(EAction action)
{
    return action == TO_RIGHT ? PANEL_X + PANEL_WIDTH - ARROW_WIDTH : PANEL_X;
}

i32 yOf(EGroup group, EAction action)
{
    return group * GROUP_STEP + (action == SWAP ? SWAP_Y : ARROWS_Y);
}

// The arrows of the picture: columns 373 to 426, rows 253 to 508.
const i32 PATCH_X = 368;
const i32 PATCH_Y = 240;
const i32 PATCH_WIDTH = 64;
const i32 PATCH_HEIGHT = 280;

// The columns to the left of the patch, turned over at its edge so that no seam
// shows, and then on from there to the right again.
//
//     322 ............ 367 | 367 ......... 322 322 ... 339 |
//                            the patch
i32 sourceColumn(i32 column)
{
    const i32 TURNED = 46;
    return column < TURNED ? PATCH_X - 1 - column : PATCH_X - TURNED + column - TURNED;
}

}

TBarePatch::TBarePatch(const char* image)
    : border(PATCH_X, PATCH_Y, PATCH_WIDTH, PATCH_HEIGHT, NO_WIDGET_ID, widget::BORDER),
      m_leather(new Bitmap16Bit(PATCH_WIDTH, PATCH_HEIGHT))
{
    m_leather->FillRect(0, 0, width, height, 0);
    Bitmap816* const picture = ResourceManager::GetBitmap816(image);
    if (!picture)
        return;
    for (i32 column = 0; column < width; ++column)
        picture->Draw(sourceColumn(column), PATCH_Y, 1, height, m_leather, column, 0, false);
    ResourceManager::Dispose(picture);
}

TBarePatch::~TBarePatch()
{
    delete m_leather;
}

void TBarePatch::Draw() const
{
    m_leather->Draw(0, 0, width, height, gpWindowManager->screenBitmap, parentWindow->x + x,
                    parentWindow->y + y, false);
}

TExchangeButton::TExchangeButton(EGroup group, EAction action, i32 id)
    : TOptionButton(LEATHER, xOf(action), yOf(group, action),
                    action == SWAP ? PANEL_WIDTH : ARROW_WIDTH,
                    action == SWAP ? SWAP_HEIGHT : ARROW_HEIGHT, id, ""),
      m_action(action), m_hasSign(false)
{
    hint_line::AddSign(this, buttonOf(action),
                       action == SWAP ? hint_line::TAPPED : hint_line::CAN_BE_HELD,
                       hint_line::SIGN_OF_ITS_OWN);
}

void TExchangeButton::Draw() const
{
    if (!(status & WIDGET_DRAWN))
        return;
    TOptionButton::Draw();
    Bitmap16Bit* const screen = gpWindowManager->screenBitmap;
    const i32 left = parentWindow->x + x;
    const i32 top = parentWindow->y + y;
    const i32 shift = status & WIDGET_SELECTED ? 1 : 0;
    // Off the middle of its button, to leave the corner for the sign.
    const i32 aside = m_action == TO_LEFT ? 4 : m_action == TO_RIGHT ? -4 : 0;
    drawArrow(m_action, screen, left + (width - lengthOf(m_action)) / 2 + aside + shift,
              top + (height - GLYPH_HEIGHT) / 2 + shift);
    if (!hint_line::NoteSign(*this) || !m_hasSign)
        return;
    // At the outer side of the arrow.
    const i32 EDGE = 6;
    const platform::Button button = buttonOf(m_action);
    const i32 signX = m_action == TO_RIGHT ? width - EDGE - hint_line::SignWidth(button) : EDGE;
    const i32 signY = m_action == SWAP ? (height - hint_line::SIGN_HEIGHT) / 2
                                       : height - EDGE - hint_line::SIGN_HEIGHT;
    hint_line::DrawSignOn(button, screen, left + signX, top + signY,
                          m_action == SWAP ? hint_line::TAPPED : hint_line::CAN_BE_HELD);
}

void AddPanel(std::vector<widget*>& widgets, i32 firstID, bool canTakeLeft, bool canTakeRight)
{
    const TLeatherPictures pictures;
    const char* const headings[GROUP_COUNT] = { language::Tr("exchange.army"),
                                                language::Tr("exchange.artifacts") };
    const bool isOfUse[ACTION_COUNT] = { canTakeRight, canTakeLeft, canTakeLeft && canTakeRight };
    for (i32 group = 0; group < GROUP_COUNT; ++group) {
        widgets.push_back(new textWidget(
            PANEL_X, PANEL_Y + group * GROUP_STEP, PANEL_WIDTH, HEADING_HEIGHT, headings[group],
            "medfont.fnt", font::HEADING, NO_WIDGET_ID, font::CENTER_JUSTIFIED));
        for (i32 action = 0; action < ACTION_COUNT; ++action) {
            if (isOfUse[action])
                widgets.push_back(new TExchangeButton(static_cast<EGroup>(group),
                                                      static_cast<EAction>(action),
                                                      firstID + group * ACTION_COUNT + action));
        }
    }
}

}
