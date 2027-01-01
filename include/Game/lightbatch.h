#ifndef HOMM3_LIGHTBATCH_H
#define HOMM3_LIGHTBATCH_H

#include "fixed_ints.h"
#include "Platform/Overlay.h"

// The textures of the smooth effects, all made by the game itself.
enum ELightTexture {
    LIGHT_PLAIN = platform::overlayNoTexture,
    LIGHT_GLOW = 0,   // round, bright in the middle
    LIGHT_LINE,       // bright along the middle row
    LIGHT_SMOKE,      // a puff
    LIGHT_CLOUD,      // a large torn cloud
    LIGHT_RAY,        // a beam that fades at its end
    LIGHT_RING,       // a soft circle
    LIGHT_VIGNETTE,   // dark at the edges, darkest in the corners
    LIGHT_POOL,       // to multiply with: brighter in the middle, up to twice
    LIGHT_WAVES,      // a net of bright lines that repeats on all sides
    LIGHT_FIRE,       // a torn puff with a hot middle
    LIGHT_ROCK,       // a lump with a lit side
    LIGHT_SHARD,      // a crystal that points up
    LIGHT_TEXTURES
};

inline u32 lightColor(u32 rgb, float alpha)
{
    const float full = alpha <= 0 ? 0 : alpha >= 1 ? 255 : alpha * 255;
    return (rgb & 0xffffff) | (static_cast<u32>(full + 0.5f) << 24);
}

// Collects shapes and hands them over together, in arrays that are made once.
// Another texture or another way to blend sends what there is.
class TLightBatch {
public:
    TLightBatch() : m_painter(NULL), m_left(0), m_leftOutside(0), m_texture(LIGHT_PLAIN),
                    m_blend(platform::overlayAdds), m_points(0), m_corners(0),
                    m_begun(0) {}

    // Game places count from the game's own screen, right of the margin.
    void Begin(platform::OverlayPainter& painter, float left);
    void Flush();
    void Use(i32 texture, platform::OverlayBlend blend);
    // Another number after each Begin: a stamp lasts only until the next.
    u32 Begun() const { return m_begun; }
    // What is painted between the two goes into a stamp (Platform/Overlay.h),
    // with its corner at 0, 0.
    bool BeginStamp(i32 index, float side);
    void EndStamp();
    void Stamp(i32 index, float left, float top, float side);

    void Glow(float x, float y, float radiusX, float radiusY, u32 color);
    void Turned(float x, float y, float halfWidth, float halfHeight, float angle, u32 color);
    void Rect(float left, float top, float right, float bottom, u32 atTop, u32 atBottom);
    void Quad(const platform::OverlayPoint (&corners)[4]);
    void Side(const platform::OverlayPoint (&corners)[3]);
    // A line of points with the texture across it. taper is the width at its end.
    void Strip(const float* x, const float* y, i32 count, float halfWidth, float taper, u32 color);

private:
    enum { POINTS = 4096, CORNERS = 6 * POINTS / 4 + 1024 };
    bool Reserve(i32 points, i32 corners);
    void Add(float x, float y, float u, float v, u32 color);

    platform::OverlayPainter* m_painter;
    float m_left;
    float m_leftOutside;  // while a stamp is painted
    i32 m_texture;
    platform::OverlayBlend m_blend;
    i32 m_points;
    i32 m_corners;
    u32 m_begun;
    platform::OverlayPoint m_point[POINTS];
    i32 m_corner[CORNERS];
};

void MakeLightTextures(platform::OverlayPainter& painter);

#endif
