#include "castlepanel.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <cstdlib>

#include "additions.h"
#include "bitmap16.h"
#include "bitmap816.h"
#include "border.h"
#include "button.h"
#include "creaturetype.h"
#include "csprite.h"
#include "font.h"
#include "game.h"
#include "hero.h"
#include "hintline.h"
#include "inputmgr.h"
#include "kb.h"
#include "language.h"
#include "message.h"
#include "misc.h"
#include "mousemgr.h"
#include "optionparts.h"
#include "resourcedisplay.h"
#include "resourcemanager.h"
#include "text.h"
#include "textresource.h"
#include "town.h"
#include "townmgr.h"
#include "window.h"
#include "wingraph.h"
#include "winmgr.h"

namespace {

const i32 NO_ROW = -1;

// The lower part of a dwelling's picture, from the frame of its row
// (TCastleWindow::ROW_FRAME_ID).
const i32 BAND_X = 4;
const i32 BAND_Y = 60;
const i32 BAND_WIDTH = 150;
const i32 BAND_HEIGHT = 31;
const i32 ARROW_WIDTH = 44;

const i32 BUTTON_WIDTH = 48;
const i32 BUTTON_HEIGHT = 40;
const i32 BUTTON_Y = 556;
const i32 BUY_X = 698;
const i32 CLOSE_X = 748;
// From one button to the next.
const i32 COLUMN_WIDTH = CLOSE_X - BUY_X;
const i32 PRICE_X = 3 + TCastlePanel::LINE_WIDTH;
const i32 PRICE_WIDTH = 694 - PRICE_X;
const i32 LINE_Y = 555;
const i32 LINE_HEIGHT = 18;

const i32 REPEAT_AFTER = 350;    // milliseconds
const i32 NOTE_STAYS = 4000;
// A key that is held since before the window opened repeats within this time.
const i32 KEY_REPEATS_WITHIN = 600;

i32 part(u16 pixel, u32 mask)
{
    return static_cast<i32>((pixel & mask) * 255 / mask);
}

u16 color(i32 red, i32 green, i32 blue)
{
    return static_cast<u16>(RGBto16(red, green, blue));
}

// Of 255 for each pixel's three colors together.
i32 brightness(const Bitmap16Bit& bitmap, i32 x, i32 y, i32 width, i32 height)
{
    i32 sum = 0;
    for (i32 row = y; row < y + height; ++row) {
        for (i32 column = x; column < x + width; ++column) {
            const u16 pixel = *bitmap.GetMap(column, row);
            sum += part(pixel, PixelFormat.red) + part(pixel, PixelFormat.green)
                + part(pixel, PixelFormat.blue);
        }
    }
    return sum / (width * height);
}

// Or brightens, above 100.
void darken(Bitmap16Bit& bitmap, i32 x, i32 y, i32 width, i32 height, i32 percent)
{
    for (i32 row = y; row < y + height; ++row) {
        u16* const pixels = bitmap.GetMap(x, row);
        for (i32 i = 0; i < width; ++i)
            pixels[i] = color(std::min(part(pixels[i], PixelFormat.red) * percent / 100, 255),
                              std::min(part(pixels[i], PixelFormat.green) * percent / 100, 255),
                              std::min(part(pixels[i], PixelFormat.blue) * percent / 100, 255));
    }
}

// An arrow in the gold of the game's own, lit from above:
//
//       /|
//      / |____
//     /       |
//     \   ____|
//      \ |
//       \|
const i32 GLYPH_MIDDLE = 10;
const i32 GLYPH_HEIGHT = 2 * GLYPH_MIDDLE + 1;
const i32 GLYPH_WIDTH = 23;
const i32 HEAD_LENGTH = 11;
const i32 SHAFT_HALF = 4;

bool isInArrow(i32 fromTip, i32 row)
{
    const i32 away = std::abs(row - GLYPH_MIDDLE);
    return fromTip >= away && fromTip < GLYPH_WIDTH
        && (away <= SHAFT_HALF || (fromTip < HEAD_LENGTH && away <= GLYPH_MIDDLE));
}

void drawArrow(bool toRight, Bitmap16Bit& to, i32 x, i32 y)
{
    for (i32 row = 0; row < GLYPH_HEIGHT; ++row) {
        const i32 down = row * 64 / (GLYPH_HEIGHT - 1);
        for (i32 column = 0; column < GLYPH_WIDTH; ++column) {
            const i32 fromTip = toRight ? GLYPH_WIDTH - 1 - column : column;
            if (!isInArrow(fromTip, row))
                continue;
            *to.GetMap(x + column, y + row) = !isInArrow(fromTip, row - 1) ? color(255, 235, 173)
                : !isInArrow(fromTip, row + 1)
                ? color(123, 105, 57)
                : color(243 - down, 211 - down * 5 / 4, 115 - down);
        }
    }
}

// The fonts have no red of their own.
void writeRed(const char* text, Bitmap16Bit& to, i32 x, i32 y, i32 width, i32 height)
{
    const u16 nothing = color(255, 0, 255);
    Bitmap16Bit letters(width, height);
    letters.FillRect(0, 0, width, height, nothing);
    smallFont->DrawBoundedString(text, &letters, 0, 0, width, height, font::WHITE,
                                 font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED);
    for (i32 row = 0; row < height; ++row) {
        for (i32 column = 0; column < width; ++column) {
            const u16 pixel = *letters.GetMap(column, row);
            if (pixel != nothing)
                *to.GetMap(x + column, y + row) =
                    part(pixel, PixelFormat.green) > 100 ? color(255, 110, 90) : 0;
        }
    }
}

// How many are chosen, between the arrows. Clicks go through to the creature.
class TChosenNumber : public border {
public:
    TChosenNumber(i32 x, i32 y, const TRecruitOrder& order, i32 row)
        : border(x, y, BAND_WIDTH, BAND_HEIGHT, NO_WIDGET_ID, widget::BORDER), m_order(order),
          m_row(row)
    {
    }
    virtual i32 Main(message& msg) { return msg.id == MESSAGE_WIDGET ? border::Main(msg) : 0; }
    virtual void Draw() const
    {
        if (!m_order.Stock(m_row))
            return;
        Bitmap16Bit* const screen = gpWindowManager->screenBitmap;
        const i32 left = parentWindow->x + x;
        const i32 top = parentWindow->y + y;
        darken(*screen, left, top, width, height, 30);
        const i32 chosen = m_order.Chosen(m_row);
        const i32 room = width - 2 * ARROW_WIDTH;
        if (!chosen && !m_order.HasRoom(m_row)) {
            writeRed(language::Tr("castle.no_room"), *screen, left + ARROW_WIDTH, top, room, height);
            return;
        }
        char number[16];
        sprintf(number, "%d", chosen);
        bigFont->DrawBoundedString(number, screen, left + ARROW_WIDTH, top, room, height,
                                   chosen ? font::WHITE : font::PRIMARY,
                                   font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED);
    }

private:
    const TRecruitOrder& m_order;
    i32 m_row;
};

// Tells when it goes down, so that the panel can count on while it is held.
class TAmountArrow : public TOptionButton {
public:
    TAmountArrow(i32 x, i32 y, const TRecruitOrder& order, i32 row, i32 step)
        : TOptionButton(LEATHER, x, y, ARROW_WIDTH, BAND_HEIGHT,
                        TCastlePanel::FIRST_ARROW_ID + 2 * row + (step > 0), ""),
          m_order(order), m_row(row), m_arrowStep(step)
    {
    }
    virtual i32 Main(message& msg)
    {
        if (msg.id == MESSAGE_LEFT_BUTTON_DOWN || msg.id == MESSAGE_RIGHT_BUTTON_DOWN) {
            const i32 column = msg.codeX - parentWindow->x - x;
            const i32 row = msg.codeY - parentWindow->y - y;
            if (!m_order.Stock(m_row) || column < 0 || row < 0 || column >= width || row >= height)
                return 0;
            return Select(msg);
        }
        if (msg.id == MESSAGE_LEFT_BUTTON_UP || msg.id == MESSAGE_RIGHT_BUTTON_UP)
            return status & WIDGET_SELECTED ? Deselect(msg) : 0;
        return msg.id == MESSAGE_WIDGET ? TOptionButton::Main(msg) : 0;
    }
    virtual void Draw() const
    {
        if (!m_order.Stock(m_row))
            return;
        TOptionButton::Draw();
        Bitmap16Bit* const screen = gpWindowManager->screenBitmap;
        const i32 left = parentWindow->x + x;
        const i32 top = parentWindow->y + y;
        const i32 shift = status & WIDGET_SELECTED ? 1 : 0;
        drawArrow(m_arrowStep > 0, *screen, left + (width - GLYPH_WIDTH) / 2 + shift,
                  top + (height - GLYPH_HEIGHT) / 2 + shift);
        if (!m_order.CanAdd(m_row, m_arrowStep))
            darken(*screen, left, top, width, height, 42);
    }

private:
    const TRecruitOrder& m_order;
    i32 m_row;
    i32 m_arrowStep;
};

// The window's own button with the symbol of another one in place of the check
// mark: the hand with the coins or the cancel sign of the recruit window.
class TSymbolButton : public button {
public:
    TSymbolButton(i32 x, i32 id, const char* symbol, i32 symbolLeft, i32 symbolRight, bool closes,
                  i32 hotkey)
        : button(x, BUTTON_Y, BUTTON_WIDTH, BUTTON_HEIGHT, id, "TPMage1.def", eButtonNormal,
                 eButtonSelected, closes, hotkey)
    {
        for (i32 look = 0; look < LOOK_COUNT; ++look) {
            m_looks[look] = new Bitmap16Bit(width, height);
            compose(*m_looks[look], look == PRESSED, symbol, symbolLeft, symbolRight);
        }
    }
    virtual ~TSymbolButton()
    {
        for (Bitmap16Bit* look : m_looks)
            delete look;
    }
    virtual void Draw() const
    {
        if (!(status & WIDGET_DRAWN))
            return;
        Bitmap16Bit* const screen = gpWindowManager->screenBitmap;
        const i32 left = parentWindow->x + x;
        const i32 top = parentWindow->y + y;
        m_looks[status & WIDGET_SELECTED ? PRESSED : AT_REST]->Draw(0, 0, width, height, screen, left,
                                                                    top, false);
        if (isDark())
            darken(*screen, left, top, width, height, 50);
        hint_line::DrawCornerSign(*this, isDark());
    }

protected:
    virtual bool isDark() const { return false; }

private:
    enum { AT_REST, PRESSED, LOOK_COUNT };
    TSymbolButton(const TSymbolButton&);
    TSymbolButton& operator=(const TSymbolButton&);

