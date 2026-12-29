#ifndef HOMM3_CLEARTEXT_H
#define HOMM3_CLEARTEXT_H

#include <vector>

#include "Platform/Overlay.h"
#include "fixed_ints.h"

class Bitmap16Bit;

// What is to be read or pointed with, and not lit: chat, the numbers of the
// stacks, the pointer, the gems of the map's frame. The light falls on all of
// the picture; then these pixels are shown once more as they are.
//
//     drawn          noted                          after the light
//     Red: hello --> the pixels that changed   --> Red: hello
//
// A pixel is shown again only while the picture still has the color that was
// noted there. So nobody has to tell when a text goes, or when something else
// covers it.
namespace clear_text {

enum {
    CHAT,
    POINTER,
    GEMS,
    FIRST_NUMBER = GEMS + 4,
    PLACES = FIRST_NUMBER + 42
};

// Notes what is drawn into this area of the game's buffer while it lives.
class TNote {
public:
    // wanted: whether anything will be drawn.
    TNote(i32 place, i32 x, i32 y, i32 width, i32 height, bool wanted);
    ~TNote();

private:
    TNote(const TNote&);
    TNote& operator=(const TNote&);

    i32 m_place;
    std::vector<u16> m_before;
    std::vector<u8> m_had;  // what was noted there before
};

// Notes a picture that lies there, without what has the color clear. The place
// of the pointer is known without it.
void Note(i32 place, const Bitmap16Bit& picture, i32 x, i32 y, i32 clear = -1);
void Forget(i32 place);

// shaken: the picture is moved row by row, as a battle that a blow shakes.
void ShowAgain(platform::OverlayPainter& painter, bool shaken);

}

#endif
