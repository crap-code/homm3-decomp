#include "backdrop.h"

#include <string.h>

#include "bitmap16.h"
#include "struct.h"
#include "screen.h"
#include "window.h"
#include "winmgr.h"

namespace {

// Two passes of a box over two pixels to each side.
const i32 BLUR_RADIUS = 2;
const i32 BLUR_REACH = 2 * BLUR_RADIUS;
const u32 BLUR_WEIGHT = 5 * 5 * 5 * 5;
const u32 BACKDROP_LIGHT = 166;  // of 256
const u32 FULL_LIGHT = 256;

// Red, green and blue, and how many pixels were added up. What is outside
// the screen or in a window counts for nothing, so no window shines into the
// picture beside it. The largest sum is 63 * 625.
enum { CHANNELS = 4, WEIGHT = 3 };

// How much of the backdrop the display has, of WHOLE.
const i32 WHOLE = 256;
const u32 COMING_MS = 150;
const u32 GOING_MS = 100;
const u32 STEP_MS = 15;

i32 g_level = 0;
i32 g_target = 0;
i32 g_levelBefore = 0;
u32 g_started = 0;
u32 g_lastStep = 0;
// The whole backdrop over the canvas while it comes or goes. The steps mix
// it with the buffer. Empty at rest.
std::vector<u16> g_picture;
i32 g_pictureWidth = 0;

bool Fading() { return g_level != g_target; }

u32 FadeTime() { return g_target ? COMING_MS : GOING_MS; }

// Fast at first, slow at the end.
i32 LevelAt(u32 elapsed)
{
    const u32 time = FadeTime();
    if (elapsed >= time)
        return g_target;
    const i32 left = static_cast<i32>((time - elapsed) * WHOLE / time);
    return g_target + (g_levelBefore - g_target) * left / WHOLE * left / WHOLE;
}

void Rest()
{
    g_level = g_target;
    std::vector<u16>().swap(g_picture);
}

i32 LowestBit(u32 mask)
{
    i32 bit = 0;
    while (!(mask >> bit & 1))
        ++bit;
    return bit;
}

RECT WindowRect(const heroWindow& window)
{
    RECT rect;
    rect.left = window.x;
    rect.top = window.y;
    rect.right = window.x + window.width;
    rect.bottom = window.y + window.height;
    return rect;
}

bool Contains(const RECT& outer, const RECT& inner)
{
    return outer.left <= inner.left && outer.top <= inner.top
        && outer.right >= inner.right && outer.bottom >= inner.bottom;
}

void ClipToCanvas(RECT* rect)
{
    if (rect->left < -screenMargin())
        rect->left = -screenMargin();
    if (rect->top < 0)
        rect->top = 0;
    if (rect->right > SCREEN_WIDTH + screenMargin())
        rect->right = SCREEN_WIDTH + screenMargin();
    if (rect->bottom > SCREEN_HEIGHT)
        rect->bottom = SCREEN_HEIGHT;
}

// The lowest of the windows that stay as they are. When the last large one has
// closed, those are the small ones on top of the screen, or none.
const heroWindow* FirstClearWindow()
{
    const heroWindow* const large = gpWindowManager->BackdropWindow();
    if (large)
        return large;
    const heroWindow* first = NULL;
    for (const heroWindow* w = gpWindowManager->GetTopWindow(); w && !w->IsFullScreen();
         w = w->prevWindow)
        first = w;
    return first;
}

// Whether the backdrop shows in any of the area.
bool ReachesArea(const RECT& area)
{
    if (!g_level || !gpWindowManager || !gpWindowManager->screenBitmap)
        return false;
    for (const heroWindow* w = FirstClearWindow(); w; w = w->nextWindow)
        if (!w->HasShape() && Contains(WindowRect(*w), area))
            return false;
    return true;
}

RECT Canvas()
{
    RECT rect;
    rect.left = -screenMargin();
    rect.top = 0;
    rect.right = SCREEN_WIDTH + screenMargin();
    rect.bottom = SCREEN_HEIGHT;
    return rect;
}

void BlurRow(const u16* in, u16* out, i32 width)
{
    u16 sum[CHANNELS] = { 0, 0, 0, 0 };
    for (i32 x = -BLUR_RADIUS; x < width; ++x) {
        for (i32 c = 0; c < CHANNELS; ++c) {
            if (x + BLUR_RADIUS < width)
                sum[c] = static_cast<u16>(sum[c] + in[(x + BLUR_RADIUS) * CHANNELS + c]);
            if (x - BLUR_RADIUS - 1 >= 0)
                sum[c] = static_cast<u16>(sum[c] - in[(x - BLUR_RADIUS - 1) * CHANNELS + c]);
            if (x >= 0)
                out[x * CHANNELS + c] = sum[c];
        }
    }
}

void BlurColumns(const std::vector<u16>& in, std::vector<u16>& out, i32 rowSize, i32 height)
{
    std::vector<u16> sum(rowSize, 0);
    for (i32 y = -BLUR_RADIUS; y < height; ++y) {
        if (y + BLUR_RADIUS < height) {
            const u16* row = &in[(y + BLUR_RADIUS) * rowSize];
            for (i32 i = 0; i < rowSize; ++i)
                sum[i] = static_cast<u16>(sum[i] + row[i]);
        }
        if (y - BLUR_RADIUS - 1 >= 0) {
            const u16* row = &in[(y - BLUR_RADIUS - 1) * rowSize];
            for (i32 i = 0; i < rowSize; ++i)
                sum[i] = static_cast<u16>(sum[i] - row[i]);
        }
        if (y >= 0)
            memcpy(&out[y * rowSize], &sum[0], rowSize * sizeof(u16));
    }
}

u32 Shade(u32 sum, u32 weight, u32 light)
{
    // Nearly every pixel has the full weight, and a constant divides faster.
    if (weight == BLUR_WEIGHT)
        return (sum * light + BLUR_WEIGHT * 128) / (BLUR_WEIGHT * 256);
    return (sum * light + weight * 128) / (weight * 256);
}

// One channel between the buffer's pixel and the backdrop's.
u32 Mix(u32 from, u32 to, u32 mask, i32 level)
{
    const i32 a = static_cast<i32>(from & mask);
    const i32 b = static_cast<i32>(to & mask);
    return static_cast<u32>((a * (WHOLE - level) + b * level) / WHOLE) & mask;
}

}

