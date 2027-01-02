#ifndef HOMM3_OPTIONPARTS_H
#define HOMM3_OPTIONPARTS_H

#include "Platform/Utf8.h"
#include <string>

#include "border.h"
#include "button.h"
#include "fixed_ints.h"

class Bitmap16Bit;
class Bitmap816;
class CSprite;

// The parts of the original's option windows, for windows and buttons that it
// has no picture of. All of them are cut from the installed game's pictures as
// the game runs, so a new window has the same frames, leather and gold.

// A piece of a picture at another place in the window, as a frame around
// a heading or a line.
class TPicturePiece : public border {
public:
    TPicturePiece(i32 x, i32 y, i32 width, i32 height, utf8::View image, i32 fromX, i32 fromY);
    virtual ~TPicturePiece();
    virtual void Draw() const;

private:
    Bitmap816* m_picture;
    i32 m_fromX;
    i32 m_fromY;
};

// Plain leather of any size, turned over at the picture's edge so that no
// seam shows.
class TLeatherArea : public border {
public:
    TLeatherArea(i32 x, i32 y, i32 width, i32 height);
    virtual ~TLeatherArea();
    virtual void Draw() const;

private:
    TLeatherArea(const TLeatherArea&);
    TLeatherArea& operator=(const TLeatherArea&);
    Bitmap16Bit* m_leather;
};

// The pictures that leather buttons are cut from stay loaded while one of these
// lives. Without it every piece of every button reads them from the archive
// anew. A window with several buttons holds one while it makes them.
class TLeatherPictures {
public:
    TLeatherPictures();
    ~TLeatherPictures();

private:
    TLeatherPictures(const TLeatherPictures&);
    TLeatherPictures& operator=(const TLeatherPictures&);
    Bitmap816* m_leather;
    CSprite* m_edge;
};

// A button with a text that is put together once and then only copied.
class TOptionButton : public button {
public:
    enum TKind {
        // One of several, 62 x 32, as the scroll speeds. The chosen one is
        // dimmed, as theirs.
        CHOICE,
        // The same leather in any width, for a button or a choice.
        LEATHER,
        // With small letters, for a row where a word needs them.
        SMALL_LEATHER,
        // 100 x 48, as Load Game.
        GOLD
    };
    enum { CHOICE_WIDTH = 62, CHOICE_HEIGHT = 32, GOLD_WIDTH = 100, GOLD_HEIGHT = 48 };

    TOptionButton(TKind kind, i32 x, i32 y, i32 width, i32 height, i32 id, utf8::View text,
                  i32 hotkey = 0);
    virtual ~TOptionButton();
    // The text has room in large letters on a leather button of this width.
    static bool Fits(utf8::View text, i32 width);
    virtual void Draw() const;
    void SetText(utf8::View text);
    // Looks chosen, and can still be pressed. One that is dimmed cannot.
    void SetChosen(bool chosen) { m_isChosen = chosen; }

private:
    enum { AT_REST, PRESSED, CHOSEN, LOOK_COUNT };
    TOptionButton(const TOptionButton&);
    TOptionButton& operator=(const TOptionButton&);
    void compose();

    TKind m_kind;
    bool m_isChosen;
    utf8::Text m_text;
    Bitmap16Bit* m_looks[LOOK_COUNT];
};

#endif
