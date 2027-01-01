#include "lightbatch.h"

#include <math.h>
#include <stdlib.h>

#include <algorithm>
#include <cmath>
#include <vector>

using platform::OverlayPoint;

// The game's compilers may keep more digits than a float has; here they go.
static OverlayPoint point(float x, float y, float u, float v, u32 color)
{
    const OverlayPoint made = { x, y, u, v, color };
    return made;
}

void TLightBatch::Begin(platform::OverlayPainter& painter, float left)
{
    m_painter = &painter;
    m_left = left;
    m_points = m_corners = 0;
    ++m_begun;
}

bool TLightBatch::BeginStamp(i32 index, float side)
{
    Flush();
    if (!m_painter->beginStamp(index, side))
        return false;
    m_leftOutside = m_left;
    m_left = 0;
    return true;
}

void TLightBatch::EndStamp()
{
    Flush();
    m_painter->endStamp();
    m_left = m_leftOutside;
}

void TLightBatch::Stamp(i32 index, float left, float top, float side)
{
    Flush();
    m_painter->stamp(index, left + m_left, top, side);
}

void TLightBatch::Flush()
{
    if (m_painter && m_corners)
        m_painter->triangles(m_texture, m_blend, m_point, m_points, m_corner, m_corners);
    m_points = m_corners = 0;
}

void TLightBatch::Use(i32 texture, platform::OverlayBlend blend)
{
    if (texture == m_texture && blend == m_blend)
        return;
    Flush();
    m_texture = texture;
    m_blend = blend;
}

bool TLightBatch::Reserve(i32 points, i32 corners)
{
    if (points > POINTS || corners > CORNERS)
        return false;
    if (m_points + points > POINTS || m_corners + corners > CORNERS)
        Flush();
    return true;
}

void TLightBatch::Add(float x, float y, float u, float v, u32 color)
{
    m_point[m_points++] = point(x + m_left, y, u, v, color);
}

void TLightBatch::Quad(const OverlayPoint (&corners)[4])
{
    static const i32 order[] = { 0, 1, 2, 2, 1, 3 };
    if (!Reserve(4, 6))
        return;
    for (i32 corner : order)
        m_corner[m_corners++] = m_points + corner;
    for (const OverlayPoint& corner : corners)
        Add(corner.x, corner.y, corner.u, corner.v, corner.color);
}

void TLightBatch::Side(const OverlayPoint (&corners)[3])
{
    if (!Reserve(3, 3))
        return;
    for (const OverlayPoint& corner : corners) {
        m_corner[m_corners++] = m_points;
        Add(corner.x, corner.y, corner.u, corner.v, corner.color);
    }
}

void TLightBatch::Glow(float x, float y, float radiusX, float radiusY, u32 color)
{
    const OverlayPoint corners[4] = {
        point(x - radiusX, y - radiusY, 0, 0, color), point(x + radiusX, y - radiusY, 1, 0, color),
        point(x - radiusX, y + radiusY, 0, 1, color), point(x + radiusX, y + radiusY, 1, 1, color)
    };
    Quad(corners);
}

void TLightBatch::Turned(float x, float y, float halfWidth, float halfHeight, float angle, u32 color)
{
    const float c = cosf(angle);
    const float s = sinf(angle);
    OverlayPoint corners[4];
    for (i32 i = 0; i < 4; ++i) {
        const float ax = i & 1 ? halfWidth : -halfWidth;
        const float ay = i & 2 ? halfHeight : -halfHeight;
        corners[i] = point(x + ax * c - ay * s, y + ax * s + ay * c, i & 1 ? 1.0f : 0.0f,
                           i & 2 ? 1.0f : 0.0f, color);
    }
    Quad(corners);
}

void TLightBatch::Rect(float left, float top, float right, float bottom, u32 atTop, u32 atBottom)
{
    const OverlayPoint corners[4] = {
        { left, top, 0, 0, atTop }, { right, top, 1, 0, atTop },
        { left, bottom, 0, 1, atBottom }, { right, bottom, 1, 1, atBottom }
    };
    Quad(corners);
}

// Each point of the line has one on either side, along the mean of the
// directions that meet there, so that the pieces join without a gap.
void TLightBatch::Strip(const float* x, const float* y, i32 count, float halfWidth, float taper,
                        u32 color)
{
    if (count < 2 || !Reserve(2 * count, 6 * (count - 1)))
        return;
    const i32 first = m_points;
    for (i32 i = 0; i < count; ++i) {
        const i32 before = i ? i - 1 : 0;
        const i32 after = i + 1 < count ? i + 1 : i;
        const float dx = x[after] - x[before];
        const float dy = y[after] - y[before];
        const float length = sqrtf(dx * dx + dy * dy) + 0.001f;
        const float along = static_cast<float>(i) / static_cast<float>(count - 1);
        const float half = halfWidth * (1 - (1 - taper) * along);
        const float nx = -dy / length * half;
        const float ny = dx / length * half;
        Add(x[i] + nx, y[i] + ny, 0.5f, 0, color);
        Add(x[i] - nx, y[i] - ny, 0.5f, 1, color);
    }
    for (i32 i = 0; i + 1 < count; ++i) {
        static const i32 order[] = { 0, 1, 2, 2, 1, 3 };
        for (i32 corner : order)
            m_corner[m_corners++] = first + 2 * i + corner;
    }
}