bool BackdropShown() { return g_level != 0; }

float BackdropLevel() { return static_cast<float>(g_level) / WHOLE; }

float BackdropLight()
{
    const float whole = static_cast<float>(BACKDROP_LIGHT) / FULL_LIGHT;
    return 1 - (1 - whole) * BackdropLevel();
}

void FinishBackdrop() { Rest(); }

void SetBackdrop(bool shown, bool fade)
{
    g_target = shown ? WHOLE : 0;
    g_levelBefore = g_level;
    g_started = g_lastStep = GameTime::Get();
    if (!fade || !Fading()) {
        Rest();
        return;
    }
    RenewBackdropPicture();
}

void RenewBackdropPicture()
{
    if (!Fading())
        return;
    std::vector<u16>().swap(g_picture);
    const i32 level = g_level;
    g_level = WHOLE;
    const RECT canvas = Canvas();
    const i32 width = canvas.right - canvas.left;
    std::vector<u16> picture(width * SCREEN_HEIGHT);
    {
        const BackdropInBuffer whole(canvas);
        for (i32 y = 0; y < SCREEN_HEIGHT; ++y)
            memcpy(&picture[y * width], gpWindowManager->screenBitmap->GetMap(canvas.left, y),
                   width * sizeof(u16));
    }
    g_level = level;
    g_picture.swap(picture);
    g_pictureWidth = width;
}

void StepBackdrop()
{
    if (!Fading() || gpWindowManager->isWaitingForFadeIn)
        return;
    const u32 now = GameTime::Get();
    if (now - g_lastStep < STEP_MS)
        return;
    g_lastStep = now;
    const i32 level = LevelAt(now - g_started);
    if (level == g_target)
        Rest();
    else
        g_level = level;
    gpWindowManager->UpdatePicture();
}