    void compose(Bitmap16Bit& face, bool pressed, const char* symbol, i32 symbolLeft,
                 i32 symbolRight) const
    {
        face.FillRect(0, 0, width, height, 0);
        CSprite* const plain = ResourceManager::GetSprite("TPMage1.def");
        plain->DrawInterface(pressed ? eButtonSelected : eButtonNormal, 0, 0, width, height, &face, 0, 0,
                             false);
        ResourceManager::Dispose(plain);
        // Plain leather over the check mark, as bright as the button's own.
        const i32 EDGE = 5;
        Bitmap816* const options = ResourceManager::GetBitmap816("SysOpBck.pcx");
        Bitmap16Bit leather(width - 2 * EDGE, height - 2 * EDGE);
        options->Draw(300, 80, leather.GetWidth(), leather.GetHeight(), &leather, 0, 0, false);
        ResourceManager::Dispose(options);
        const i32 wanted = brightness(face, EDGE, EDGE, 7, leather.GetHeight());
        const i32 present = brightness(leather, 0, 0, leather.GetWidth(), leather.GetHeight());
        darken(leather, 0, 0, leather.GetWidth(), leather.GetHeight(),
               wanted * 100 / std::max(present, 1));
        leather.Draw(0, 0, leather.GetWidth(), leather.GetHeight(), &face, EDGE, EDGE, false);
        putSymbol(face, symbol, symbolLeft, symbolRight, pressed);
    }

