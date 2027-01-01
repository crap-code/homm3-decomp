#include "Overlay.h"

#include "../Host.h"

#include <algorithm>
#include <utility>

namespace platform::window {

namespace {

SDL_Rect rectOf(const RECT& area)
{
    return { static_cast<int>(area.left), static_cast<int>(area.top),
             static_cast<int>(area.right - area.left), static_cast<int>(area.bottom - area.top) };
}

SDL_FColor colorOf(u32 color)
{
    // Spells ask for tens of thousands in a frame.
    static const std::array<float, 256> shares = [] {
        std::array<float, 256> made;
        for (std::size_t i = 0; i < made.size(); ++i)
            made[i] = static_cast<float>(i) / 255.0f;
        return made;
    }();
    const auto part = [color](i32 shift) { return shares[(color >> shift) & 0xff]; };
    return { part(16), part(8), part(0), part(24) };
}

SDL_BlendMode modeOf(OverlayBlend blend)
{
    switch (blend) {
    case overlayAdds: return SDL_BLENDMODE_ADD;
    case overlayMultiplies: return SDL_BLENDMODE_MUL;
    case overlayBlends: break;
    }
    return SDL_BLENDMODE_BLEND;
}

}

SdlPainter::SdlPainter(SDL_Renderer* renderer, i32 width, i32 height, ShowPicture showPicture,
                       BlurPicture blurPicture)
    : m_renderer(renderer), m_width(width), m_height(height), m_showPicture(std::move(showPicture)),
      m_blurPicture(std::move(blurPicture))
{
    m_vertices.reserve(4096);
}

SdlPainter::~SdlPainter()
{
    for (SDL_Texture* texture : m_textures)
        SDL_DestroyTexture(texture);
    for (SDL_Texture* texture : m_soft)
        SDL_DestroyTexture(texture);
    for (SDL_Texture* texture : m_stamps)
        SDL_DestroyTexture(texture);
}

void SdlPainter::check(bool done)
{
    if (!done)
        host::report("overlay", "%s", SDL_GetError());
}

void SdlPainter::begin(const u16* pixels)
{
    m_pixels = pixels;
    m_blurs = 0;
}

void SdlPainter::end()
{
    m_pixels = nullptr;
    check(SDL_SetRenderClipRect(m_renderer, nullptr));
}

void SdlPainter::setTexture(i32 index, i32 width, i32 height, const u32* pixels)
{
    SDL_Texture*& texture = m_textures[static_cast<std::size_t>(index)];
    SDL_DestroyTexture(texture);
    texture = SDL_CreateTexture(m_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC,
                                width, height);
    check(texture && SDL_UpdateTexture(texture, nullptr, pixels, width * 4)
          && SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR));
}

void SdlPainter::clip(const RECT& area)
{
    const SDL_Rect rect = rectOf(area);
    check(SDL_SetRenderClipRect(m_renderer, &rect));
}

void SdlPainter::triangles(i32 texture, OverlayBlend blend, const OverlayPoint* points,
                           i32 pointCount, const i32* corners, i32 cornerCount)
{
    if (pointCount <= 0 || cornerCount <= 0)
        return;
    m_vertices.clear();
    for (i32 i = 0; i < pointCount; ++i) {
        const OverlayPoint& point = points[i];
        m_vertices.push_back({ { point.x, point.y }, colorOf(point.color), { point.u, point.v } });
    }
    SDL_Texture* const from = texture == overlayNoTexture
        ? nullptr : m_textures[static_cast<std::size_t>(texture)];
    const SDL_BlendMode mode = modeOf(blend);
    check((from ? SDL_SetTextureBlendMode(from, mode) : SDL_SetRenderDrawBlendMode(m_renderer, mode))
          && SDL_RenderGeometry(m_renderer, from, m_vertices.data(), pointCount, corners,
                                cornerCount));
}

