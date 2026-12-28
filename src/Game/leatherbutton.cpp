#include "leatherbutton.h"

#include "bitmap16.h"
#include "bitmap816.h"
#include "font.h"
#include "resourcemanager.h"
#include "window.h"
#include "wingraph.h"
#include "winmgr.h"

u16 leather::Dark()
{
    return static_cast<u16>(RGBto16(33, 20, 8));
}

u16 leather::Light()
{
    return static_cast<u16>(RGBto16(132, 99, 49));
}

u16 leather::Gold()
{
    return static_cast<u16>(RGBto16(231, 206, 115));
}

void leather::DrawField(i32 x, i32 y, i32 width, i32 height)
{
    Bitmap16Bit* const screen = gpWindowManager->screenBitmap;
    screen->Darken(x, y, width, height);
    screen->FillRect(x, y, width, 1, Dark());
    screen->FillRect(x, y, 1, height, Dark());
    screen->FillRect(x, y + height - 1, width, 1, Light());
    screen->FillRect(x + width - 1, y, 1, height, Light());
}

// The picture is there for its size only, and is never drawn.
TLeatherButton::TLeatherButton(i32 x, i32 y, i32 width, i32 height, i32 id,
                               const char* text, i32 hotkey, bool isChoice)
    : button(x, y, width, height, id, "ovbutn3.def", 0, 1, false, hotkey),
      m_text(text), m_font(ResourceManager::GetFont("medfont.fnt")),
      m_leather(ResourceManager::GetBitmap816("diboxbck.pcx")), m_isChoice(isChoice)
{
}

TLeatherButton::~TLeatherButton()
{
    ResourceManager::Dispose(m_font);
    ResourceManager::Dispose(m_leather);
}

void TLeatherButton::Draw() const
{
    if (!(status & WIDGET_DRAWN))
        return;
    Bitmap16Bit* const screen = gpWindowManager->screenBitmap;
    const i32 left = parentWindow->x + x;
    const i32 top = parentWindow->y + y;
    const bool pressed = (status & WIDGET_SELECTED) != 0;
    const bool chosen = m_isChoice && (status & (WIDGET_DIMMED | WIDGET_DIMMED_NODRAW)) != 0;
    // The leather below: a button is drawn again when it is pressed.
    m_leather->Draw(0, 0, width, height, screen, left, top, false);
    leather::DrawField(left, top, width, height);
    if (chosen) {
        screen->FrameRect(left, top, width, height, leather::Gold());
        screen->FrameRect(left + 1, top + 1, width - 2, height - 2,
                          static_cast<u16>(RGBto16(255, 248, 231)));
    } else if (!m_isChoice) {
        screen->FrameRect(left + 1, top + 1, width - 2, height - 2,
                          pressed ? leather::Gold() : leather::Light());
    }
    m_font->DrawBoundedString(m_text.c_str(), screen, left + pressed, top - 1 + pressed, width,
                              height, chosen || pressed || !m_isChoice ? font::PRIMARY : font::PRIMARY_DIM,
                              font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED);
}

namespace {

// As sysopchk.def and the text beside it.
const i32 BOX_WIDTH = 32;
const i32 BOX_HEIGHT = 24;
const i32 TEXT_LEFT = 36;

}

TOpeningLine::TOpeningLine(i32 x, i32 y, i32 width, i32 id, const char* text)
    : button(x, y, width, BOX_HEIGHT, id, "ovbutn3.def", 0, 1, false, 0), m_text(text),
      m_font(ResourceManager::GetFont("medfont.fnt")),
      m_leather(ResourceManager::GetBitmap816("diboxbck.pcx"))
{
}

TOpeningLine::~TOpeningLine()
{
    ResourceManager::Dispose(m_font);
    ResourceManager::Dispose(m_leather);
}

void TOpeningLine::Draw() const
{
    if (!(status & WIDGET_DRAWN))
        return;
    Bitmap16Bit* const screen = gpWindowManager->screenBitmap;
    const i32 left = parentWindow->x + x;
    const i32 top = parentWindow->y + y;
    const bool pressed = (status & WIDGET_SELECTED) != 0;
    m_leather->Draw(0, 0, BOX_WIDTH, BOX_HEIGHT, screen, left, top, false);
    leather::DrawField(left, top, BOX_WIDTH, BOX_HEIGHT);
    // The arrow gets shorter by the column, over its own shadow.
    const i32 HALF = 6;
    const i32 arrow = left + BOX_WIDTH / 2 - HALF / 2 + pressed;
    const i32 middle = top + BOX_HEIGHT / 2 + pressed;
    for (i32 shift = 1; shift >= 0; --shift) {
        for (i32 i = 0; i < HALF; ++i)
            screen->FillRect(arrow + i + shift, middle - (HALF - i) + shift, 1, 2 * (HALF - i),
                             shift ? leather::Dark() : leather::Gold());
    }
    m_font->DrawBoundedString(m_text.c_str(), screen, left + TEXT_LEFT, top, width - TEXT_LEFT,
                              height, font::PRIMARY, font::VERT_CENTER_JUSTIFIED);
}