    static void putSymbol(Bitmap16Bit& face, const char* name, i32 left, i32 right, bool pressed)
    {
        CSprite* const sprite = ResourceManager::GetSprite(name);
        if (!sprite)
            return;
        Bitmap16Bit whole(sprite->GetWidth(), sprite->GetHeight());
        whole.FillRect(0, 0, whole.GetWidth(), whole.GetHeight(), 0);
        sprite->DrawInterface(0, 0, 0, whole.GetWidth(), whole.GetHeight(), &whole, 0, 0, false);
        ResourceManager::Dispose(sprite);
        const i32 EDGE = 2;
        const auto isGold = [&](i32 x, i32 y) {
            if (x < left || x >= right || y < EDGE || y >= whole.GetHeight() - EDGE)
                return false;
            const u16 pixel = *whole.GetMap(x, y);
            const i32 red = part(pixel, PixelFormat.red);
            return red > 95 && red - part(pixel, PixelFormat.blue) > 30;
        };
        // Single bright grains of the leather are not part of it.
        const auto isSymbol = [&](i32 x, i32 y) {
            i32 near = 0;
            for (i32 i = 0; i < 9; ++i)
                near += isGold(x + i % 3 - 1, y + i / 3 - 1);
            return isGold(x, y) && near > 3;
        };
        i32 first = right;
        i32 last = left;
        i32 upper = whole.GetHeight();
        i32 lower = 0;
        for (i32 y = EDGE; y < whole.GetHeight() - EDGE; ++y) {
            for (i32 x = left; x < right; ++x) {
                if (!isSymbol(x, y))
                    continue;
                first = std::min(first, x);
                last = std::max(last, x);
                upper = std::min(upper, y);
                lower = std::max(lower, y);
            }
        }
        const i32 toX = (face.GetWidth() - (last - first + 1)) / 2 - first + pressed;
        const i32 toY = (face.GetHeight() - (lower - upper + 1)) / 2 - upper + pressed;
        // The shadow first.
        for (i32 shadow = 2; shadow >= 0; --shadow) {
            for (i32 y = upper; y <= lower; ++y) {
                for (i32 x = first; x <= last; ++x) {
                    const i32 atX = x + toX + shadow;
                    const i32 atY = y + toY + shadow;
                    if (!isSymbol(x, y) || atX < 0 || atX >= face.GetWidth() || atY < 0
                        || atY >= face.GetHeight())
                        continue;
                    *face.GetMap(atX, atY) = shadow ? color(16, 10, 6) : *whole.GetMap(x, y);
                }
            }
        }
    }

