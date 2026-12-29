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
    // Shows the sharp picture in a part of the screen, or all of it.
    using ShowPicture = std::function<bool(const SDL_Rect* part)>;

    SdlPainter(SDL_Renderer* renderer, i32 width, i32 height, ShowPicture showPicture);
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
    void pictureAgain(const RECT& area) override;

private:
    void check(bool done);

    SDL_Renderer* m_renderer;
    i32 m_width;
    i32 m_height;
    ShowPicture m_showPicture;
    const u16* m_pixels = nullptr;
    std::array<SDL_Texture*, OVERLAY_TEXTURES> m_textures {};
    SDL_Texture* m_soft = nullptr;
    std::vector<SDL_Vertex> m_vertices;  // keeps its room
};

}

#endif