// The mean of the picture in eight places around, one over the other. Each gets
// the weight that leaves all of them alike:
//
//     strength / (8 - (8 - n) * strength)   for the n-th of 8
void SdlPainter::blur(const RECT& area, float atTop, float atBottom)
{
    if (!m_pixels)
        return;
    if (m_blurPicture(rectOf(area), atTop, atBottom))
        return;
    const i32 top = std::max(0, static_cast<i32>(area.top) - 2);
    const i32 bottom = std::min(m_height, static_cast<i32>(area.bottom) + 2);
    if (bottom <= top || m_blurs == m_soft.size())
        return;
    // Each area of a frame has a texture of its own and of its size. SDL turns
    // the pixels into another format, which takes long for a whole picture; and
    // for a texture that it has begun to draw with, the graphics card makes the
    // game wait.
    SDL_Texture*& soft = m_soft[m_blurs++];
    if (!soft || soft->h != bottom - top) {
        SDL_DestroyTexture(soft);
        soft = SDL_CreateTexture(m_renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                                 m_width, bottom - top);
        if (!soft) {
            check(false);
            return;
        }
        SDL_SetTextureScaleMode(soft, SDL_SCALEMODE_LINEAR);
        SDL_SetTextureBlendMode(soft, SDL_BLENDMODE_BLEND);
    }
    check(SDL_UpdateTexture(soft, nullptr, m_pixels + static_cast<std::ptrdiff_t>(top) * m_width,
                            m_width * 2));
    static const float shifts[][2] = { { -1.1f, -0.4f }, { 1.1f, 0.4f }, { 0.4f, -1.1f }, { -0.4f, 1.1f },
                                       { -1.6f, 1.6f }, { 1.6f, -1.6f }, { -1.6f, -1.6f }, { 1.6f, 1.6f } };
    const float COUNT = 8;
    static const int corners[] = { 0, 1, 2, 2, 1, 3 };
    const float width = static_cast<float>(m_width);
    const float height = static_cast<float>(bottom - top);
    float left = COUNT;
    for (const float* shift : shifts) {
        --left;
        const auto weight = [left, COUNT](float strength) { return strength / (COUNT - left * strength); };
        SDL_Vertex quad[4];
        for (i32 i = 0; i < 4; ++i) {
            const float x = static_cast<float>(i & 1 ? area.right : area.left);
            const float y = static_cast<float>(i & 2 ? area.bottom : area.top);
            quad[i].position = { x, y };
            quad[i].tex_coord = { (x + shift[0]) / width, (y - static_cast<float>(top) + shift[1]) / height };
            quad[i].color = { 1, 1, 1, weight(i & 2 ? atBottom : atTop) };
        }
        check(SDL_RenderGeometry(m_renderer, soft, quad, 4, corners, 6));
    }
}

void SdlPainter::pictureAgain(const RECT* areas, i32 count, float share)
{
    m_parts.clear();
    for (i32 i = 0; i < count; ++i) {
        const SDL_Rect part = rectOf(areas[i]);
        if (part.w > 0 && part.h > 0)
            m_parts.push_back(part);
    }
    if (!m_parts.empty())
        check(m_showPicture(m_parts.data(), static_cast<i32>(m_parts.size()), share));
}

namespace {

const int kStampSide = 512;

// Pixels of the display for one of the game's.
float displayScale(SDL_Renderer* renderer, i32 width)
{
    SDL_FRect shown;
    if (!SDL_GetRenderLogicalPresentationRect(renderer, &shown) || shown.w <= 0)
        return 1;
    return shown.w / static_cast<float>(width);
}

}

// Twice the display's pixels, so that it stays sharp wherever between them it
// is put.
bool SdlPainter::beginStamp(i32 index, float side)
{
    if (side <= 0)
        return false;
    SDL_Texture*& made = m_stamps[static_cast<std::size_t>(index)];
    if (!made) {
        made = SDL_CreateTexture(m_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET,
                                 kStampSide, kStampSide);
        if (!made)
            return false;
        SDL_SetTextureScaleMode(made, SDL_SCALEMODE_LINEAR);
        // What was blended over nothing has its alpha in its color already.
        SDL_SetTextureBlendMode(made, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    }
    const float scale = std::min(2 * displayScale(m_renderer, m_width), kStampSide / side);
    if (!SDL_SetRenderTarget(m_renderer, made))
        return false;
    m_stampPixels[static_cast<std::size_t>(index)] = side * scale;
    Uint8 color[4];
    SDL_GetRenderDrawColor(m_renderer, &color[0], &color[1], &color[2], &color[3]);
    check(SDL_SetRenderDrawColor(m_renderer, 0, 0, 0, 0) && SDL_RenderClear(m_renderer)
          && SDL_SetRenderDrawColor(m_renderer, color[0], color[1], color[2], color[3])
          && SDL_SetRenderScale(m_renderer, scale, scale));
    return true;
}

void SdlPainter::endStamp()
{
    check(SDL_SetRenderTarget(m_renderer, nullptr));
}

void SdlPainter::stamp(i32 index, float left, float top, float side)
{
    const float pixels = m_stampPixels[static_cast<std::size_t>(index)];
    const SDL_FRect from = { 0, 0, pixels, pixels };
    const SDL_FRect to = { left, top, side, side };
    check(SDL_RenderTexture(m_renderer, m_stamps[static_cast<std::size_t>(index)], &from, &to));
}

}