    Bitmap16Bit* m_looks[LOOK_COUNT];
};

// Dark while nothing is chosen. Return buys, but not while it is still held
// from before the window opened: that press may have opened it.
class TBuyButton : public TSymbolButton {
public:
    explicit TBuyButton(const TRecruitOrder& order)
        : TSymbolButton(BUY_X, TCastlePanel::BUY_ID, "iBY6432.def", 8, 56, false, KEYCODE_ENTER),
          m_order(order), m_openedAt(GameTime::Get()), m_isOldPress(false)
    {
        SetSign(platform::Button::Top, hint_line::MUST_BE_HELD);
    }
    virtual i32 Main(message& msg)
    {
        if (msg.id == MESSAGE_KEY_DOWN && msg.codeX == KEYCODE_ENTER) {
            if (!(status & WIDGET_SELECTED) && GameTime::ElapsedSince(m_openedAt) < KEY_REPEATS_WITHIN)
                m_isOldPress = true;
            if (m_isOldPress || m_order.IsEmpty() || (status & WIDGET_SELECTED))
                return MESSAGE_DISPATCH_CONSUME;
        } else if (msg.id == MESSAGE_KEY_UP && msg.codeX == KEYCODE_ENTER && m_isOldPress) {
            m_isOldPress = false;
            return MESSAGE_DISPATCH_CONSUME;
        } else if (msg.id == MESSAGE_LEFT_BUTTON_DOWN && m_order.IsEmpty()) {
            return 0;
        }
        return button::Main(msg);
    }

protected:
    virtual bool isDark() const { return m_order.IsEmpty(); }

private:
    const TRecruitOrder& m_order;
    u32 m_openedAt;
    bool m_isOldPress;
};

// What the chosen creatures cost, at the right end of the line:
//
//     | (X) Hold to recruit: 8800 o  2 u |
class TPriceLine : public TPicturePiece {
public:
    explicit TPriceLine(const TRecruitOrder& order)
        : TPicturePiece(PRICE_X, LINE_Y, PRICE_WIDTH, LINE_HEIGHT, "TStatBar.pcx", PRICE_X - 3, 0),
          m_order(order), m_icons(ResourceManager::GetSprite("smalres.def"))
    {
        hint_line::AddSign(this, platform::Button::Top, hint_line::MUST_BE_HELD,
                           hint_line::SIGN_OF_ITS_OWN);
    }
    virtual ~TPriceLine()
    {
        hint_line::RemoveSign(this);
        ResourceManager::Dispose(m_icons);
    }
    virtual i32 Main(message& msg)
    {
        return msg.id == MESSAGE_WIDGET ? TPicturePiece::Main(msg) : 0;
    }
    virtual void Draw() const
    {
        TPicturePiece::Draw();
        const bool byPad = hint_line::NoteSign(*this);
        if (m_order.IsEmpty())
            return;
        i32 cost[NUM_RESOURCES];
        m_order.Cost(cost);
        const char* const text = language::Tr(byPad ? HOMM3_CODE("castle.hold") : HOMM3_CODE("castle.recruit"));
        // Else it is on the hand.
        const bool hasSign = byPad && gAdditions.buttonHints != HINTS_ON_BUTTONS;
        const i32 signWidth = hasSign ? hint_line::SignWidth(platform::Button::Top) + GAP : 0;
        i32 wide = signWidth + smallFont->get_string_width(text);
        char number[16];
        for (i32 i = 0; i < NUM_RESOURCES; ++i) {
            if (cost[i])
                wide += GAP + smallFont->get_string_width(numberOf(cost[i], number)) + ICON_WIDTH;
        }
        Bitmap16Bit* const screen = gpWindowManager->screenBitmap;
        i32 at = parentWindow->x + x + width - 6 - wide;
        const i32 top = parentWindow->y + y;
        const hint_line::TSignBox box = { parentWindow->x + x, top, width, height };
        if (hasSign)
            at = hint_line::DrawSign(platform::Button::Top, screen, at, top + 1, hint_line::MUST_BE_HELD,
                                     &box) + GAP;
        at = write(text, at, top, font::HEADING);
        // Gold first, as the prices of the original have it.
        for (i32 i = NUM_RESOURCES - 1; i >= 0; --i) {
            if (!cost[i])
                continue;
            at = write(numberOf(cost[i], number), at + GAP, top, font::HEADING);
            m_icons->DrawInterface(i, 0, 0, m_icons->GetWidth(), m_icons->GetHeight(), screen, at + 1,
                                   top, false);
            at += ICON_WIDTH;
        }
    }

private:
    enum { GAP = 5, ICON_WIDTH = 21 };

