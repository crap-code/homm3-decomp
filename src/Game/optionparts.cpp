#include "optionparts.h"

#include <string.h>

#include "bitmap16.h"
#include "bitmap816.h"
#include "csprite.h"
#include "font.h"
#include "resourcemanager.h"
#include "window.h"
#include "wingraph.h"
#include "winmgr.h"

namespace {

const utf8::View OPTIONS_PICTURE = "SysOpBck.pcx";

struct TShade {
    i32 red;
    i32 green;
    i32 blue;
    i32 sum() const { return red + green + blue; }
};

TShade shade(i32 red, i32 green, i32 blue)
{
    TShade result = { red, green, blue };
    return result;
}

i32 component(u16 pixel, u32 mask)
{
    return mask ? static_cast<i32>((pixel & mask) * 255 / mask) : 0;
}

TShade shadeOf(u16 pixel)
{
    return shade(component(pixel, PixelFormat.red), component(pixel, PixelFormat.green),
                 component(pixel, PixelFormat.blue));
}

i32 atMost255(i32 value)
{
    return value > 255 ? 255 : value;
}

u16 pixelOf(const TShade& color)
{
    return static_cast<u16>(RGBto16(atMost255(color.red), atMost255(color.green),
                                    atMost255(color.blue)));
}

// Between two colors, at a part of 256.
u16 between(const TShade& from, const TShade& to, i32 part)
{
    return pixelOf(shade(from.red + (to.red - from.red) * part / 256,
                         from.green + (to.green - from.green) * part / 256,
                         from.blue + (to.blue - from.blue) * part / 256));
}

void cutPicture(utf8::View image, i32 fromX, i32 fromY, i32 width, i32 height, Bitmap16Bit& to,
                i32 x, i32 y)
{
    Bitmap816* const picture = ResourceManager::GetBitmap816(image);
    if (!picture)
        return;
    picture->Draw(fromX, fromY, width, height, &to, x, y, false);
    ResourceManager::Dispose(picture);
}

void cutFrame(utf8::View image, i32 frame, i32 fromX, i32 fromY, i32 width, i32 height,
              Bitmap16Bit& to, i32 x, i32 y)
{
    CSprite* const sprite = ResourceManager::GetSprite(image);
    if (!sprite)
        return;
    if (frame < sprite->GetNumFrames())
        sprite->DrawInterface(frame, fromX, fromY, width, height, &to, x, y, false);
    ResourceManager::Dispose(sprite);
}

// A text as a font has it: which pixels are the letters and which the shadow.
class TTextShape {
public:
    TTextShape(utf8::View text, utf8::View fontName, i32 width, i32 height)
        : m_bitmap(width, height), m_left(width), m_right(0), m_top(height), m_bottom(0)
    {
        m_nothing = static_cast<u16>(RGBto16(255, 0, 255));
        m_bitmap.FillRect(0, 0, width, height, m_nothing);
        font* const letters = ResourceManager::GetFont(fontName);
        letters->DrawBoundedString(text, &m_bitmap, 0, 0, width, height, font::PRIMARY,
                                   font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED);
        ResourceManager::Dispose(letters);
        for (i32 y = 0; y < height; ++y) {
            for (i32 x = 0; x < width; ++x) {
                if (!isLetter(x, y))
                    continue;
                if (x < m_left) m_left = x;
                if (x > m_right) m_right = x;
                if (y < m_top) m_top = y;
                if (y > m_bottom) m_bottom = y;
            }
        }
    }
    i32 width() const { return m_bitmap.GetWidth(); }
    i32 height() const { return m_bitmap.GetHeight(); }
    bool isDrawn(i32 x, i32 y) const { return *m_bitmap.GetMap(x, y) != m_nothing; }
    bool isLetter(i32 x, i32 y) const
    {
        return isDrawn(x, y) && shadeOf(*m_bitmap.GetMap(x, y)).sum() > 200;
    }
    // How far to move the text so that its letters are in the middle. A font
    // leaves more room after a letter than before it, and below it.
    i32 toMiddleX() const { return (width() - 1 - m_right - m_left) / 2; }
    i32 toMiddleY() const { return (height() - 1 - m_bottom - m_top) / 2; }
    // How far a pixel is from the top left of the text to the bottom right, of 256.
    i32 across(i32 x, i32 y) const
    {
        return ((x - m_left) * 154 / (m_right > m_left ? m_right - m_left : 1)
                + (y - m_top) * 102 / (m_bottom > m_top ? m_bottom - m_top : 1));
    }

private:
    Bitmap16Bit m_bitmap;
    u16 m_nothing;
    i32 m_left;
    i32 m_right;
    i32 m_top;
    i32 m_bottom;
};

const i32 LEATHER_EDGE = 3;

// The text of HIGH and LOW: gold that shines in the middle, and nearly white
// when it is chosen.
void writeOnLeather(Bitmap16Bit& face, utf8::View text, utf8::View fontName, bool chosen, i32 shift)
{
    const i32 EDGE = LEATHER_EDGE;
    const TTextShape shape(text, fontName, face.GetWidth() - 2 * EDGE, face.GetHeight());
    // One letter for the height, so that an accent moves no text of a row.
    const TTextShape capital("H", fontName, face.GetWidth() - 2 * EDGE, face.GetHeight());
    const i32 toRight = EDGE + shape.toMiddleX() + shift;
    const i32 down = capital.toMiddleY() + shift;
    for (i32 y = 0; y < shape.height(); ++y) {
        for (i32 x = 0; x < shape.width(); ++x) {
            const i32 toX = x + toRight;
            const i32 toY = y + down;
            if (!shape.isDrawn(x, y) || toX < 0 || toX >= face.GetWidth() || toY < 0
                    || toY >= face.GetHeight())
                continue;
            u16 color = 0;
            if (shape.isLetter(x, y)) {
                const i32 across = shape.across(x, y);
                const i32 light = across < 96 ? 128 + across * 4 / 3 : 256 - (across - 96) * 3 / 2;
                color = chosen ? pixelOf(shade(255, 255, 230))
                               : between(shade(222, 189, 107), shade(255, 252, 222),
                                         light < 0 ? 0 : light);
            }
            *face.GetMap(toX, toY) = color;
        }
    }
}

// The edge of a choice, around a button that may be wider or lower.
void putEdge(Bitmap16Bit& face, utf8::View image, i32 frame, i32 imageWidth)
{
    const i32 EDGE = 4;
    const i32 width = face.GetWidth();
    const i32 height = face.GetHeight();
    const i32 middle = imageWidth - 2 * EDGE;
    for (i32 x = EDGE; x < width - EDGE; x += middle) {
        const i32 part = width - EDGE - x < middle ? width - EDGE - x : middle;
        cutFrame(image, frame, EDGE, 0, part, EDGE, face, x, 0);
        cutFrame(image, frame, EDGE, TOptionButton::CHOICE_HEIGHT - EDGE, part, EDGE, face, x,
                 height - EDGE);
    }
    const i32 lower = TOptionButton::CHOICE_HEIGHT / 2;
    for (i32 right = 0; right < 2; ++right) {
        const i32 from = right ? imageWidth - EDGE : 0;
        const i32 to = right ? width - EDGE : 0;
        cutFrame(image, frame, from, 0, EDGE, height - lower, face, to, 0);
        cutFrame(image, frame, from, lower, EDGE, lower, face, to, height - lower);
    }
}

// Letters of the original's gold buttons. The upper row of the letter is where
// its black begins; the light edge to its right and below comes with it. The
// count of black pixels tells a picture with other letters, as those of another
// language.
struct TGoldLetter {
    char letter;
    utf8::View image;
    i32 left;
    i32 right;
    i32 top;
    i32 black;
};

const TGoldLetter g_goldLetters[] = {
    { 'A', "sosave.def", 39, 50, 28, 38 },    { 'C', "sorstrt.def", 18, 28, 28, 38 },
    { 'D', "soquit.def", 10, 21, 27, 53 },    { 'E', "soquit.def", 22, 32, 27, 51 },
    { 'F', "codefaul.def", 36, 45, 19, 42 },  { 'G', "sosave.def", 27, 38, 28, 48 },
    { 'I', "soquit.def", 41, 46, 9, 27 },     { 'K', "soquit.def", 44, 55, 27, 60 },
    { 'L', "codefaul.def", 67, 76, 19, 33 },  { 'M', "sosave.def", 51, 64, 28, 76 },
    { 'N', "soretrn.def", 74, 85, 9, 51 },    { 'O', "soquit.def", 67, 78, 27, 50 },
    { 'P', "soquit.def", 80, 90, 27, 43 },    { 'R', "soretrn.def", 15, 25, 9, 56 },
    { 'S', "soquit.def", 34, 42, 27, 43 },    { 'T', "soquit.def", 56, 66, 27, 38 },
    { 'U', "soquit.def", 28, 40, 9, 35 }
};
const i32 GOLD_LETTER_HEIGHT = 13;
const i32 BLACK = 170;
const i32 LINE_STEP = 18;
// Between the gold button's edges.
const i32 GOLD_ROOM = 88;

const TGoldLetter* goldLetter(char letter)
{
    for (u32 i = 0; i < sizeof(g_goldLetters) / sizeof(g_goldLetters[0]); ++i)
        if (g_goldLetters[i].letter == letter)
            return &g_goldLetters[i];
    return NULL;
}

bool isUnchanged(const TGoldLetter& letter)
{
    Bitmap16Bit source(TOptionButton::GOLD_WIDTH, TOptionButton::GOLD_HEIGHT);
    source.FillRect(0, 0, source.GetWidth(), source.GetHeight(), 0);
    cutFrame(letter.image, 1, 0, 0, source.GetWidth(), source.GetHeight(), source, 0, 0);
    i32 black = 0;
    for (i32 y = letter.top; y < letter.top + GOLD_LETTER_HEIGHT; ++y)
        for (i32 x = letter.left; x <= letter.right; ++x)
            black += shadeOf(*source.GetMap(x, y)).sum() < BLACK;
    // Colors of 16 bits round a few pixels to the other side.
    return black >= letter.black - 5 && black <= letter.black + 5;
}

i32 goldWidth(const utf8::Text& line)
{
    i32 width = 0;
    for (u32 i = 0; i < line.size(); ++i) {
        const TGoldLetter* const letter = goldLetter(line.bytes()[i]);
        width += letter->right - letter->left + 1;
    }
    return width;
}

void putGoldLetter(Bitmap16Bit& plate, const TGoldLetter& letter, i32 left, i32 top, bool pressed)
{
    Bitmap16Bit source(TOptionButton::GOLD_WIDTH, TOptionButton::GOLD_HEIGHT);
    source.FillRect(0, 0, source.GetWidth(), source.GetHeight(), 0);
    cutFrame(letter.image, 1, 0, 0, source.GetWidth(), source.GetHeight(), source, 0, 0);
    for (i32 x = 0; x <= letter.right - letter.left; ++x) {
        // The bare gold above the text of the same column.
        TShade gold = shade(0, 0, 0);
        const i32 ROWS = 3;
        for (i32 y = 5; y < 5 + ROWS; ++y) {
            const TShade part = shadeOf(*source.GetMap(letter.left + x, y));
            gold = shade(gold.red + part.red, gold.green + part.green, gold.blue + part.blue);
        }
        gold = shade(gold.red / ROWS, gold.green / ROWS, gold.blue / ROWS);
        if (!gold.sum())
            continue;
        for (i32 y = 0; y < GOLD_LETTER_HEIGHT; ++y) {
            const u16 pixel = *source.GetMap(letter.left + x, letter.top + y);
            const TShade color = shadeOf(pixel);
            const bool isDark = color.sum() * 5 < gold.sum() * 4;
            if (!isDark && color.blue <= gold.blue + 45)
                continue;
            u16* const to = plate.GetMap(left + x, top + y);
            if (!pressed) {
                *to = pixel;
                continue;
            }
            // As much darker or lighter than the gold of the pressed button.
            const TShade under = shadeOf(*to);
            const i32 part = isDark ? color.sum() * 256 / gold.sum() : 371;
            *to = pixelOf(shade(under.red * part / 256, under.green * part / 256,
                                under.blue * part / 256));
        }
    }
}

// The words in one line, or in two if they do not fit.
void splitWords(const utf8::Text& text, utf8::Text& first, utf8::Text& second)
{
    first = text;
    second = "";
    const size_t space = text.find(' ');
    if (space == utf8::Text::npos)
        return;
    first = text.substr(0, space);
    second = text.substr(space + 1);
}

bool writeInGoldLetters(Bitmap16Bit& plate, const utf8::Text& text, bool pressed)
{
    utf8::Text lines[2];
    splitWords(text, lines[0], lines[1]);
    const i32 count = lines[1].empty() ? 1 : 2;
    for (i32 i = 0; i < count; ++i) {
        for (u32 at = 0; at < lines[i].size(); ++at) {
            const TGoldLetter* const letter = goldLetter(lines[i].bytes()[at]);
            if (!letter || !isUnchanged(*letter))
                return false;
        }
        if (goldWidth(lines[i]) > GOLD_ROOM)
            return false;
    }
    for (i32 i = 0; i < count; ++i) {
        i32 left = (plate.GetWidth() - goldWidth(lines[i])) / 2 + pressed;
        const i32 top = (count == 1 ? 19 : 10 + i * LINE_STEP) + pressed;
        for (u32 at = 0; at < lines[i].size(); ++at) {
            const TGoldLetter* const letter = goldLetter(lines[i].bytes()[at]);
            putGoldLetter(plate, *letter, left, top, pressed);
            left += letter->right - letter->left + 1;
        }
    }
    return true;
}

// Default without its text. The rows above and below stand in for it, turned
// over so that no edge shows.
void makeGoldPlate(Bitmap16Bit& plate, bool pressed)
{
    const i32 width = plate.GetWidth();
    cutFrame("codefaul.def", !pressed, 0, 0, width, plate.GetHeight(), plate, 0, 0);
    const i32 TEXT_TOP = 17;
    const i32 TEXT_MIDDLE = 25;
    const i32 TEXT_BOTTOM = 33;
    const i32 EDGE = 6;
    for (i32 y = TEXT_TOP; y < TEXT_BOTTOM; ++y) {
        const i32 from = y < TEXT_MIDDLE ? 2 * TEXT_TOP - 1 - y : 2 * TEXT_BOTTOM - 1 - y;
        memcpy(plate.GetMap(EDGE + pressed, y + pressed), plate.GetMap(EDGE + pressed, from + pressed),
               (width - 2 * EDGE) * sizeof(u16));
    }
}

void writeOnGold(Bitmap16Bit& plate, const utf8::Text& text, bool pressed)
{
    if (writeInGoldLetters(plate, text, pressed))
        return;
    // Another language: the game's font, which has its shadow where the
    // original's letters have their light edge. Twice, as those are bold.
    font* const letters = ResourceManager::GetFont("medfont.fnt");
    const bool fits = letters->longest_word_length(text) < GOLD_ROOM;
    ResourceManager::Dispose(letters);
    const TTextShape shape(text, fits ? utf8::View("medfont.fnt") : utf8::View("smalfont.fnt"), GOLD_ROOM, plate.GetHeight() - 8);
    const u16 light = pressed ? pixelOf(shade(190, 175, 130)) : pixelOf(shade(246, 240, 220));
    for (i32 letters = 0; letters < 2; ++letters) {
        for (i32 y = 0; y < shape.height(); ++y) {
            for (i32 x = 0; x < shape.width(); ++x) {
                if (!shape.isDrawn(x, y) || shape.isLetter(x, y) != (letters != 0))
                    continue;
                const i32 left = x + (plate.GetWidth() - GOLD_ROOM) / 2 + pressed;
                const i32 top = y + 4 + pressed;
                if (letters)
                    *plate.GetMap(left, top) = 0;
                *plate.GetMap(left + 1, top) = letters ? 0 : light;
            }
        }
    }
}

}