namespace {

float smooth(float t)
{
    t = std::max<float>(0.0f, std::min<float>(1.0f, t));
    return t * t * (3 - 2 * t);
}

float lattice(i32 x, i32 y)
{
    u32 h = static_cast<u32>(x) * 374761393u + static_cast<u32>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}

float noise(float x, float y)
{
    const i32 ix = static_cast<i32>(floorf(x));
    const i32 iy = static_cast<i32>(floorf(y));
    const float fx = smooth(x - static_cast<float>(ix));
    const float fy = smooth(y - static_cast<float>(iy));
    const float top = lattice(ix, iy) * (1 - fx) + lattice(ix + 1, iy) * fx;
    const float bottom = lattice(ix, iy + 1) * (1 - fx) + lattice(ix + 1, iy + 1) * fx;
    return top * (1 - fy) + bottom * fy;
}

float clouds(float x, float y, i32 octaves)
{
    float sum = 0;
    float share = 0.5f;
    for (i32 i = 0; i < octaves; ++i, share *= 0.5f, x *= 2.03f, y *= 2.03f)
        sum += noise(x, y) * share;
    return sum / (1 - share * 2);
}

// Noise with this many cells from 0 to 1, that goes on without a seam.
float repeating(float x, float y, i32 cells)
{
    x = (x - floorf(x)) * static_cast<float>(cells);
    y = (y - floorf(y)) * static_cast<float>(cells);
    const i32 ix = static_cast<i32>(x);
    const i32 iy = static_cast<i32>(y);
    const float fx = smooth(x - static_cast<float>(ix));
    const float fy = smooth(y - static_cast<float>(iy));
    const auto at = [cells](i32 column, i32 row) {
        return lattice(column % cells + cells * 7, row % cells + cells * 3);
    };
    const float top = at(ix, iy) * (1 - fx) + at(ix + 1, iy) * fx;
    const float bottom = at(ix, iy + 1) * (1 - fx) + at(ix + 1, iy + 1) * fx;
    return top * (1 - fy) + bottom * fy;
}

// x and y run from -1 to 1.
template <class TAlpha>
void make(platform::OverlayPainter& painter, i32 index, i32 width, i32 height, TAlpha alpha)
{
    std::vector<u32> pixels(static_cast<size_t>(width) * height);
    for (i32 row = 0; row < height; ++row)
        for (i32 column = 0; column < width; ++column)
            pixels[static_cast<size_t>(row) * width + column] = lightColor(
                0xffffff, alpha((static_cast<float>(column) + 0.5f) * 2 / static_cast<float>(width) - 1,
                                (static_cast<float>(row) + 0.5f) * 2 / static_cast<float>(height) - 1));
    painter.setTexture(index, width, height, pixels.data());
}

// Falls to exactly nothing at 1.
float bell(float distance, float sharpness)
{
    if (distance >= 1)
        return 0;
    const float rest = 1 - distance * distance;
    return expf(-distance * distance * sharpness) * rest * rest;
}

}