    static const char* numberOf(i32 value, char (&buffer)[16])
    {
        sprintf(buffer, "%d", value);
        return buffer;
    }
    i32 write(const char* text, i32 at, i32 top, font::TColor textColor) const
    {
        const i32 wide = smallFont->get_string_width(text);
        smallFont->DrawBoundedString(text, gpWindowManager->screenBitmap, at, top, wide + 2, height,
                                     textColor, font::VERT_CENTER_JUSTIFIED);
        return at + wide;
    }

    const TRecruitOrder& m_order;
    CSprite* m_icons;
};

std::string costText(const i32 (&cost)[NUM_RESOURCES])
{
    std::string text;
    for (i32 i = NUM_RESOURCES - 1; i >= 0; --i) {
        if (cost[i])
            text += format_string("%s%d %s", text.empty() ? "" : ", ", cost[i], gResourceNames[i]);
    }
    return text;
}

}

bool TCastlePanel::IsWanted()
{
    return gAdditions.castleRecruiting && gpTownManager->currTown->playerOwner == giCurPlayer
        && gpCurPlayer->IsLocalHuman();
}

TCastlePanel::TCastlePanel(TCastleWindow& window)
    : m_window(window), m_order(*gpTownManager->currTown), m_row(NO_ROW), m_isOnHand(false),
      m_heldRow(NO_ROW), m_step(0), m_heldSince(0), m_stepsDone(0), m_notes(false), m_noteSince(0)
{
    m_order.Suggest();
}

void TCastlePanel::AddWidgets(std::vector<widget*>& widgets)
{
    const TLeatherPictures pictures;
    for (i32 row = 0; row < TRecruitOrder::ROW_COUNT; ++row) {
        const auto frame = std::find_if(widgets.begin(), widgets.end(), [row](const widget* at) {
            return at->id == TCastleWindow::ROW_FRAME_ID + row;
        });
        if (frame == widgets.end() || !m_order.IsOffered(row))
            continue;
        const i32 x = (*frame)->x + BAND_X;
        const i32 y = (*frame)->y + BAND_Y;
        widgets.push_back(new TChosenNumber(x, y, m_order, row));
        widgets.push_back(new TAmountArrow(x, y, m_order, row, -1));
        widgets.push_back(new TAmountArrow(x + BAND_WIDTH - ARROW_WIDTH, y, m_order, row, 1));
    }
    widgets.push_back(new TPriceLine(m_order));
    // The frame of the button in the corner, once more beside it.
    widgets.push_back(new TPicturePiece(BUY_X - 3, 552, COLUMN_WIDTH, 48, "TPCastl7.pcx", CLOSE_X - 3, 552));
    widgets.push_back(new TBuyButton(m_order));
    widgets.push_back(new TSymbolButton(CLOSE_X, DIALOG_RETURN_CLOSE, "iCN6432.def", 19, 44, true,
                                        KEYCODE_ESCAPE));
}

