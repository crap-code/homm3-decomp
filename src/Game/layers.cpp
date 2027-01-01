#include "layers.h"

#include <string.h>

#include <algorithm>
#include <cstdlib>

#include "bitmap16.h"
#include "mousemgr.h"
#include "screen.h"
#include "winmgr.h"

namespace layers {

namespace {

// Rows of canvasWidth() bytes, from the left edge of the margin.
struct TPlane {
    TPlane() : width(0), view(ATMOSPHERE_NONE) {}

    // The display may have another shape. The game keeps its own 800 pixels
    // then, and draws the margins anew (heroWindowManager::FitScreen).
    void Fit()
    {
        if (width == canvasWidth())
            return;
        std::vector<u8> before;
        before.swap(shares);
        shares.assign(static_cast<size_t>(canvasWidth()) * SCREEN_HEIGHT, INTERFACE);
        const i32 from = (width - SCREEN_WIDTH) / 2;
        const bool any = width != 0;
        width = canvasWidth();
        for (i32 y = 0; any && y < SCREEN_HEIGHT; ++y)
            memcpy(At(0, y), &before[static_cast<size_t>(y) * (SCREEN_WIDTH + 2 * from) + from], SCREEN_WIDTH);
    }
    u8* At(i32 x, i32 y) { return &shares[static_cast<size_t>(y) * width + screenMargin() + x]; }
    void Fill(const RECT& area, u8 share)
    {
        for (i32 y = area.top; y < area.bottom; ++y)
            memset(At(area.left, y), share, static_cast<size_t>(area.right - area.left));
    }
    void Clear()
    {
        std::fill(shares.begin(), shares.end(), static_cast<u8>(INTERFACE));
        view = ATMOSPHERE_NONE;
    }

