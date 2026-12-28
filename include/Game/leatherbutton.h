#ifndef HOMM3_LEATHERBUTTON_H
#define HOMM3_LEATHERBUTTON_H

#include <string>

#include "button.h"
#include "fixed_ints.h"

// The fields and buttons on the brown leather of the options, for what the
// original has no picture of.
namespace leather {

u16 Dark();
u16 Light();
u16 Gold();
// A darker field with an edge that looks pressed in.
void DrawField(i32 x, i32 y, i32 width, i32 height);

}

class Bitmap816;
class font;

// A button with a text on such a field. One choice of several has a bright
// frame while it is dimmed, which means chosen, as the speeds of System Options.
class TLeatherButton : public button {
public:
    TLeatherButton(i32 x, i32 y, i32 width, i32 height, i32 id, const char* text,
                   i32 hotkey = 0, bool isChoice = false);
    virtual ~TLeatherButton();
    virtual void Draw() const;
    void SetText(const char* text) { m_text = text; }

private:
    std::string m_text;
    font* m_font;
    Bitmap816* m_leather;
    bool m_isChoice;
};

// A line among check boxes that opens a window: an arrow stands in place of the
// mark. The whole line takes the click.
//
//     [ v ]  Quick Combat
//     [ > ]  More Options
class TOpeningLine : public button {
public:
    TOpeningLine(i32 x, i32 y, i32 width, i32 id, const char* text);
    virtual ~TOpeningLine();
    virtual void Draw() const;
    void SetText(const char* text) { m_text = text; }

private:
    std::string m_text;
    font* m_font;
    Bitmap816* m_leather;
};

#endif