void TCastlePanel::Refresh()
{
    m_step = 0;
    m_order.Fit();
    show();
}

void TCastlePanel::show()
{
    for (i32 row = 0; row < TRecruitOrder::ROW_COUNT; ++row) {
        if (!m_order.IsOffered(row))
            continue;
        sprintf(gText, "%s %d", (*GameText)[GENERAL_TEXT_CREATURES_AVAILABLE_LABEL], m_order.Stock(row));
        m_window.BroadcastMessage(MESSAGE_WIDGET, widget::WIDGET_SET_TEXT,
                                  TCastleWindow::ROW_AVAILABLE_ID + row,
                                  reinterpret_cast<intptr_t>(gText));
    }
    if (!m_notes && m_row != NO_ROW)
        m_window.SetLine(textOf(m_row).c_str());
    m_window.DrawWindow(true);
}

i32 TCastlePanel::rowAt(i32 x, i32 y) const
{
    for (i32 row = 0; row < TRecruitOrder::ROW_COUNT; ++row) {
        const widget* const frame = m_window.GetWidget(TCastleWindow::ROW_FRAME_ID + row);
        if (frame && m_order.IsOffered(row) && x >= frame->x && x < frame->x + frame->width
            && y >= frame->y && y < frame->y + frame->height)
            return row;
    }
    return NO_ROW;
}

// What the line says with the mouse on a creature. A gamepad has its hints there.
std::string TCastlePanel::textOf(i32 row) const
{
    if (hint_line::Wanted())
        return "";
    const TCreatureType type = m_order.Type(row);
    const i32 chosen = m_order.Chosen(row);
    if (!chosen && m_order.Stock(row) && !m_order.HasRoom(row))
        return format_string(language::Tr("castle.no_room.help"), GetArmyName(type));
    if (!chosen)
        return format_string("%s %s", (*GameText)[GENERAL_TEXT_RECRUIT_TITLE], GetArmyName(type));
    i32 cost[NUM_RESOURCES];
    m_order.Cost(cost, &row);
    const std::string price = costText(cost);
    if (m_order.PlaceOf(row) == TRecruitOrder::VISITING_HERO)
        return format_string(language::Tr("castle.to_hero"), chosen, GetArmyName(type, chosen), price.c_str(),
                             m_order.VisitingHero()->get_name());
    return format_string(language::Tr("castle.to_garrison"), chosen, GetArmyName(type, chosen),
                         price.c_str());
}

std::string TCastlePanel::textOf(const std::vector<TRecruitOrder::TBought>& bought) const
{
    std::string list;
    i32 count = 0;
    for (const TRecruitOrder::TBought& one : bought) {
        list += format_string("%s%d %s", list.empty() ? "" : ", ", one.count, GetArmyName(one.type, one.count));
        count += one.count;
    }
    const std::string all = format_string(language::Tr("castle.recruited"), list.c_str());
    return smallFont->get_string_width(all.c_str()) <= LINE_WIDTH
        ? all
        : format_string(language::Tr("castle.recruited.count"), count);
}

void TCastlePanel::note(const std::string& text)
{
    m_notes = true;
    m_noteSince = GameTime::Get();
    m_window.SetLine(text.c_str());
    m_window.DrawWindow(true);
}

void TCastlePanel::buy()
{
    m_step = 0;
    if (m_order.IsEmpty())
        return;
    const std::string text = textOf(m_order.Buy());
    m_window.CastleBank->Update(false, false);
    note(text);
    show();
}

void TCastlePanel::hold(i32 row, i32 step)
{
    if (row == NO_ROW || m_step)
        return;
    m_notes = false;
    m_heldRow = row;
    m_step = step;
    m_heldSince = GameTime::Get();
    m_stepsDone = 0;
    if (m_order.Add(row, step))
        show();
}

