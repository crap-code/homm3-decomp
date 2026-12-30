#ifndef HOMM3_LAYERS_H
#define HOMM3_LAYERS_H

#include <vector>

#include "Platform/Overlay.h"
#include "atmosphere.h"
#include "fixed_ints.h"

class Bitmap16Bit;

// The screen has two layers. Below is a place: the map, a town, a battlefield.
// It is lit (atmosphere.h). Above is the interface: windows, panels, chat, the
// pointer. No light reaches it:
//
//     interface     [window]  text  pointer
//     light       ~~~~~~~~~~~~~~~~~~~~~~~~~~
//     place       ##########################
//
// The game draws both into one picture, as the original does. Beside it lies a
// plane with a byte for every pixel: 255 is the place, 0 the interface, and
// what is between them a shadow that a window throws on the place. The plane
// goes wherever its pixels go:
//
//     picture   drawn    kept behind a window    put back    to the display
//     plane     marked   kept                    put back    to the display
//
// So nothing has to ask which windows are open. What is drawn over a place is
// marked by the one that draws it.
namespace layers {

enum { INTERFACE = 0, PLACE = 255 };

// The buffer. Places are those of the game's screen: margins are below 0.
//
// A place was drawn in this area, and whatever stood on it there is gone.
void PlaceDrawn(EAtmosphereView view, const RECT& area);
// The place shows again where a panel stood. Nothing happens without a place.
void PlaceAgain(const RECT& area);
void InterfaceDrawn(const RECT& area);
// What nobody has seen yet lies over the map: its corner, and how much of the map
// shows through each of its pixels, line by line; NULL for nothing. No light
// falls there.
void UnknownDrawn(i32 x, i32 y, i32 size, const u8* through);
// The whole buffer has another picture: a film, a loading screen, black.
void NoPlace();
// The plane at x = 0, for a shadow; NULL while the buffer is not drawn to.
u8* Row(i32 y);
// The place in the buffer.
EAtmosphereView Buffer();

// The drawing goes to another bitmap for as long as it lives.
class TElsewhere {
public:
    TElsewhere();
    ~TElsewhere();

private:
    TElsewhere(const TElsewhere&);
    TElsewhere& operator=(const TElsewhere&);
};

// A part of the plane, kept with the pixels that a window covers.
class TKept {
public:
    TKept() : m_view(ATMOSPHERE_NONE) {}
    void Grab(const RECT* areas, i32 count = 1);
    void Restore() const;

private:
    struct TPart {
        RECT area;
        std::vector<u8> shares;
    };
    void add(const RECT& area);

    std::vector<TPart> m_parts;
    EAtmosphereView m_view;
};

// Notes what is written over the place in this area while it lives: the pixels
// that change are the interface.
class TNote {
public:
    TNote(i32 x, i32 y, i32 width, i32 height, bool wanted = true);
    ~TNote();

private:
    TNote(const TNote&);
    TNote& operator=(const TNote&);

    RECT m_area;
    std::vector<u16> m_before;
};

// The numbers of the stacks are part of the battlefield, as a stack in front
// may hide one. They are marked when all of it is drawn, where they are seen.
enum { NUMBERS = 42 };
void NumberDrawn(i32 index, const Bitmap16Bit& box, i32 x, i32 y);

// The pointer lies on the display and never in the buffer.
void PointerPicture(const Bitmap16Bit& picture, u16 clear);

// The display.
//
// It got this area of the buffer.
void Shown(const RECT& area);
// It went black.
void NothingShown();
// The place that it shows, in one pixel at least.
EAtmosphereView Display();

// Where the light has to stop, from x = 0 at the left edge of the margin.
enum { STEPS = 7 };
struct TCover {
    // What the light can be seen in. It is empty below a window that hides all.
    RECT lit;
    // The interface over the light: whole in the first, and less of it in every
    // next one, as a shadow gets thinner.
    std::vector<RECT> areas[STEPS];
    // The unknown squares of the map, whole.
    std::vector<RECT> unknown;
};
// moves: the rows of a battlefield that a blow shakes; NULL if none does.
typedef void (*TRowShift)(i32 y, i32& dx, i32& dy);
const TCover& Cover(const RECT& view, TRowShift moves);

}

#endif
