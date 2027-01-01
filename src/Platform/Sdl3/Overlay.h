// The painter of include/Platform/Overlay.h over SDL's renderer.
#ifndef HOMM3_PLATFORM_SDL3_OVERLAY_H
#define HOMM3_PLATFORM_SDL3_OVERLAY_H

#include "Platform/Overlay.h"

#include <SDL3/SDL.h>

#include <array>
#include <functional>
#include <vector>

namespace platform::window {

class SdlPainter : public OverlayPainter {
public:
    // Shows the sharp picture in parts of the screen.
    using ShowPicture = std::function<bool(const SDL_Rect* parts, i32 count, float share)>;

    // Draws a part out of focus; false where this has to be done here.
    using BlurPicture = std::function<bool(const SDL_Rect& part, float atTop, float atBottom)>;

    SdlPainter(SDL_Renderer* renderer, i32 width, i32 height, ShowPicture showPicture,
               BlurPicture blurPicture);
    ~SdlPainter() override;
    SdlPainter(const SdlPainter&) = delete;
    SdlPainter& operator=(const SdlPainter&) = delete;

    // The pixels of the picture that is on the display, before paint.
    void begin(const u16* pixels);
    void end();

    void setTexture(i32 index, i32 width, i32 height, const u32* pixels) override;
    void clip(const RECT& area) override;
    void triangles(i32 texture, OverlayBlend blend, const OverlayPoint* points, i32 pointCount,
                   const i32* corners, i32 cornerCount) override;
    void blur(const RECT& area, float atTop, float atBottom) override;
    const u16* picture() const override { return m_pixels; }
    void pictureAgain(const RECT* areas, i32 count, float share) override;
    bool beginStamp(i32 index, float side) override;
    void endStamp() override;
    void stamp(i32 index, float left, float top, float side) override;

private:
    void check(bool done);

    SDL_Renderer* m_renderer;
    i32 m_width;
    i32 m_height;
    ShowPicture m_showPicture;
    BlurPicture m_blurPicture;
    const u16* m_pixels = nullptr;
    std::array<SDL_Texture*, OVERLAY_TEXTURES> m_textures {};
    std::array<SDL_Texture*, 4> m_soft{};  // the areas to blur
    std::size_t m_blurs = 0;               // of this frame
    std::array<SDL_Texture*, OVERLAY_STAMPS> m_stamps{};
    std::array<float, OVERLAY_STAMPS> m_stampPixels{};  // the side of the part in use
    // They keep their room.
    std::vector<SDL_Vertex> m_vertices;
    std::vector<SDL_Rect> m_parts;
};

}

#endif