void WidenForBackdrop(RECT* area)
{
    // The game was busy until the time was over. Finish with this picture.
    if (Fading() && GameTime::Get() - g_started >= FadeTime()) {
        Rest();
        const RECT canvas = Canvas();
        if (area->left > 0)
            area->left = 0;
        if (area->right < SCREEN_WIDTH)
            area->right = SCREEN_WIDTH;
        if (gpWindowManager->ShowsOwnMargins()) {
            area->left = canvas.left;
            area->right = canvas.right;
        }
        area->top = canvas.top;
        area->bottom = canvas.bottom;
        return;
    }
    // A step takes each pixel by itself.
    if (Fading() || !ReachesArea(*area))
        return;
    RECT wide = *area;
    wide.left -= BLUR_REACH;
    wide.top -= BLUR_REACH;
    wide.right += BLUR_REACH;
    wide.bottom += BLUR_REACH;
    ClipToCanvas(&wide);
    // The display may still show other margins than the buffer has.
    if (area->left >= 0 && wide.left < 0)
        wide.left = 0;
    if (area->right <= SCREEN_WIDTH && wide.right > SCREEN_WIDTH)
        wide.right = SCREEN_WIDTH;
    *area = wide;
}

BackdropInBuffer::BackdropInBuffer(const RECT& area)
    : m_area(area)
{
    ClipToCanvas(&m_area);
    if (m_area.left >= m_area.right || m_area.top >= m_area.bottom)
        return;
    if (!ReachesArea(m_area))
        return;

    // Keep what the buffer has.
    Bitmap16Bit* const screen = gpWindowManager->screenBitmap;
    const i32 areaWidth = m_area.right - m_area.left;
    m_saved.resize(areaWidth * (m_area.bottom - m_area.top));
    for (i32 y = m_area.top; y < m_area.bottom; ++y)
        memcpy(&m_saved[(y - m_area.top) * areaWidth], screen->GetMap(m_area.left, y),
               areaWidth * sizeof(u16));
    if (g_picture.empty())
        drawWhole();
    else
        drawStep();
}

// The canvas has another width when the display changed its shape.
void BackdropInBuffer::drawStep()
{
    const RECT canvas = Canvas();
    if (g_pictureWidth != canvas.right - canvas.left)
        return;
    for (i32 y = m_area.top; y < m_area.bottom; ++y) {
        u16* const pixels = gpWindowManager->screenBitmap->GetMap(0, y);
        const u16* const picture = &g_picture[y * g_pictureWidth] - canvas.left;
        for (i32 x = m_area.left; x < m_area.right; ++x)
            pixels[x] = static_cast<u16>(
                Mix(pixels[x], picture[x], Bitmap16Bit::red_mask, g_level)
                | Mix(pixels[x], picture[x], Bitmap16Bit::green_mask, g_level)
                | Mix(pixels[x], picture[x], Bitmap16Bit::blue_mask, g_level));
    }
    // The windows are not part of it, and may have changed since.
    const i32 areaWidth = m_area.right - m_area.left;
    for (const heroWindow* w = FirstClearWindow(); w; w = w->nextWindow) {
        const RECT rect = WindowRect(*w);
        const i32 left = rect.left > m_area.left ? rect.left : m_area.left;
        const i32 right = rect.right < m_area.right ? rect.right : m_area.right;
        if (left >= right)
            continue;
        for (i32 y = rect.top > m_area.top ? rect.top : m_area.top;
             y < rect.bottom && y < m_area.bottom; ++y) {
            u16* const pixels = gpWindowManager->screenBitmap->GetMap(left, y);
            const u16* const saved = &m_saved[(y - m_area.top) * areaWidth + left - m_area.left];
            if (!w->HasShape()) {
                memcpy(pixels, saved, (right - left) * sizeof(u16));
                continue;
            }
            for (i32 x = left; x < right; ++x)
                if (!w->ShowsBehind(x - rect.left, y - rect.top, saved[x - left]))
                    pixels[x - left] = saved[x - left];
        }
    }
}