TPicturePiece::TPicturePiece(i32 x, i32 y, i32 width, i32 height, utf8::View image, i32 fromX,
                             i32 fromY)
    : border(x, y, width, height, NO_WIDGET_ID, widget::BORDER),
      m_picture(ResourceManager::GetBitmap816(image)), m_fromX(fromX), m_fromY(fromY)
{
}

TPicturePiece::~TPicturePiece()
{
    ResourceManager::Dispose(m_picture);
}

void TPicturePiece::Draw() const
{
    if (m_picture)
        m_picture->Draw(m_fromX, m_fromY, width, height, gpWindowManager->screenBitmap,
                        parentWindow->x + x, parentWindow->y + y, false);
}

// Plain leather is widest beside the check boxes of System Options.
TLeatherArea::TLeatherArea(i32 x, i32 y, i32 width, i32 height)
    : border(x, y, width, height, NO_WIDGET_ID, widget::BORDER),
      m_leather(new Bitmap16Bit(width, height))
{
    const i32 WIDTH = 176;
    const i32 HEIGHT = 180;
    Bitmap16Bit plain(WIDTH, HEIGHT);
    plain.FillRect(0, 0, plain.GetWidth(), plain.GetHeight(), 0);
    cutPicture(OPTIONS_PICTURE, 284, 56, WIDTH, HEIGHT, plain, 0, 0);
    for (i32 row = 0; row < height; ++row) {
        const i32 fromY = row % (2 * HEIGHT);
        for (i32 column = 0; column < width; ++column) {
            const i32 fromX = column % (2 * WIDTH);
            *m_leather->GetMap(column, row) =
                *plain.GetMap(fromX < WIDTH ? fromX : 2 * WIDTH - 1 - fromX,
                              fromY < HEIGHT ? fromY : 2 * HEIGHT - 1 - fromY);
        }
    }
}

