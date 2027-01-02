#include "buttonsign.h"

#include "bitmap16.h"
#include "font.h"
#include "wingraph.h"

#include <algorithm>
#include <cmath>

namespace hint_line {

namespace {

using platform::Button;
using platform::PadMaker;

// '#' has the color of the sign, '+' two thirds of it and '.' one third.
struct TPicture {
    const char* rows[SIGN_HEIGHT];
};

const TPicture g_cross = { {
    "                ",
    "                ",
    "                ",
    "                ",
    "    #+    +#    ",
    "    +#+  +#+    ",
    "     +#++#+     ",
    "      +##+      ",
    "      +##+      ",
    "     +#++#+     ",
    "    +#+  +#+    ",
    "    #+    +#    ",
    "                ",
    "                ",
    "                ",
    "                ",
} };
const TPicture g_circle = { {
    "                ",
    "                ",
    "                ",
    "      .++.      ",
    "     ######     ",
    "    ##    ##    ",
    "   .#      #.   ",
    "   +#      #+   ",
    "   +#      #+   ",
    "   .#      #.   ",
    "    ##    ##    ",
    "     ######     ",
    "      .++.      ",
    "                ",
    "                ",
    "                ",
} };
const TPicture g_square = { {
    "                ",
    "                ",
    "                ",
    "                ",
    "    ########    ",
    "    #      #    ",
    "    #      #    ",
    "    #      #    ",
    "    #      #    ",
    "    #      #    ",
    "    #      #    ",
    "    ########    ",
    "                ",
    "                ",
    "                ",
    "                ",
} };
const TPicture g_triangle = { {
    "                ",
    "                ",
    "                ",
    "       ++       ",
    "      .##.      ",
    "      #++#      ",
    "     .#  #.     ",
    "     #.  .#     ",
    "    +#    #+    ",
    "   .#.    .#.   ",
    "   ##########   ",
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
} };
const TPicture g_lines = { {
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "    ########    ",
    "                ",
    "    ########    ",
    "                ",
    "    ########    ",
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
} };
const TPicture g_windows = { {
    "                ",
    "                ",
    "                ",
    "                ",
    "    ######      ",
    "    #    #      ",
    "    # ######    ",
    "    # #    #    ",
    "    ###    #    ",
    "      #    #    ",
    "      ######    ",
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
} };
const TPicture g_rays = { {
    "                ",
    "                ",
    "                ",
    "                ",
    "       ##       ",
    "       ##       ",
    "   +#  ##  #+   ",
    "   .#+ ## +#.   ",
    "    +# ## #+    ",
    "     #+  +#     ",
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
} };
const TPicture g_plus = { {
    "                ",
    "                ",
    "                ",
    "                ",
    "       ##       ",
    "       ##       ",
    "       ##       ",
    "    ########    ",
    "    ########    ",
    "       ##       ",
    "       ##       ",
    "       ##       ",
    "                ",
    "                ",
    "                ",
    "                ",
} };
const TPicture g_minus = { {
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "    ########    ",
    "    ########    ",
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
} };

// How far each row of an outline stands in from the side.
typedef i32 TSide[SIGN_HEIGHT];
const TSide ROUND = { 5, 3, 2, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 2, 3, 5 };
// The outer side of L and R.
const TSide SLOPED = { 6, 4, 3, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2 };
const TSide UPRIGHT = { 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2 };
// Both sides of the triggers.
const TSide TRIGGER = { 5, 3, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
const TSide CROSS = { 5, 5, 5, 5, 5, 0, 0, 0, 0, 0, 0, 5, 5, 5, 5, 5 };

u16 shade(u32 rgb)
{
    return static_cast<u16>(RGBto16(static_cast<i32>(rgb >> 16), static_cast<i32>(rgb >> 8 & 255),
                                    static_cast<i32>(rgb & 255)));
}

const u32 EDGE = 0xe7ce73;
const u32 FACE = 0x3a2410;
const u32 SYMBOL = 0xf7de7b;
const u32 FILLED = 0xfff4be;
const u32 WHITE = 0xf0eadc;
const u32 DIM_RING = 0x705228;
const u32 DARK_LINE = 0x120a06;

struct TLook {
    const TPicture* picture;  // NULL for the button's name
    u32 rgb;
    const TSide* left;
    const TSide* right;
};

bool isOnCross(Button button)
{
    return button == Button::Up || button == Button::Left || button == Button::Right
        || button == Button::Down;
}

TLook lookOf(Button button, PadMaker maker)
{
    const bool playStation = maker == PadMaker::PlayStation4 || maker == PadMaker::PlayStation5;
    // Its buttons have no colors, unlike those of the PS4.
    const bool ps5 = maker == PadMaker::PlayStation5;
    const bool xbox = maker == PadMaker::Xbox;
    TLook look = { NULL, SYMBOL, &ROUND, &ROUND };
    switch (button) {
    case Button::Use:
        look.picture = playStation ? &g_cross : NULL;
        look.rgb = ps5 ? WHITE : playStation ? 0x8cb2ec : xbox ? 0x6ec846 : SYMBOL;
        break;
    case Button::Back:
        look.picture = playStation ? &g_circle : NULL;
        look.rgb = ps5 ? WHITE : playStation ? 0xf06860 : xbox ? 0xff6854 : SYMBOL;
        break;
    case Button::Side:
        look.picture = playStation ? &g_square : NULL;
        look.rgb = ps5 ? WHITE : playStation ? 0xe892c8 : xbox ? 0x549cec : SYMBOL;
        break;
    case Button::Top:
        look.picture = playStation ? &g_triangle : NULL;
        look.rgb = ps5 ? WHITE : playStation ? 0x5cceaa : xbox ? 0xf6c434 : SYMBOL;
        break;
    case Button::L: look.left = &SLOPED; look.right = &UPRIGHT; break;
    case Button::R: look.left = &UPRIGHT; look.right = &SLOPED; break;
    case Button::ZL:
    case Button::ZR: look.left = look.right = &TRIGGER; break;
    case Button::Start:
        look.picture = maker == PadMaker::Nintendo ? &g_plus
            : maker == PadMaker::PlayStation4      ? NULL
                                                   : &g_lines;
        break;
    case Button::Select:
        look.picture = maker == PadMaker::Nintendo ? &g_minus
            : maker == PadMaker::PlayStation4      ? NULL
            : maker == PadMaker::PlayStation5      ? &g_rays
                                                   : &g_windows;
        break;
    default: look.left = look.right = &CROSS; break;
    }
    return look;
}

i32 widthOf(Button button, const TLook& look)
{
    // The four are circles, whatever the letter.
    const bool isFace = button == Button::Use || button == Button::Back || button == Button::Side
        || button == Button::Top;
    if (look.picture || isFace || isOnCross(button))
        return SIGN_HEIGHT;
    return std::max(smallFont->get_string_width(platform::buttonName(button)) + 9, SIGN_HEIGHT);
}

// A bitmap of which only a box is drawn on. Without one, all of it, and the
// margins of a wide screen too.
class TPaper {
public:
    TPaper(Bitmap16Bit& bitmap, const TSignBox* box) : m_bitmap(bitmap)
    {
        m_left = -bitmap.GetMargin();
        m_right = bitmap.GetWidth() + bitmap.GetMargin();
        m_top = 0;
        m_bottom = bitmap.GetHeight();
        if (box) {
            m_left = std::max(m_left, box->x);
            m_right = std::min(m_right, box->x + box->width);
            m_top = std::max(m_top, box->y);
            m_bottom = std::min(m_bottom, box->y + box->height);
        }
    }
    void Put(i32 x, i32 y, u16 color)
    {
        if (x >= m_left && x < m_right && y >= m_top && y < m_bottom)
            *m_bitmap.GetMap(x, y) = color;
    }

private:
    Bitmap16Bit& m_bitmap;
    i32 m_left;
    i32 m_right;
    i32 m_top;
    i32 m_bottom;
};

struct TOutline {
    const TSide& left;
    const TSide& right;
    i32 width;

    bool Has(i32 x, i32 y) const
    {
        return y >= 0 && y < SIGN_HEIGHT && x >= left[y] && x < width - right[y];
    }
    // Within so many pixels of it, or on it.
    bool IsNear(i32 x, i32 y, i32 within) const
    {
        for (i32 dy = -within; dy <= within; ++dy) {
            for (i32 dx = -within; dx <= within; ++dx) {
                if (dx * dx + dy * dy <= within * within + 1 && Has(x + dx, y + dy))
                    return true;
            }
        }
        return false;
    }
    bool IsEdge(i32 x, i32 y) const
    {
        return Has(x, y) && !(Has(x - 1, y) && Has(x + 1, y) && Has(x, y - 1) && Has(x, y + 1));
    }
};

// Of the way around, from the top clockwise.
float turnAt(i32 x, i32 y, i32 width)
{
    const float PI = 3.14159265f;
    const float turn = atan2f(static_cast<float>(x) - static_cast<float>(width - 1) / 2,
                              static_cast<float>(SIGN_HEIGHT - 1) / 2 - static_cast<float>(y))
        / (2 * PI);
    return turn < 0 ? turn + 1 : turn;
}

const i32 RING_STEPS = 24;

// How much of the ring is filled, of RING_STEPS and 1 more; 0 when the button
// is up. A tap is over before it shows.
i32 stepsHeld(Button button)
{
    const float SHOWS_AFTER = 0.1f;
    const platform::HeldButton& held = platform::heldButton;
    if (!held.isDown || held.button != button || held.seconds < SHOWS_AFTER)
        return 0;
    return 1 + static_cast<i32>(std::min<float>(held.seconds / held.needed, 1.0f) * RING_STEPS);
}

void drawRing(Button button, const TOutline& outline, TPaper& paper, i32 x, i32 y, EHold hold)
{
    const i32 steps = hold == TAPPED ? 0 : stepsHeld(button);
    if (!steps && hold != MUST_BE_HELD)
        return;
    const float filled = steps ? static_cast<float>(steps - 1) / RING_STEPS : 0;
    const u16 dim = shade(DIM_RING);
    const u16 bright = shade(FILLED);
    for (i32 row = -RING; row < SIGN_HEIGHT + RING; ++row) {
        for (i32 column = -RING; column < outline.width + RING; ++column) {
            if (!outline.Has(column, row) && outline.IsNear(column, row, RING))
                paper.Put(x + column, y + row,
                          turnAt(column, row, outline.width) < filled ? bright : dim);
        }
    }
}

// The arm to press, within the edge.
void fillArm(Button button, TPaper& paper, i32 x, i32 y)
{
    const i32 left = button == Button::Left ? 1 : button == Button::Right ? 10 : 6;
    const i32 top = button == Button::Up ? 1 : button == Button::Down ? 10 : 6;
    const i32 width = button == Button::Up || button == Button::Down ? 4 : 5;
    for (i32 row = top; row < top + 9 - width; ++row) {
        for (i32 column = left; column < left + width; ++column)
            paper.Put(x + column, y + row, shade(FILLED));
    }
}

u32 mix(u32 from, u32 to, i32 thirds)
{
    u32 mixed = 0;
    for (i32 shift = 0; shift <= 16; shift += 8) {
        const i32 a = static_cast<i32>(from >> shift & 255);
        const i32 b = static_cast<i32>(to >> shift & 255);
        mixed |= static_cast<u32>(a + (b - a) * thirds / 3) << shift;
    }
    return mixed;
}

void drawPicture(const TLook& look, TPaper& paper, i32 x, i32 y)
{
    for (i32 row = 0; row < SIGN_HEIGHT; ++row) {
        for (i32 column = 0; column < SIGN_HEIGHT; ++column) {
            const char at = look.picture->rows[row][column];
            if (at != ' ')
                paper.Put(x + column, y + row,
                          shade(mix(FACE, look.rgb, at == '#' ? 3 : at == '+' ? 2 : 1)));
        }
    }
}

// The font has no such colors: what it drew on the plain face gets the sign's.
void drawName(Button button, const TLook& look, const TOutline& outline, Bitmap16Bit& bitmap, i32 x, i32 y)
{
    smallFont->DrawBoundedString(platform::buttonName(button), &bitmap, x, y, outline.width, SIGN_HEIGHT,
                                 font::HEADING, font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED);
    if (look.rgb == SYMBOL)
        return;
    const u16 face = shade(FACE);
    for (i32 row = 1; row < SIGN_HEIGHT - 1; ++row) {
        for (i32 column = 1; column < outline.width - 1; ++column) {
            if (!outline.Has(column, row) || outline.IsEdge(column, row))
                continue;
            u16& pixel = *bitmap.GetMap(x + column, y + row);
            if ((pixel & PixelFormat.green) > (face & PixelFormat.green))
                pixel = shade(look.rgb);
        }
    }
}

i32 draw(Button button, PadMaker maker, Bitmap16Bit& bitmap, i32 x, i32 y, EHold hold, i32 darkLine,
         const TSignBox* box)
{
    const TLook look = lookOf(button, maker);
    const TOutline outline = { *look.left, *look.right, widthOf(button, look) };
    TPaper paper(bitmap, box);
    if (darkLine) {
        for (i32 row = -darkLine; row < SIGN_HEIGHT + darkLine; ++row) {
            for (i32 column = -darkLine; column < outline.width + darkLine; ++column) {
                if (!outline.Has(column, row) && outline.IsNear(column, row, darkLine))
                    paper.Put(x + column, y + row, shade(DARK_LINE));
            }
        }
    }
    drawRing(button, outline, paper, x, y, hold);
    for (i32 row = 0; row < SIGN_HEIGHT; ++row) {
        for (i32 column = 0; column < outline.width; ++column) {
            if (outline.Has(column, row))
                paper.Put(x + column, y + row, shade(outline.IsEdge(column, row) ? EDGE : FACE));
        }
    }
    if (isOnCross(button))
        fillArm(button, paper, x, y);
    else if (look.picture)
        drawPicture(look, paper, x, y);
    else
        drawName(button, look, outline, bitmap, x, y);
    return x + outline.width;
}

}

i32 SignWidth(Button button)
{
    return widthOf(button, lookOf(button, platform::padMaker));
}

i32 DrawSign(Button button, Bitmap16Bit* bitmap, i32 x, i32 y, EHold hold, const TSignBox* box)
{
    return draw(button, platform::padMaker, *bitmap, x, y, hold, 0, box);
}

void DrawSignOn(Button button, Bitmap16Bit* bitmap, i32 x, i32 y, EHold hold)
{
    draw(button, platform::padMaker, *bitmap, x, y, hold, hold == MUST_BE_HELD ? RING + 1 : 1, NULL);
}

void DrawSignInCorner(Button button, Bitmap16Bit* bitmap, const TSignBox& of, EHold hold)
{
    // The word on a PS4's button has no room here.
    const PadMaker maker = button == Button::Start && platform::padMaker == PadMaker::PlayStation4
        ? PadMaker::PlayStation5
        : platform::padMaker;
    const i32 in = hold == TAPPED ? 3 : 3 + RING;
    draw(button, maker, *bitmap, of.x + in, of.y + of.height - in - SIGN_HEIGHT, hold,
         hold == MUST_BE_HELD ? RING + 1 : 1, &of);
}

u32 SignLook(Button button, EHold hold)
{
    const i32 steps = hold == TAPPED ? 0 : stepsHeld(button);
    return static_cast<u32>(steps) * 4 + static_cast<u32>(platform::padMaker);
}

}
