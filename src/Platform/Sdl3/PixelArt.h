// The game's picture scaled as SDL_SCALEMODE_PIXELART does, on OpenGL ES 2. There
// SDL3 takes the nearest pixel instead, and at 1.2 some come out twice as wide
// as others. The picture stays at 16 bits, which SDL3 makes 32 for every frame.
#ifndef HOMM3_PLATFORM_SDL3_PIXEL_ART_H
#define HOMM3_PLATFORM_SDL3_PIXEL_ART_H

#include "fixed_ints.h"

struct SDL_Rect;
struct SDL_Renderer;

namespace platform::window {

struct PixelArt;

// Null where the renderer is not OpenGL ES 2 or the GPU refuses. SDL may draw
// over the picture afterwards.
PixelArt* makePixelArt(SDL_Renderer* renderer, i32 width, i32 height);
void destroyPixelArt(PixelArt* art);

// Pixels of 5, 6 and 5 bits, without gaps between the lines.
bool updatePixelArt(PixelArt& art, const void* pixels);
// Out of focus, 0 to 1, at the upper and the lower edge of a part.
struct Softness {
    float atTop;
    float atBottom;
};

// In the middle of the window, as large as fits; or only these parts of the
// picture, where they lie then. With a share below 1 what is there shines
// through.
bool drawPixelArt(PixelArt& art, const ::SDL_Rect* parts = nullptr, i32 count = 0,
                  const Softness* soft = nullptr, float share = 1);

}

#endif
