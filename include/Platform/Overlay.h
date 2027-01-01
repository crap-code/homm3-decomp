#ifndef HOMM3_PLATFORM_OVERLAY_H
#define HOMM3_PLATFORM_OVERLAY_H

#include "fixed_ints.h"
#include "PlatformTypes.h"
#include "Platform/Rect.h"

// Light that the game puts over its finished picture. The picture is 16-bit
// and sharp; what lies on it is drawn by the graphics card, in the display's
// own resolution, with soft edges:
//
//     screen (565) --displace--> copy --> sharp picture on the display
//                                              |
//                                            paint: glows, smoke, bolts
//                                              |
//                                         pictureAgain: windows on top
//
// Places are those of the whole screen: x = 0 is the left edge of its margin.
namespace platform {

struct OverlayPoint {
    float x;
    float y;
    float u;
    float v;
    u32 color;  // 0xAARRGGBB
};

enum OverlayBlend {
    overlayBlends,     // under = under * (1 - alpha) + color * alpha
    overlayAdds,       // under = under + color * alpha
    overlayMultiplies  // under = under * (color + 1 - alpha), so up to twice as light
};

enum { overlayNoTexture = -1, OVERLAY_TEXTURES = 13, OVERLAY_STAMPS = 4 };

class OverlayPainter {
public:
    virtual ~OverlayPainter() {}
    // Pixels are 0xAARRGGBB, smoothed when they are drawn larger. A texture
    // repeats where a place in it is beyond 0 to 1.
    virtual void setTexture(i32 index, i32 width, i32 height, const u32* pixels) = 0;
    // What follows is drawn only in here.
    virtual void clip(const RECT& area) = 0;
    // Three corners make a triangle.
    virtual void triangles(i32 texture, OverlayBlend blend, const OverlayPoint* points,
                           i32 pointCount, const i32* corners, i32 cornerCount) = 0;
    // The picture out of focus, in this strength (0 to 1) at the top and at the
    // bottom of the area.
    virtual void blur(const RECT& area, float atTop, float atBottom) = 0;
    // The pixels of the sharp picture, line after line.
    virtual const u16* picture() const = 0;
    // It over all that was painted, in these areas; share is 1 for nothing else
    // to be seen there.
    virtual void pictureAgain(const RECT* areas, i32 count, float share) = 0;
    // A stamp is painted once and then put in many places of the same frame:
    //
    //     beginStamp ---> triangles, in a square with these sides ---> endStamp
    //     stamp, stamp, stamp
    //
    // It is clear at first, and only triangles that blend may go into it. False
    // if there is none; then nothing has begun.
    virtual bool beginStamp(i32 index, float side) = 0;
    virtual void endStamp() = 0;
    virtual void stamp(i32 index, float left, float top, float side) = 0;
};

class Overlay {
public:
    virtual ~Overlay() {}
    // Milliseconds between two pictures while the light moves by itself; 0
    // while there is none, and then nothing below is called.
    virtual i32 period() = 0;
    // For a new graphics device.
    virtual void makeTextures(OverlayPainter& painter) = 0;
    // Whether displace has something to move, in a copy of the screen.
    virtual bool displaces() = 0;
    virtual void displace(u16* pixels, i32 width, i32 height) = 0;
    virtual void paint(OverlayPainter& painter) = 0;
};

// NULL for none. It is called on the main thread, whenever a picture is shown,
// and so in the middle of the game's work: it may read only what it keeps.
void setOverlay(Overlay* overlay);

// How bright the display is lit, 0 to 1. Always 1 where the system does not
// tell, and on a television.
float displayBrightness();

// The game's clock without moving it on, in milliseconds.
u32 overlayClock();

}

#endif