TLeatherArea::~TLeatherArea()
{
    delete m_leather;
}

void TLeatherArea::Draw() const
{
    m_leather->Draw(0, 0, width, height, gpWindowManager->screenBitmap, parentWindow->x + x,
                    parentWindow->y + y, false);
}

TLeatherPictures::TLeatherPictures()
    : m_leather(ResourceManager::GetBitmap816(OPTIONS_PICTURE)),
      m_edge(ResourceManager::GetSprite("sysopb9.def"))
{
}

TLeatherPictures::~TLeatherPictures()
{
    if (m_leather)
        ResourceManager::Dispose(m_leather);
    if (m_edge)
        ResourceManager::Dispose(m_edge);
}

// The picture is there for its size only, and is never drawn.
TOptionButton::TOptionButton(TKind kind, i32 x, i32 y, i32 width, i32 height, i32 id,
                             utf8::View text, i32 hotkey)
    : button(x, y, width, height, id, "ovbutn3.def", 0, 1, false, hotkey), m_kind(kind),
      m_isChosen(false),
      m_text(text)
{
    for (i32 i = 0; i < LOOK_COUNT; ++i)
        m_looks[i] = new Bitmap16Bit(width, height);
    compose();
}

TOptionButton::~TOptionButton()
{
    for (i32 i = 0; i < LOOK_COUNT; ++i)
        delete m_looks[i];
}