// About 8 after one second, 40 after two and 100 after three.
void TCastlePanel::goOn()
{
    if (!m_step)
        return;
    const i32 held = std::min(GameTime::ElapsedSince(m_heldSince) - REPEAT_AFTER, 30000);
    if (held <= 0)
        return;
    const i32 due = held / 250 + held * (held / 4) / 20000;
    const i32 before = m_order.Chosen(m_heldRow);
    for (; m_stepsDone < due; ++m_stepsDone) {
        if (!m_order.Add(m_heldRow, m_step)) {
            m_stepsDone = due;
            break;
        }
    }
    if (m_order.Chosen(m_heldRow) != before)
        show();
}

// True on something of the panel, whose text this has written.
bool TCastlePanel::hover()
{
    i32 x;
    i32 y;
    gpMouseManager->MouseCoords(x, y);
    x -= m_window.x;
    y -= m_window.y;
    const widget* const hand = m_window.GetWidget(BUY_ID);
    const bool isOnHand = x >= hand->x && x < hand->x + hand->width && y >= hand->y && y < hand->y + hand->height;
    const i32 row = rowAt(x, y);
    const bool isNew = row != m_row || isOnHand != m_isOnHand;
    const bool isOn = row != NO_ROW || isOnHand;
    m_row = row;
    m_isOnHand = isOnHand;
    if (!isOn)
        return false;
    // The window's own comparison begins anew after this.
    gpTownManager->lastHover = NO_WIDGET_ID;
    if (!isNew)
        return true;
    m_notes = false;
    m_window.SetLine(isOnHand ? (hint_line::Wanted() ? "" : language::Tr("castle.buy.help"))
                              : textOf(row).c_str());
    m_window.ShowLine();
    return true;
}

bool TCastlePanel::Handle(message& msg)
{
    goOn();
    // The pointer has not always moved since the window opened.
    if (msg.id == MESSAGE_KEY_DOWN)
        hover();
    if (m_notes && GameTime::ElapsedSince(m_noteSince) > NOTE_STAYS) {
        m_notes = false;
        m_window.SetLine(m_row == NO_ROW ? "" : textOf(m_row).c_str());
        m_window.ShowLine();
    }
    switch (msg.id) {
    case MESSAGE_WIDGET: {
        const bool isArrow = msg.codeY >= FIRST_ARROW_ID && msg.codeY <= LAST_ARROW_ID;
        if (isArrow && (msg.codeX == widget::WIDGET_SELECT || msg.codeX == widget::WIDGET_RIGHT_SELECT))
            hold((msg.codeY - FIRST_ARROW_ID) / 2, (msg.codeY - FIRST_ARROW_ID) % 2 ? 1 : -1);
        else if (isArrow && msg.codeX == widget::WIDGET_DESELECT)
            m_step = 0;
        else if (msg.codeY == BUY_ID && msg.codeX == widget::WIDGET_DESELECT)
            buy();
        return isArrow || msg.codeY == BUY_ID;
    }
    case MESSAGE_KEY_DOWN:
        if (msg.codeX == KEYCODE_PAGE_UP || msg.codeX == KEYCODE_PAGE_DOWN)
            hold(m_row, msg.codeX == KEYCODE_PAGE_DOWN ? 1 : -1);
        return false;
    case MESSAGE_KEY_UP:
        switch (msg.codeX) {
        case KEYCODE_PAGE_UP:
        case KEYCODE_PAGE_DOWN:
            m_step = 0;
            break;
        case KEYCODE_A:
            if (m_row == NO_ROW)
                break;
            m_notes = false;
            m_order.AllOrNone(m_row);
            show();
            break;
        case KEYCODE_R:
            buy();
            break;
        case KEYCODE_H:
            if (hint_line::Wanted() && !m_order.IsEmpty())
                note(format_string(language::Tr("castle.hold.help"),
                                   platform::buttonName(platform::Button::Top)));
            break;
        }
        return false;
    case MESSAGE_MOUSE_MOVE: {
        const i32 before = m_row;
        const bool isDone = hover();
        // What a key counts is the creature it began with.
        if (m_row != before)
            m_step = 0;
        return isDone;
    }
    default:
        return false;
    }
}