void BackdropInBuffer::drawWhole()
{
    Bitmap16Bit* const screen = gpWindowManager->screenBitmap;
    RECT source = m_area;
    source.left -= BLUR_REACH;
    source.top -= BLUR_REACH;
    source.right += BLUR_REACH;
    source.bottom += BLUR_REACH;
    ClipToCanvas(&source);
    const i32 width = source.right - source.left;
    const i32 height = source.bottom - source.top;
    const i32 rowSize = width * CHANNELS;

    // The windows that stay as they are.
    std::vector<u8> clear(width * height, 0);
    for (const heroWindow* above = FirstClearWindow(); above; above = above->nextWindow) {
        RECT rect = WindowRect(*above);
        if (rect.left < source.left)
            rect.left = source.left;
        if (rect.right > source.right)
            rect.right = source.right;
        if (rect.left >= rect.right)
            continue;
        for (i32 y = rect.top < source.top ? source.top : rect.top;
             y < rect.bottom && y < source.bottom; ++y) {
            u8* const row = &clear[(y - source.top) * width - source.left];
            if (!above->HasShape()) {
                memset(row + rect.left, 1, rect.right - rect.left);
                continue;
            }
            for (i32 x = rect.left; x < rect.right; ++x)
                if (!above->ShowsBehind(x - above->x, y - above->y, *screen->GetMap(x, y)))
                    row[x] = 1;
        }
    }

    const i32 redBit = LowestBit(Bitmap16Bit::red_mask);
    const i32 greenBit = LowestBit(Bitmap16Bit::green_mask);
    const i32 blueBit = LowestBit(Bitmap16Bit::blue_mask);
    std::vector<u16> sums(rowSize * height);
    std::vector<u16> other(rowSize * height);
    std::vector<u16> first(rowSize);
    std::vector<u16> second(rowSize);
    for (i32 y = 0; y < height; ++y) {
        const u16* const pixels = screen->GetMap(source.left, source.top + y);
        for (i32 x = 0; x < width; ++x) {
            const u32 color = clear[y * width + x] ? 0 : pixels[x];
            u16* const out = &first[x * CHANNELS];
            out[0] = static_cast<u16>((color & Bitmap16Bit::red_mask) >> redBit);
            out[1] = static_cast<u16>((color & Bitmap16Bit::green_mask) >> greenBit);
            out[2] = static_cast<u16>((color & Bitmap16Bit::blue_mask) >> blueBit);
            out[WEIGHT] = !clear[y * width + x];
        }
        BlurRow(&first[0], &second[0], width);
        BlurRow(&second[0], &sums[y * rowSize], width);
    }
    BlurColumns(sums, other, rowSize, height);
    BlurColumns(other, sums, rowSize, height);

    // The battle has gone dark by itself before its results open.
    const heroWindow* const window = gpWindowManager->BackdropWindow();
    const u32 light = !window || window->type & heroWindow::SAVEBACK ? BACKDROP_LIGHT : FULL_LIGHT;
    const i32 areaWidth = m_area.right - m_area.left;
    for (i32 y = m_area.top; y < m_area.bottom; ++y) {
        u16* const pixels = screen->GetMap(m_area.left, y);
        const i32 at = (y - source.top) * width + m_area.left - source.left;
        for (i32 x = 0; x < areaWidth; ++x) {
            if (clear[at + x])
                continue;
            const u16* const sum = &sums[(at + x) * CHANNELS];
            pixels[x] = static_cast<u16>(
                Shade(sum[0], sum[WEIGHT], light) << redBit
                | Shade(sum[1], sum[WEIGHT], light) << greenBit
                | Shade(sum[2], sum[WEIGHT], light) << blueBit);
        }
    }
}

// The buffer may have moved since.
BackdropInBuffer::~BackdropInBuffer()
{
    if (m_saved.empty())
        return;
    const i32 areaWidth = m_area.right - m_area.left;
    for (i32 y = m_area.top; y < m_area.bottom; ++y)
        memcpy(gpWindowManager->screenBitmap->GetMap(m_area.left, y),
               &m_saved[(y - m_area.top) * areaWidth], areaWidth * sizeof(u16));
}