bool TOptionButton::Fits(utf8::View text, i32 width)
{
    font* const letters = ResourceManager::GetFont("medfont.fnt");
    const bool fits = letters->get_string_width(text) <= width - 2 * LEATHER_EDGE;
    ResourceManager::Dispose(letters);
    return fits;
}

void TOptionButton::SetText(utf8::View text)
{
    m_text = text;
    compose();
}

void TOptionButton::compose()
{
    const TLeatherPictures pictures;
    for (i32 look = 0; look < LOOK_COUNT; ++look) {
        Bitmap16Bit& face = *m_looks[look];
        const bool pressed = look == PRESSED;
        if (m_kind == GOLD) {
            makeGoldPlate(face, pressed);
            writeOnGold(face, m_text, pressed);
            continue;
        }
        if (m_kind == CHOICE) {
            // The empty place of the slowest scrolling.
            cutPicture(OPTIONS_PICTURE, 28, 210, width, height, face, 0, 0);
            if (look != AT_REST)
                putEdge(face, "sysopb9.def", look, CHOICE_WIDTH);
        } else {
            // Leather as dark as those places, which are not as wide.
            cutPicture(OPTIONS_PICTURE, 246, 270, width, height < 28 ? height : 28, face, 0, 0);
            if (height > 28)
                cutPicture(OPTIONS_PICTURE, 246, 243, width, height - 28 < 24 ? height - 28 : 24,
                           face, 0, 28);
            for (i32 y = 0; y < height; ++y) {
                for (i32 x = 0; x < width; ++x) {
                    const TShade color = shadeOf(*face.GetMap(x, y));
                    *face.GetMap(x, y) = pixelOf(shade(color.red * 7 / 10, color.green * 7 / 10,
                                                       color.blue * 7 / 10));
                }
            }
            putEdge(face, "sysopb9.def", look, CHOICE_WIDTH);
        }
        writeOnLeather(face, m_text, m_kind == SMALL_LEATHER ? utf8::View("smalfont.fnt") : utf8::View("medfont.fnt"),
                       look == CHOSEN, pressed);
    }
}

void TOptionButton::Draw() const
{
    if (!(status & WIDGET_DRAWN))
        return;
    const bool isChosen = m_isChosen
        || (m_kind != GOLD && (status & (WIDGET_DIMMED | WIDGET_DIMMED_NODRAW)) != 0);
    const i32 look = isChosen ? CHOSEN : status & WIDGET_SELECTED ? PRESSED : AT_REST;
    m_looks[look]->Draw(0, 0, width, height, gpWindowManager->screenBitmap, parentWindow->x + x,
                        parentWindow->y + y, false);
}