void MakeLightTextures(platform::OverlayPainter& painter)
{
    make(painter, LIGHT_GLOW, 128, 128,
         [](float x, float y) { return bell(sqrtf(x * x + y * y), 2.5f); });
    make(painter, LIGHT_LINE, 4, 64, [](float, float y) { return bell(fabsf(y), 2.0f); });
    make(painter, LIGHT_SMOKE, 64, 64, [](float x, float y) {
        return bell(sqrtf(x * x + y * y), 0.6f) * smooth(clouds(x * 2 + 9, y * 2 + 4, 4) * 2.2f - 0.5f);
    });
    make(painter, LIGHT_CLOUD, 256, 160, [](float x, float y) {
        const float edge = smooth((1 - sqrtf(x * x + y * y)) * 2.2f);
        return edge * smooth(clouds(x * 2.6f + 31, y * 1.7f + 17, 5) * 3.2f - 1.1f);
    });
    make(painter, LIGHT_RAY, 64, 64, [](float x, float y) {
        const float down = (y + 1) / 2;
        return bell(fabsf(x), 1.0f) * smooth(down * 6) * powf(1 - down, 1.3f);
    });
    make(painter, LIGHT_RING, 128, 128, [](float x, float y) {
        const float distance = sqrtf(x * x + y * y);
        return bell(std::abs(distance - 0.78f) / 0.21f, 1.5f);
    });

    const i32 WIDTH = 160;
    const i32 HEIGHT = 120;
    std::vector<u32> pixels(static_cast<size_t>(WIDTH) * HEIGHT);
    for (i32 row = 0; row < HEIGHT; ++row) {
        for (i32 column = 0; column < WIDTH; ++column) {
            const float x = (static_cast<float>(column) + 0.5f) * 2 / WIDTH - 1;
            const float y = (static_cast<float>(row) + 0.5f) * 2 / HEIGHT - 1;
            const float dark = smooth((sqrtf(x * x + y * y) - 0.55f) / 0.87f);
            pixels[static_cast<size_t>(row) * WIDTH + column] = lightColor(0x05040c, dark);
        }
    }
    painter.setTexture(LIGHT_VIGNETTE, WIDTH, HEIGHT, pixels.data());

    // With an alpha of 0 the factor is the color and 1 more.
    const i32 SIZE = 128;
    pixels.resize(static_cast<size_t>(SIZE) * SIZE);
    for (i32 row = 0; row < SIZE; ++row) {
        for (i32 column = 0; column < SIZE; ++column) {
            const float x = (static_cast<float>(column) + 0.5f) * 2 / SIZE - 1;
            const float y = (static_cast<float>(row) + 0.5f) * 2 / SIZE - 1;
            const u32 bright = static_cast<u32>(bell(sqrtf(x * x + y * y), 1.1f) * 255 + 0.5f);
            pixels[static_cast<size_t>(row) * SIZE + column] = bright * 0x010101;
        }
    }
    painter.setTexture(LIGHT_POOL, SIZE, SIZE, pixels.data());

    for (i32 row = 0; row < SIZE; ++row) {
        for (i32 column = 0; column < SIZE; ++column) {
            const float x = static_cast<float>(column) / SIZE;
            const float y = static_cast<float>(row) / SIZE;
            const float bend = repeating(x, y, 4) - 0.5f;
            const float net = 1 - std::abs(2 * repeating(x + bend * 0.12f, y + bend * 0.09f, 8) - 1);
            const float fine = 1 - std::abs(2 * repeating(x - bend * 0.08f, y + 0.37f, 16) - 1);
            pixels[static_cast<size_t>(row) * SIZE + column] =
                lightColor(0xffffff, powf(net, 5) * 0.65f + powf(fine, 6) * 0.35f);
        }
    }
    painter.setTexture(LIGHT_WAVES, SIZE, SIZE, pixels.data());

    make(painter, LIGHT_FIRE, 128, 128, [](float x, float y) {
        const float bendX = clouds(x * 2.1f + 5, y * 2.1f + 8, 3) - 0.5f;
        const float bendY = clouds(x * 2.1f + 41, y * 2.1f + 23, 3) - 0.5f;
        const float distance = sqrtf((x + bendX * 0.7f) * (x + bendX * 0.7f)
                                     + (y + bendY * 0.7f) * (y + bendY * 0.7f));
        const float torn = smooth(clouds(x * 3.4f + 13 + bendX, y * 3.4f + 57 + bendY, 4) * 3.2f - 0.95f);
        return bell(sqrtf(x * x + y * y), 0.2f) * smooth((1 - distance) * 1.9f) * (0.06f + 0.94f * torn);
    });

    // These two bring their own light and shade.
    const i32 SMALL = 48;
    pixels.resize(static_cast<size_t>(SMALL) * SMALL);
    for (i32 row = 0; row < SMALL; ++row) {
        for (i32 column = 0; column < SMALL; ++column) {
            const float x = (static_cast<float>(column) + 0.5f) * 2 / SMALL - 1;
            const float y = (static_cast<float>(row) + 0.5f) * 2 / SMALL - 1;
            const float angle = atan2f(y, x);
            const float edge = 0.78f + 0.1f * sinf(angle * 3 + 1) + 0.07f * sinf(angle * 5 + 2);
            const float inside = smooth((edge - sqrtf(x * x + y * y)) * 7);
            const float light = 0.62f - 0.3f * (x + y) * 0.7f + 0.5f * (clouds(x * 3 + 7, y * 3 + 3, 3) - 0.5f);
            const u32 grey = static_cast<u32>(std::max<float>(0.15f, std::min<float>(1.0f, light)) * 255);
            pixels[static_cast<size_t>(row) * SMALL + column] = lightColor(grey * 0x010101, inside);
        }
    }
    painter.setTexture(LIGHT_ROCK, SMALL, SMALL, pixels.data());

    const i32 TALL = 96;
    pixels.resize(static_cast<size_t>(SMALL) * TALL);
    for (i32 row = 0; row < TALL; ++row) {
        for (i32 column = 0; column < SMALL; ++column) {
            const float x = (static_cast<float>(column) + 0.5f) * 2 / SMALL - 1;
            const float down = (static_cast<float>(row) + 0.5f) / TALL;
            // Widest at three quarters, with a ridge left of the middle.
            const float half = 0.9f * (down < 0.72f ? down / 0.72f : (1 - down) / 0.28f * 0.4f + 0.6f);
            const float inside = smooth((half - fabsf(x)) * 9 + 0.2f);
            const float ridge = x + 0.22f * half;
            const float light = (ridge < 0 ? 1.0f : 0.66f) + 0.4f * bell(fabsf(ridge) * 7, 1);
            const u32 grey = static_cast<u32>(std::min<float>(1.0f, light) * 255);
            pixels[static_cast<size_t>(row) * SMALL + column] =
                lightColor(grey * 0x010101, inside * (0.62f + 0.38f * smooth(1.2f - down)));
        }
    }
    painter.setTexture(LIGHT_SHARD, SMALL, TALL, pixels.data());
}