    i32 width;
    std::vector<u8> shares;
    EAtmosphereView view;
};

TPlane g_buffer;
TPlane g_display;
// Which rows of the display have any of the place.
u8 g_rowLit[SCREEN_HEIGHT];
i32 g_rowsLit = 0;
// Another one with every change of the display.
u32 g_version = 0;
i32 g_elsewhere = 0;

bool clip(RECT& area)
{
    area.left = std::max(area.left, static_cast<decltype(area.left)>(-screenMargin()));
    area.top = std::max(area.top, static_cast<decltype(area.top)>(0));
    area.right = std::min(area.right, static_cast<decltype(area.right)>(SCREEN_WIDTH + screenMargin()));
    area.bottom = std::min(area.bottom, static_cast<decltype(area.bottom)>(SCREEN_HEIGHT));
    return area.left < area.right && area.top < area.bottom;
}

struct TNumber {
    TNumber() : x(0), y(0), width(0), height(0) {}
    i32 x, y, width, height;
    std::vector<u16> pixels;
};
TNumber g_numbers[NUMBERS];

// A number that a stack hides has other pixels in the picture. A few that are
// alike by chance are no number.
void markNumbers(const RECT& area)
{
    for (const TNumber& number : g_numbers) {
        RECT part = { number.x, number.y, number.x + number.width, number.y + number.height };
        if (!clip(part) || part.left >= area.right || part.right <= area.left
            || part.top >= area.bottom || part.bottom <= area.top)
            continue;
        i32 alike = 0;
        for (i32 pass = 0; pass < 2; ++pass) {
            if (pass && alike < number.width * number.height / 4)
                break;
            for (i32 y = part.top; y < part.bottom; ++y) {
                const u16* const shown = gpWindowManager->screenBitmap->GetMap(0, y);
                const u16* const drawn = &number.pixels[static_cast<size_t>(y - number.y) * number.width];
                u8* const share = g_buffer.At(0, y);
                for (i32 x = part.left; x < part.right; ++x) {
                    if (shown[x] != drawn[x - number.x])
                        continue;
                    ++alike;
                    if (pass)
                        share[x] = INTERFACE;
                }
            }
        }
    }
}

struct TPointer {
    TPointer() : width(0), height(0) {}
    i32 width, height;
    std::vector<u8> has;
};
TPointer g_pointer;
u32 g_pointerVersion = 0;

// The least share above INTERFACE is the unknown.
const u8 UNKNOWN = 1;
const i32 STEP_UNKNOWN = -1;

// Which of the STEPS a share belongs to, and STEPS for the bare place.
i32 stepOf(u8 share)
{
    const i32 step = (share * STEPS + 127) / 255;
    return step || share == INTERFACE ? step : STEP_UNKNOWN;
}

// The first place after x with another share.
i32 runEnd(const u8* row, i32 x, i32 end)
{
    const u8 share = row[x];
    u8 same[16];
    memset(same, share, sizeof(same));
    while (x + static_cast<i32>(sizeof(same)) <= end && !memcmp(row + x, same, sizeof(same)))
        x += sizeof(same);
    while (x < end && row[x] == share)
        ++x;
    return x;
}

bool anyPlace(const u8* row, i32 width)
{
    for (i32 x = 0; x < width; x = runEnd(row, x, width))
        if (stepOf(row[x]) > 0)
            return true;
    return false;
}

}

TElsewhere::TElsewhere() { ++g_elsewhere; }
TElsewhere::~TElsewhere() { --g_elsewhere; }

void PlaceDrawn(EAtmosphereView view, const RECT& drawn)
{
    if (g_elsewhere)
        return;
    g_buffer.Fit();
    if (g_buffer.view != view)
        g_buffer.Clear();
    g_buffer.view = view;
    PlaceAgain(drawn);
}

void PlaceAgain(const RECT& drawn)
{
    RECT area = drawn;
    g_buffer.Fit();
    if (g_elsewhere || g_buffer.view == ATMOSPHERE_NONE)
        return;
    // What is beside the place is a panel.
    const RECT place = atmosphere::PlaceOf(g_buffer.view);
    area.left = std::max(area.left, place.left);
    area.top = std::max(area.top, place.top);
    area.right = std::min(area.right, place.right);
    area.bottom = std::min(area.bottom, place.bottom);
    if (!clip(area))
        return;
    g_buffer.Fill(area, PLACE);
    if (g_buffer.view == ATMOSPHERE_BATTLE)
        markNumbers(area);
}

void InterfaceDrawn(const RECT& drawn)
{
    RECT area = drawn;
    g_buffer.Fit();
    if (!g_elsewhere && clip(area))
        g_buffer.Fill(area, INTERFACE);
}

void UnknownDrawn(i32 x, i32 y, i32 size, const u8* through)
{
    if (g_elsewhere || g_buffer.view != ATMOSPHERE_MAP)
        return;
    const RECT place = atmosphere::PlaceOf(ATMOSPHERE_MAP);
    const i32 left = std::max(x, static_cast<i32>(place.left));
    const i32 right = std::min(x + size, static_cast<i32>(place.right));
    for (i32 row = std::max(y, static_cast<i32>(place.top));
         left < right && row < std::min(y + size, static_cast<i32>(place.bottom)); ++row) {
        u8* const share = g_buffer.At(0, row);
        if (!through) {
            memset(share + left, UNKNOWN, static_cast<size_t>(right - left));
            continue;
        }
        const u8* const from = through + static_cast<ptrdiff_t>(row - y) * size - x;
        for (i32 column = left; column < right; ++column)
            share[column] = std::max<u8>(UNKNOWN, static_cast<u8>(share[column] * from[column] / 255));
    }
}

void NoPlace()
{
    g_buffer.Fit();
    if (!g_elsewhere)
        g_buffer.Clear();
}

u8* Row(i32 y)
{
    if (g_elsewhere || y < 0 || y >= SCREEN_HEIGHT)
        return NULL;
    g_buffer.Fit();
    return g_buffer.At(0, y);
}

EAtmosphereView Buffer() { return g_buffer.view; }

void TKept::Grab(const RECT* areas, i32 count)
{
    g_buffer.Fit();
    m_parts.clear();
    m_view = g_buffer.view;
    for (i32 i = 0; i < count; ++i)
        add(areas[i]);
}

void TKept::add(const RECT& kept)
{
    RECT area = kept;
    if (g_elsewhere || !clip(area))
        return;
    m_parts.push_back(TPart());
    TPart& part = m_parts.back();
    part.area = area;
    const size_t width = static_cast<size_t>(area.right - area.left);
    part.shares.reserve(width * static_cast<size_t>(area.bottom - area.top));
    for (i32 y = area.top; y < area.bottom; ++y) {
        const u8* const row = g_buffer.At(area.left, y);
        part.shares.insert(part.shares.end(), row, row + width);
    }
}

void TKept::Restore() const
{
    g_buffer.Fit();
    if (g_elsewhere || m_parts.empty())
        return;
    // Another place was drawn meanwhile, and this is a piece of the old one.
    const bool alien = m_view != ATMOSPHERE_NONE && g_buffer.view != m_view
        && g_buffer.view != ATMOSPHERE_NONE;
    if (m_view != ATMOSPHERE_NONE && !alien)
        g_buffer.view = m_view;
    for (const TPart& part : m_parts) {
        const i32 width = part.area.right - part.area.left;
        // The display has become narrower.
        RECT area = part.area;
        if (!clip(area))
            continue;
        for (i32 y = area.top; y < area.bottom; ++y) {
            const u8* const from = &part.shares[static_cast<size_t>(y - part.area.top) * width
                                                + (area.left - part.area.left)];
            if (alien)
                memset(g_buffer.At(area.left, y), INTERFACE, static_cast<size_t>(area.right - area.left));
            else
                memcpy(g_buffer.At(area.left, y), from, static_cast<size_t>(area.right - area.left));
        }
    }
}

TNote::TNote(i32 x, i32 y, i32 width, i32 height, bool wanted)
{
    const RECT area = { x, y, x + width, y + height };
    m_area = area;
    if (g_elsewhere || !wanted || g_buffer.view == ATMOSPHERE_NONE || !clip(m_area))
        return;
    const size_t columns = static_cast<size_t>(m_area.right - m_area.left);
    m_before.resize(columns * static_cast<size_t>(m_area.bottom - m_area.top));
    for (i32 row = m_area.top; row < m_area.bottom; ++row)
        memcpy(&m_before[static_cast<size_t>(row - m_area.top) * columns],
               gpWindowManager->screenBitmap->GetMap(m_area.left, row), columns * sizeof(u16));
}

TNote::~TNote()
{
    if (m_before.empty())
        return;
    g_buffer.Fit();
    const i32 width = m_area.right - m_area.left;
    for (i32 row = m_area.top; row < m_area.bottom; ++row) {
        const u16* const now = gpWindowManager->screenBitmap->GetMap(m_area.left, row);
        const u16* const before = &m_before[static_cast<size_t>(row - m_area.top) * width];
        u8* const share = g_buffer.At(m_area.left, row);
        for (i32 x = 0; x < width; ++x)
            if (now[x] != before[x])
                share[x] = INTERFACE;
    }
}

void NumberDrawn(i32 index, const Bitmap16Bit& box, i32 x, i32 y)
{
    if (index < 0 || index >= NUMBERS)
        return;
    TNumber& number = g_numbers[index];
    number.x = x;
    number.y = y;
    number.width = box.GetWidth();
    number.height = box.GetHeight();
    number.pixels.resize(static_cast<size_t>(number.width) * number.height);
    for (i32 row = 0; row < number.height; ++row)
        memcpy(&number.pixels[static_cast<size_t>(row) * number.width], box.GetMap(0, row),
               number.width * sizeof(u16));
}

void PointerPicture(const Bitmap16Bit& picture, u16 clear)
{
    g_pointer.width = picture.GetWidth();
    g_pointer.height = picture.GetHeight();
    g_pointer.has.resize(static_cast<size_t>(g_pointer.width) * g_pointer.height);
    for (i32 y = 0; y < g_pointer.height; ++y)
        for (i32 x = 0; x < g_pointer.width; ++x)
            g_pointer.has[static_cast<size_t>(y) * g_pointer.width + x] = picture.GetMap(0, y)[x] != clear;
    ++g_pointerVersion;
}

void Shown(const RECT& shown)
{
    RECT area = shown;
    if (!clip(area))
        return;
    g_buffer.Fit();
    if (g_display.width != canvasWidth()) {
        g_display.Fit();
        NothingShown();
    }
    // The display cannot be lit as two places. What it still has of the old one
    // stays as it is, without light.
    if (g_buffer.view != ATMOSPHERE_NONE && g_buffer.view != g_display.view) {
        bool any = false;
        for (i32 y = area.top; y < area.bottom && !any; ++y)
            any = anyPlace(g_buffer.At(area.left, y), area.right - area.left);
        if (any) {
            NothingShown();
            g_display.view = g_buffer.view;
        }
    }
    const size_t width = static_cast<size_t>(area.right - area.left);
    bool changed = false;
    for (i32 y = area.top; y < area.bottom; ++y) {
        u8* const to = g_display.At(area.left, y);
        const u8* const from = g_buffer.At(area.left, y);
        if (!memcmp(to, from, width))
            continue;
        changed = true;
        memcpy(to, from, width);
        const u8 lit = anyPlace(g_display.At(-screenMargin(), y), g_display.width);
        g_rowsLit += lit - g_rowLit[y];
        g_rowLit[y] = lit;
    }
    if (changed)
        ++g_version;
}

void NothingShown()
{
    g_display.Fit();
    g_display.Clear();
    memset(g_rowLit, 0, sizeof(g_rowLit));
    g_rowsLit = 0;
    ++g_version;
}

EAtmosphereView Display() { return g_rowsLit ? g_display.view : ATMOSPHERE_NONE; }

namespace {

struct TRun {
    i32 left, right, step;
    size_t area;  // of its step
};

// What the pointer hides of a row that the display has in this place.
void addPointer(std::vector<u8>& row, const POINT& at, i32 y)
{
    const i32 inside = y - at.y;
    if (inside < 0 || inside >= g_pointer.height)
        return;
    const u8* const has = &g_pointer.has[static_cast<size_t>(inside) * g_pointer.width];
    const i32 left = at.x + screenMargin();
    for (i32 x = std::max(0, -left); x < g_pointer.width && left + x < g_display.width; ++x)
        if (has[x])
            row[static_cast<size_t>(left + x)] = INTERFACE;
}

void findAreas(TCover& cover, const RECT& view, TRowShift moves, bool pointer, const POINT& at)
{
    for (std::vector<RECT>& areas : cover.areas)
        areas.clear();
    cover.unknown.clear();
    const RECT nothing = { view.right, view.bottom, view.left, view.top };
    cover.lit = nothing;
    static std::vector<TRun> above;
    static std::vector<TRun> here;
    static std::vector<u8> changed;
    above.clear();
    for (i32 y = view.top; y < view.bottom; ++y) {
        i32 from = y;
        i32 dx = 0;
        if (moves) {
            i32 dy;
            moves(y, dx, dy);
            from = std::max(static_cast<i32>(view.top), std::min(static_cast<i32>(view.bottom) - 1, y - dy));
        }
        const u8* row = g_display.At(-screenMargin(), from);
        if (dx || (pointer && from >= at.y && from < at.y + g_pointer.height)) {
            changed.assign(row, row + g_display.width);
            if (pointer)
                addPointer(changed, at, from);
            if (dx) {
                const i32 keep = g_display.width - std::abs(dx);
                memmove(&changed[std::max(0, dx)], &changed[std::max(0, -dx)], static_cast<size_t>(keep));
            }
            row = &changed[0];
        }
        here.clear();
        size_t old = 0;
        for (i32 x = view.left; x < view.right;) {
            const i32 step = stepOf(row[x]);
            const i32 first = x;
            while (x < view.right && stepOf(row[x]) == step)
                x = runEnd(row, x, view.right);
            if (step > 0) {
                cover.lit.left = std::min(cover.lit.left, static_cast<decltype(cover.lit.left)>(first));
                cover.lit.right = std::max(cover.lit.right, static_cast<decltype(cover.lit.right)>(x));
                cover.lit.top = std::min(cover.lit.top, static_cast<decltype(cover.lit.top)>(y));
                cover.lit.bottom = y + 1;
            }
            if (step == STEPS)
                continue;
            // One like it above goes on.
            while (old < above.size() && above[old].left < first)
                ++old;
            TRun run = { first, x, step, 0 };
            std::vector<RECT>& areas = step == STEP_UNKNOWN ? cover.unknown : cover.areas[step];
            if (old < above.size() && above[old].left == first && above[old].right == x
                && above[old].step == step) {
                run.area = above[old].area;
                areas[run.area].bottom = y + 1;
            } else {
                const RECT area = { first, y, x, y + 1 };
                run.area = areas.size();
                areas.push_back(area);
            }
            here.push_back(run);
        }
        above.swap(here);
    }
}

}

const TCover& Cover(const RECT& view, TRowShift moves)
{
    static TCover cover;
    static RECT coverView = { 0, 0, 0, 0 };
    static POINT coverAt = { 0, 0 };
    static u32 version = 0;
    static u32 pointerVersion = 0;
    static bool withPointer = false;
    static bool moved = true;
    g_display.Fit();
    const bool pointer = gpMouseManager && gpMouseManager->IsVis() && !g_pointer.has.empty();
    const POINT nowhere = { 0, 0 };
    const POINT at = pointer ? gpMouseManager->GetImagePlace() : nowhere;
    // The light moves thirty times a second, and the interface seldom does.
    if (moves || moved || version != g_version || pointer != withPointer
        || pointerVersion != g_pointerVersion || at.x != coverAt.x || at.y != coverAt.y
        || view.left != coverView.left || view.top != coverView.top
        || view.right != coverView.right || view.bottom != coverView.bottom)
        findAreas(cover, view, moves, pointer, at);
    coverView = view;
    coverAt = at;
    version = g_version;
    pointerVersion = g_pointerVersion;
    withPointer = pointer;
    moved = moves != NULL;
    return cover;
}

}
