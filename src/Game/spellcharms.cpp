#include "spellcharms.h"

#include <math.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include "lightbatch.h"
#include "spelleffect_type.h"
#include "spellforms.h"

namespace spell_charms {

namespace {

const float PI = 3.14159265f;
// The battlefield is seen from above by this much: a circle on the ground is
// an oval, and a thing shows a little of its top.
const float DOWN = 0.40f;
const float UP = 0.917f;

// The game reckons in double where it is told float (-ffp-eval-method).
platform::OverlayPoint corner(double x, double y, double u, double v, u32 color)
{
    return { static_cast<float>(x), static_cast<float>(y), static_cast<float>(u), static_cast<float>(v), color };
}

float clamp01(float v) { return v < 0 ? 0.0f : v > 1 ? 1.0f : v; }
float ease(float t) { t = clamp01(t); return t * t * (3 - 2 * t); }
float easeOut(float t) { t = 1 - clamp01(t); return 1 - t * t * t; }
float lerp(float a, float b, float t) { return a + (b - a) * t; }
float part(float t, float from, float to) { return clamp01((t - from) / (to - from)); }
// 0, up to 1 between a and b, back to 0 between c and d.
float life(float t, float a, float b, float c, float d) { return ease(part(t, a, b)) * (1 - ease(part(t, c, d))); }
// A little too far, and back.
float spring(float t) { t = clamp01(t); return 1 - powf(2, -9 * t) * cosf(t * 11) * (1 - t); }
float whole(float v) { return v - floorf(v); }

// Always the same numbers for the same piece of the same spell.
class TChance {
public:
    TChance(u32 seed, i32 piece) : m_state(seed * 2654435761u + static_cast<u32>(piece) * 40503u + 77u) { (*this)(); }
    float operator()()
    {
        m_state ^= m_state << 13;
        m_state ^= m_state >> 17;
        m_state ^= m_state << 5;
        return static_cast<float>((m_state * 2246822519u) >> 16) / 65536.0f;
    }
    float operator()(float low, float high) { return low + (high - low) * (*this)(); }

private:
    u32 m_state;
};

const u32 WHITE = 0xffffff;
const u32 GOLD = 0xffd060;

u32 flame(float t)
{
    static const u32 colors[] = { 0xfff6d8, 0xffd060, 0xff8a22, 0xd23c0c, 0x5a1808, 0x241410 };
    t = clamp01(t) * 5;
    const i32 at = std::min<float>(4, static_cast<i32>(t));
    return blendRgb(colors[at], colors[at + 1], t - static_cast<float>(at));
}

typedef std::function<V3(float)> TWay;
typedef std::function<float(float)> TShare;
struct TInk { u32 rgb; float alpha; };
typedef std::function<TInk(V3, V3)> TDye;

// How a solid thing is lit.
struct TLook {
    float alpha = 1;
    u32 tint = WHITE;
    u32 glow = 0;       // its own light
    float glowing = 0;
    bool parted = false; // it reaches around the stack: every side by itself
    const TDye* dye = NULL; // the color of a place, in place of its own
};

class TStage {
public:
    TStage(TLightBatch& batch, float strength, bool behind, const TCharm& charm)
        : batch(batch), strength(strength), behind(behind), t(charm.t), H(charm.height), R(charm.radius),
          side(charm.side), seed(charm.seed), m_charm(charm), m_x(charm.x), m_feet(charm.feet) {}

    TLightBatch& batch;
    const float strength;
    const bool behind;
    const float t;
    const float H;
    const float R;
    const float side;
    const u32 seed;

    float X(V3 p) const { return m_x + p.x; }
    float Feet() const { return m_feet; }
    float Y(V3 p) const { return m_feet - p.y * UP + p.z * DOWN; }
    bool Here(float z) const { return (z < 0) == behind; }

    void Dot(V3 p, float wide, float high, u32 rgb, float alpha) const
    {
        if (alpha <= 0 || !Here(p.z))
            return;
        batch.Use(LIGHT_GLOW, platform::overlayAdds);
        batch.Glow(X(p), Y(p), wide, high, lightColor(rgb, alpha * strength));
    }
    void Dot(V3 p, float size, u32 rgb, float alpha) const { Dot(p, size, size, rgb, alpha); }
    // Color that covers and does not shine.
    void Blot(V3 p, float wide, float high, u32 rgb, float alpha) const
    {
        if (alpha <= 0 || !Here(p.z))
            return;
        batch.Use(LIGHT_GLOW, platform::overlayBlends);
        batch.Glow(X(p), Y(p), wide, high, lightColor(rgb, alpha * strength));
    }
    // The four-pointed star of the original's sprites.
    void Star(V3 p, float size, u32 rgb, float alpha, float turn = 0) const
    {
        if (alpha <= 0 || size <= 0 || !Here(p.z))
            return;
        const float x = X(p);
        const float y = Y(p);
        batch.Use(LIGHT_GLOW, platform::overlayAdds);
        batch.Glow(x, y, size * 0.55f, size * 0.55f, lightColor(rgb, 0.65f * alpha * strength));
        const u32 thin = lightColor(blendRgb(rgb, WHITE, 0.75f), alpha * strength);
        batch.Turned(x, y, size * 1.15f, size * 0.10f + 0.5f, turn, thin);
        batch.Turned(x, y, size * 0.10f + 0.5f, size * 1.15f, turn, thin);
        batch.Glow(x, y, size * 0.24f, size * 0.24f, thin);
    }
    void Streak(V3 p, V3 way, float length, float width, u32 rgb, float alpha) const
    {
        if (alpha <= 0 || !Here(p.z))
            return;
        batch.Use(LIGHT_GLOW, platform::overlayAdds);
        batch.Turned(X(p), Y(p), length, width, atan2f(-way.y * UP + way.z * DOWN, way.x),
                     lightColor(rgb, alpha * strength));
    }
    void Puff(V3 p, float size, float turn, u32 rgb, float alpha, bool burns = false, bool shines = false,
              float tall = 1) const
    {
        if (alpha <= 0 || size <= 0 || !Here(p.z))
            return;
        batch.Use(burns ? LIGHT_FIRE : LIGHT_SMOKE, shines ? platform::overlayAdds : platform::overlayBlends);
        batch.Turned(X(p), Y(p), size, size * tall, turn, lightColor(rgb, alpha * strength));
    }
    // Light on the ground; some of it falls on the stack too.
    void Pool(u32 rgb, float power, float size = 1) const
    {
        power *= strength * (behind ? 1.0f : 0.4f);
        if (power <= 0)
            return;
        batch.Use(LIGHT_POOL, platform::overlayMultiplies);
        const float up = behind ? 0 : H * 0.4f;
        batch.Glow(m_x, m_feet - up, (R + 60) * size, behind ? (R + 60) * 0.5f * size : H * 0.8f * size,
                   scaleRgb(rgb, clamp01(power)));
    }
    // A circle on the ground.
    void Wave(float radius, u32 rgb, float alpha, float up = 0) const
    {
        if (alpha <= 0 || radius <= 0)
            return;
        // Its far half is hidden by the stack, its near half is in front.
        batch.Use(LIGHT_RING, platform::overlayAdds);
        const float y = m_feet - up * UP;
        const u32 color = lightColor(rgb, alpha * strength);
        const float edge = behind ? -1.0f : 0.0f;
        const platform::OverlayPoint corners[4] = {
            corner(m_x - radius * 1.28f, y + edge * radius * 0.6f, 0, 0.5f + edge * 0.5f, color),
            corner(m_x + radius * 1.28f, y + edge * radius * 0.6f, 1, 0.5f + edge * 0.5f, color),
            corner(m_x - radius * 1.28f, y + (edge + 1) * radius * 0.6f, 0, 1 + edge * 0.5f, color),
            corner(m_x + radius * 1.28f, y + (edge + 1) * radius * 0.6f, 1, 1 + edge * 0.5f, color)
        };
        batch.Quad(corners);
    }
    // A soft circle that faces the player.
    void Halo(V3 p, float radius, u32 rgb, float alpha) const
    {
        if (alpha <= 0 || radius <= 0 || !Here(p.z))
            return;
        batch.Use(LIGHT_RING, platform::overlayAdds);
        batch.Glow(X(p), Y(p), radius * 1.28f, radius * 1.28f, lightColor(rgb, alpha * strength));
    }
    // A band of light along a way through the space; each piece is before or
    // behind the stack by itself.
    void Band(const TWay& way, i32 pieces, float width, u32 rgb, const TShare& alpha, bool shines = true,
              const TShare& wide = TShare(), float shift = 0) const
    {
        batch.Use(LIGHT_LINE, shines ? platform::overlayAdds : platform::overlayBlends);
        float x[66];
        float y[66];
        float z[66];
        pieces = std::min<float>(pieces, 64);
        for (i32 i = 0; i <= pieces; ++i) {
            const V3 p = way(static_cast<float>(i) / static_cast<float>(pieces));
            x[i] = X(p);
            y[i] = Y(p) + shift;
            z[i] = p.z;
        }
        const auto edge = [&](i32 i, float s, float& nx, float& ny) {
            const i32 a = std::max<float>(0, i - 1);
            const i32 b = std::min<float>(pieces, i + 1);
            const float dx = x[b] - x[a];
            const float dy = y[b] - y[a];
            const float half = width * (wide ? wide(s) : 1) / (sqrtf(dx * dx + dy * dy) + 0.001f);
            nx = -dy * half;
            ny = dx * half;
        };
        for (i32 i = 0; i < pieces; ++i) {
            if (!Here((z[i] + z[i + 1]) / 2))
                continue;
            const float s0 = static_cast<float>(i) / static_cast<float>(pieces);
            const float s1 = static_cast<float>(i + 1) / static_cast<float>(pieces);
            const float a0 = alpha(s0);
            const float a1 = alpha(s1);
            if (a0 <= 0 && a1 <= 0)
                continue;
            float nx0, ny0, nx1, ny1;
            edge(i, s0, nx0, ny0);
            edge(i + 1, s1, nx1, ny1);
            const u32 c0 = lightColor(rgb, a0 * strength);
            const u32 c1 = lightColor(rgb, a1 * strength);
            const platform::OverlayPoint corners[4] = {
                corner(x[i] + nx0, y[i] + ny0, 0.5f, 0, c0), corner(x[i] - nx0, y[i] - ny0, 0.5f, 1, c0),
                corner(x[i + 1] + nx1, y[i + 1] + ny1, 0.5f, 0, c1), corner(x[i + 1] - nx1, y[i + 1] - ny1, 0.5f, 1, c1)
            };
            batch.Quad(corners);
        }
    }
    // A round cord: dark at its edge, lit along its upper side.
    void Cord(const TWay& way, i32 pieces, float width, u32 rgb, const TShare& alpha,
              const TShare& wide = TShare(), float gloss = 0.5f) const
    {
        Band(way, pieces, width * 1.75f, scaleRgb(rgb, 0.22f), alpha, false, wide);
        Band(way, pieces, width * 1.35f, rgb, alpha, false, wide, -width * 0.12f);
        Band(way, pieces, width * 0.55f, blendRgb(rgb, WHITE, gloss), [&](float s) { return 0.9f * alpha(s); }, false,
             wide, -width * 0.35f);
    }
    // Light from above on this place.
    void Beam(float x, float z, float half, u32 rgb, float alpha) const
    {
        if (alpha <= 0 || !Here(z))
            return;
        const V3 p = { x, 0, z };
        batch.Use(LIGHT_LINE, platform::overlayAdds);
        const float px[3] = { X(p), X(p), X(p) };
        const float foot = Y(p);
        const float middle = foot - 190;
        const float top = std::min<float>(foot - 380, -20.0f);
        const float py[3] = { foot, middle, top };
        batch.Strip(px, py, 3, half, 1.5f, lightColor(rgb, alpha * strength));
    }
    void Solid(const TForm& form, const TPose& pose, const TLook& look = TLook()) const;
    // For solid things with their middle at this place that look the same on
    // every stack of a mass spell but for their size. Mirth has 30000 corners on
    // one stack: they are painted for the first, and stamped on all of them.
    // reach is how far the things go from the middle, in sizes.
    void Alike(V3 at, float size, float reach, const std::function<void(const TStage&)>& paint) const;

private:
    TStage(const TStage&);
    TStage& operator=(const TStage&);
    const TCharm m_charm;
    const float m_x;
    const float m_feet;
};

void TStage::Alike(V3 at, float size, float reach, const std::function<void(const TStage&)>& paint) const
{
    if (!Here(at.z))
        return;
    struct TMade { i32 effect; float t, side, strength, size; };
    static TMade made[platform::OVERLAY_STAMPS];
    static i32 count = 0;
    static u32 begun = 0;
    if (begun != batch.Begun()) {
        begun = batch.Begun();
        count = 0;
    }
    // The stacks of one spell begin within a few milliseconds.
    const auto fits = [&](const TMade& it) {
        return it.effect == m_charm.effect && std::abs(it.t - t) < 0.02f && it.side == side
            && it.strength == strength && size <= it.size * 1.1f && size >= it.size * 0.7f;
    };
    const float half = size * reach;
    i32 found = 0;
    while (found < count && !fits(made[found]))
        ++found;
    if (found == count) {
        if (count == platform::OVERLAY_STAMPS || !batch.BeginStamp(count, half * 2)) {
            paint(*this);
            return;
        }
        TCharm inside = m_charm;
        inside.x = half - at.x;
        inside.feet = half + at.y * UP - at.z * DOWN;
        paint(TStage(batch, strength, behind, inside));
        batch.EndStamp();
        made[count++] = { m_charm.effect, t, side, strength, size };
    }
    batch.Stamp(found, X(at) - half, Y(at) - half, half * 2);
}

void TStage::Solid(const TForm& form, const TPose& pose, const TLook& look) const
{
    if (look.alpha <= 0 || (!look.parted && !Here(pose.at.z)))
        return;
    struct TSeen { float x, y; V3 at; u32 color; bool lit; };
    // They keep their room.
    static std::vector<TSeen> seen;
    static std::vector<std::pair<float, i32>> order;
    static std::vector<u8> shown;
    const V3 view = { 0, DOWN, UP };
    const V3 lamp = unit({ -0.50f, 0.72f, 0.55f });
    const V3 half = unit(lamp + view);
    const float alpha = look.alpha * strength;
    seen.resize(form.corners.size());
    for (size_t i = 0; i < form.corners.size(); ++i) {
        const V3 at = pose.Place(form.corners[i].at);
        seen[i] = { X(at), Y(at), at, 0, false };
    }
    const auto light = [&](size_t i) {
        const TForm::TCorner& corner = form.corners[i];
        const V3 n = unit(pose.Turn(corner.normal));
        const float diffuse = std::max<float>(0, dot(n, lamp));
        const float facing = std::max<float>(0, dot(n, view));
        u32 own = corner.rgb;
        float clear = 1;
        if (look.dye) {
            const TInk ink = (*look.dye)(corner.at, V3{ facing, 0, 0 });
            own = ink.rgb;
            clear = ink.alpha;
        }
        // Metal mirrors a bright sky, a dark horizon and the lit ground.
        const float up = n.y * UP - n.z * DOWN * 0.3f;
        const float sky = ease(up * 1.8f + 0.25f) * 1.15f + 0.45f * ease(-up * 2.2f - 0.5f);
        const float matt = 0.36f + 0.80f * diffuse;
        const float lit = lerp(matt, 0.28f + 0.55f * diffuse + 0.62f * sky, corner.metal * 0.75f);
        // To the power of 26 and of 3, without the time that powf takes.
        const float mirror = std::max<float>(0, dot(n, half));
        const float mirror2 = mirror * mirror;
        const float mirror8 = mirror2 * mirror2 * mirror2 * mirror2;
        const float rim = 1 - facing;
        const float shine = corner.metal * 0.95f * (mirror8 * mirror8 * mirror8 * mirror2) + 0.22f * (rim * rim * rim);
        u32 rgb = 0;
        for (i32 k = 0; k < 24; k += 8) {
            const float base = static_cast<float>((own >> k) & 255) * static_cast<float>((look.tint >> k) & 255) / 255;
            const float value = base * lit + 255 * shine
                + static_cast<float>((look.glow >> k) & 255) * look.glowing;
            rgb |= static_cast<u32>(std::min<float>(255.0f, value)) << k;
        }
        seen[i].color = lightColor(rgb, alpha * clear);
        seen[i].lit = true;
    };
    order.clear();
    shown.assign(form.sides.size(), 0);
    for (size_t s = 0; s < form.sides.size(); ++s) {
        const TForm::TSide& it = form.sides[s];
        const V3 a = seen[static_cast<size_t>(it.corner[0])].at;
        const V3 b = seen[static_cast<size_t>(it.corner[1])].at;
        const V3 c = seen[static_cast<size_t>(it.corner[2])].at;
        V3 n = cross(b - a, c - a);
        const V3 out = pose.Turn(form.corners[static_cast<size_t>(it.corner[0])].normal
                                 + form.corners[static_cast<size_t>(it.corner[1])].normal
                                 + form.corners[static_cast<size_t>(it.corner[2])].normal);
        if (dot(n, out) < 0)
            n = n * -1;
        if (dot(n, view) <= 0)
            continue;
        shown[s] = 1;
        const V3 middle = (a + b + c) * (1.0f / 3);
        if (look.parted && !Here(middle.z))
            continue;
        order.push_back({ dot(middle, view), static_cast<i32>(s) });
        // Half of the corners are on the far side, and need no light.
        for (i32 corner : it.corner)
            if (!seen[static_cast<size_t>(corner)].lit)
                light(static_cast<size_t>(corner));
    }
    std::sort(order.begin(), order.end());
    batch.Use(LIGHT_PLAIN, platform::overlayBlends);
    for (const std::pair<float, i32>& next : order) {
        const TForm::TSide& it = form.sides[static_cast<size_t>(next.second)];
        const TSeen* const c[3] = { &seen[static_cast<size_t>(it.corner[0])], &seen[static_cast<size_t>(it.corner[1])],
                                    &seen[static_cast<size_t>(it.corner[2])] };
        const platform::OverlayPoint corners[3] = { { c[0]->x, c[0]->y, 0, 0, c[0]->color },
                                                    { c[1]->x, c[1]->y, 0, 0, c[1]->color },
                                                    { c[2]->x, c[2]->y, 0, 0, c[2]->color } };
        batch.Side(corners);
        // The outline fades out over most of a pixel, or it would be jagged.
        for (i32 e = 0; e < 3; ++e) {
            if (it.next[e] >= 0 && shown[static_cast<size_t>(it.next[e])])
                continue;
            const TSeen& p = *c[e];
            const TSeen& q = *c[(e + 1) % 3];
            const TSeen& r = *c[(e + 2) % 3];
            float nx = q.y - p.y;
            float ny = p.x - q.x;
            const float length = sqrtf(nx * nx + ny * ny) + 0.0001f;
            const float way = nx * (r.x - p.x) + ny * (r.y - p.y) > 0 ? -0.8f : 0.8f;
            nx *= way / length;
            ny *= way / length;
            const platform::OverlayPoint soft[4] = {
                { p.x, p.y, 0, 0, p.color }, { q.x, q.y, 0, 0, q.color },
                corner(p.x + nx, p.y + ny, 0, 0, p.color & 0xffffff), corner(q.x + nx, q.y + ny, 0, 0, q.color & 0xffffff)
            };
            batch.Quad(soft);
        }
    }
}

// ---------------------------------------------------------------- parts that several spells share

V3 around(float angle, float radius, float y) { return { cosf(angle) * radius, y, sinf(angle) * radius }; }

// Stars that fall from a height, or rise with a speed below 0.
void starfall(const TStage& on, i32 count, float top, float bottom, float radius, u32 rgb, float alpha, float size,
              float speed = 1)
{
    for (i32 i = 0; i < count; ++i) {
        TChance chance(on.seed + 71, i);
        const float age = whole(on.t * speed * chance(0.8f, 1.5f) + chance());
        const float angle = chance(0, 2 * PI) + on.t * 1.5f;
        const float far = radius * sqrtf(chance());
        const float own = size * chance(0.5f, 1.2f) * (0.7f + 0.3f * sinf(on.t * 30 + chance(0, 6)));
        on.Star(around(angle, far, lerp(top, bottom, age)), own, rgb, alpha * sinf(age * PI));
    }
}

// Streaks of air around a stack.
void wind(const TStage& on, i32 count, float bottom, float top, float low, float high, u32 rgb, float alpha,
          float speed, float width = 3.2f)
{
    for (i32 i = 0; i < count; ++i) {
        TChance chance(on.seed + 5, i);
        const float y = (static_cast<float>(i) + chance()) / static_cast<float>(count);
        const float start = chance(0, 2 * PI) + on.t * speed * chance(0.8f, 1.2f);
        const float length = chance(1.3f, 2.8f);
        const float r = lerp(low, high, y) * chance(0.9f, 1.12f);
        const float tilt = chance(-0.05f, 0.05f);
        const float a = alpha * chance(0.45f, 1);
        on.Band([&](float s) { return around(start + length * s, r, lerp(bottom, top, y) + tilt * r * sinf(start + length * s)); },
                14, width * chance(0.6f, 1.5f), blendRgb(rgb, WHITE, chance(0, 0.6f)),
                [&](float s) { return a * sinf(s * PI); }, i % 3 == 0);
    }
}

// Tongues of fire on a circle, from the feet to this height.
void tongues(const TStage& on, i32 count, float radius, float tall, float alpha, float bottom = 0)
{
    for (i32 pass = 0; pass < 2; ++pass) {
        for (i32 i = 0; i < count; ++i) {
            TChance chance(on.seed + 23, i);
            const float age = whole(on.t * chance(2.2f, 3.6f) + chance());
            const float angle = 2 * PI * (static_cast<float>(i) + chance(-0.3f, 0.3f)) / static_cast<float>(count) + on.t * 0.8f;
            const float size = tall * chance(0.14f, 0.24f) * (1.25f - 0.75f * age);
            // Its foot is on the ground, not its middle.
            const V3 p = around(angle, radius * (1 - 0.2f * age), bottom + size * 1.5f + tall * 0.8f * age);
            on.Puff(p, size, chance(-0.5f, 0.5f) + 0.4f * sinf(age * 5 + angle), flame(0.10f + 0.62f * age + (pass ? 0 : 0.12f)),
                    alpha * (pass ? 0.55f : 0.8f) * sinf(powf(age, 0.6f) * PI), true, pass != 0, 2.3f);
        }
    }
}

void smoke(const TStage& on, i32 count, V3 at, float spread, float rise, float size, u32 rgb, float alpha, float t)
{
    for (i32 i = 0; i < count; ++i) {
        TChance chance(on.seed + 991, i);
        const float age = (t - chance(0, 0.35f)) / chance(0.55f, 0.75f);
        if (age <= 0 || age >= 1)
            continue;
        const float angle = chance(0, 2 * PI);
        const V3 p = at + around(angle, spread * chance(0.2f, 1) * (0.6f + 0.6f * age), rise * age * chance(0.6f, 1.2f));
        on.Puff(p, size * chance(0.6f, 1.2f) * (0.6f + 0.8f * age), chance(0, 6) + age * chance(-1, 1), rgb,
                alpha * sinf(powf(age, 0.7f) * PI));
    }
}

void sparks(const TStage& on, i32 count, V3 at, float speed, float t, u32 rgb, float size, u32 salt = 0)
{
    if (t <= 0 || t >= 1)
        return;
    for (i32 i = 0; i < count; ++i) {
        TChance chance(on.seed + 313 + salt, i);
        const float age = t / chance(0.5f, 1);
        const float angle = chance(0, 2 * PI);
        const float lift = chance(-0.4f, 1);
        const float fast = speed * chance(0.35f, 1);
        if (age >= 1)
            continue;
        const V3 v = V3{ cosf(angle) * fast, lift * fast, sinf(angle) * fast };
        const V3 p = at + v * (age * (1 - 0.35f * age)) - V3{ 0, speed * 0.9f * age * age, 0 };
        on.Streak(p, v - V3{ 0, speed * 1.8f * age, 0 }, size * 3.2f * (1.2f - age), size, rgb, 1 - age * age);
    }
}

// A jagged line of light that is another one every few hundredths of a second.
void arc(const TStage& on, V3 from, V3 to, float bend, u32 rgb, float width, float alpha, u32 salt)
{
    if (alpha <= 0)
        return;
    const u32 shape = salt * 31 + static_cast<u32>(on.t * 22);
    const auto way = [&](float s) {
        const i32 i = static_cast<i32>(s * 10 + 0.5f);
        TChance chance(on.seed + shape, i);
        const float loose = bend * sinf(s * PI);
        return from + (to - from) * s + V3{ chance(-1, 1) * loose, chance(-1, 1) * loose, 0 };
    };
    on.Band(way, 10, width * 3.2f, rgb, [&](float) { return alpha * 0.55f; });
    on.Band(way, 10, width, blendRgb(rgb, WHITE, 0.8f), [&](float) { return alpha; });
}

// Where a sword or a shield comes from nowhere: full size with a flash.
TPose pop(float t, float size) { return TPose().Size(size * (0.55f + 0.45f * spring(t * 1.6f))); }

// Over the head, but not out of the picture where a stack stands far up.
float above(const TStage& on, float height, float half)
{
    return std::min<float>(height, (on.Feet() - half - 4) / UP);
}
float bodyMiddle(const TStage& on) { return on.H * 0.5f; }

// ---------------------------------------------------------------- shields

void shield(const TStage& on, i32 kind)
{
    static const u32 lights[] = { 0x5078ff, 0xd8ecff, 0xff7a28 };
    const float shown = life(on.t, 0, 0.14f, 0.86f, 1.05f);
    const float size = std::min<float>(30.0f, on.H * 0.36f);
    const float near = on.R * 0.9f;
    // In the middle of the stack, as the original's.
    const V3 at = { 0, bodyMiddle(on) + 4 + near * DOWN / UP, near };
    on.Pool(lights[kind], 0.75f * shown);
    if (kind == 1)
        wind(on, 16, 2, on.H * 0.75f, on.R * 1.0f, on.R * 1.2f, 0xe4eaee, 0.6f * shown, 13);
    if (kind == 2)
        tongues(on, 16, on.R * 0.9f, on.H * 0.62f, 0.45f * shown);
    // The power of it spreads over the ground as the shield goes.
    const float last = part(on.t, 0.70f, 1.15f);
    on.Wave(on.R * (0.8f + 0.8f * easeOut(last)), lights[kind], 0.28f * sinf(last * PI));
    TPose pose = pop(on.t * 2.4f, size);
    pose.Size3(on.side, 1, 1);
    pose.Y(-0.9f * on.side * (1 - easeOut(on.t * 3)) + 0.24f * sinf(on.t * 6)).X(-0.10f).To(at);
    TLook look;
    look.alpha = shown;
    look.glow = lights[kind];
    look.glowing = 0.30f * clamp01(1 - on.t * 6) + 0.25f * part(on.t, 0.90f, 1.05f);
    on.Alike(at, size, 1.35f, [&](const TStage& one) { one.Solid(shieldForm(kind), pose, look); });
    if (kind == 1 && !on.behind) {
        // A whirl hides all of it but the head of the griffin.
        for (i32 i = 0; i < 84; ++i) {
            TChance chance(on.seed + 17, i);
            const float y = powf(chance(), 0.8f);
            const float start = chance(0, 2 * PI) + on.t * 12 * chance(0.8f, 1.2f);
            const float wide = size * lerp(1.0f, 1.55f, sinf(powf(y, 0.7f) * PI)) * chance(0.72f, 1.05f);
            const float lift = at.y + size * lerp(-1.05f, 0.30f, y);
            const float a = shown * chance(0.45f, 0.95f);
            on.Band([&](float s) {
                const float angle = start + 2.0f * s;
                return V3{ cosf(angle) * wide, lift - 0.16f * wide * sinf(angle), at.z + 6 };
            }, 9, chance(1.2f, 2.6f), blendRgb(0x9ca2a6, WHITE, chance()), [&](float s) { return a * sinf(s * PI); }, i % 4 == 0);
        }
    }
    if (kind == 2 && !on.behind) {
        // Fire on both sides, and lower flames over the face of it.
        for (i32 i = 0; i < 84; ++i) {
            TChance chance(on.seed + 29, i);
            const float age = whole(on.t * chance(1.8f, 3.0f) + chance());
            const bool flank = i < 52;
            const float x = flank ? (i % 2 ? 1.0f : -1.0f) * size * chance(0.66f, 1.12f) : size * chance(-0.62f, 0.62f);
            const float tall = size * (flank ? 1.25f : 0.80f);
            const float own = size * (flank ? 0.21f : 0.17f) * chance(0.8f, 1.2f) * (1.15f - 0.65f * age);
            on.Puff(at + V3{ x * (1 - 0.12f * age), size * -0.62f + tall * age, 6 }, own, 0.4f * sinf(age * 5 + x),
                    flame((flank ? 0.20f : 0.34f) + 0.36f * age), (flank ? 0.95f : 0.80f) * shown * sinf(powf(age, 0.6f) * PI), true, i % 3 == 0, 1.9f);
        }
    }
    if (kind != 0)
        return;
    // One star stays at its point, and another goes up along the edge.
    const float still = shown * (0.8f + 0.2f * sinf(on.t * 26));
    on.Star(at + V3{ on.side * size * 0.06f, size * -0.80f, 12 }, 21 * still, WHITE, still, 0.55f);
    const float way = part(on.t, 0.30f, 0.80f);
    const float bright = sinf(way * PI);
    on.Star(at + V3{ on.side * size * lerp(0.45f, 0.70f, way), size * lerp(-0.45f, 0.65f, way), 12 }, 14 * bright, WHITE, bright, 0.2f);
}

void backlash(const TStage& on)
{
    const float shown = life(on.t, 0, 0.12f, 0.88f, 1.1f);
    const float hit = part(on.t, 0.20f, 0.36f);
    const float gone = part(on.t, 0.62f, 0.95f);
    const float s = on.side;
    const V3 at = { s * -on.R * 0.28f, on.H * 0.76f, on.R * 0.9f };
    const V3 face = at + V3{ s * 9, 0, 8 };
    const float beat = clamp01(1 - std::abs(on.t - 0.36f) * 7);
    on.Pool(0xb088ff, 0.5f * shown + 0.6f * beat);
    TPose pose = pop(on.t * 2.4f, std::min<float>(23.0f, on.H * 0.27f)).Z(-0.18f * s);
    pose.Y(s * (0.85f - 0.35f * hit)).X(-0.12f).Z(-0.1f * s * beat).To(at - V3{ s * 6 * beat, 0, 0 });
    TLook look;
    look.alpha = shown;
    look.glow = 0xc0a0ff;
    look.glowing = 0.6f * beat;
    on.Solid(buckler(), pose, look);
    // The spell comes from below and is thrown back up.
    const V3 from = face + V3{ s * 105, -72, 20 };
    const V3 to = face + V3{ s * 120, 88, 0 };
    const float in = hit * (1 - gone);
    if (on.t > 0.15f && in > 0) {
        for (u32 i = 0; i < 2; ++i)
            arc(on, from + (face - from) * (gone * 0.9f), from + (face - from) * hit, 9, 0xb490ff, 2.6f, 0.9f * in, 3 + i);
    }
    const float out = part(on.t, 0.36f, 0.50f);
    const float fade = 1 - part(on.t, 0.72f, 1.0f);
    if (out > 0 && fade > 0)
        for (u32 i = 0; i < 2; ++i)
            arc(on, face + (to - face) * part(on.t, 0.70f, 1.0f), face + (to - face) * out, 11, 0xc8a8ff, 3.2f, fade, 9 + i);
    on.Star(face, 34 * sinf(part(on.t, 0.33f, 0.98f) * PI) * (0.8f + 0.2f * sinf(on.t * 60)), 0xc8b0ff, 1, on.t * 2);
    sparks(on, 16, face, 95, part(on.t, 0.36f, 0.85f), 0xe0d0ff, 1.6f);
}

void resisted(const TStage& on)
{
    const float shown = life(on.t, 0, 0.12f, 0.85f, 1.05f);
    const float s = on.side;
    const float near = on.R * 0.9f;
    const V3 at = { s * on.R * 1.45f, bodyMiddle(on) + 17 + near * DOWN / UP, near };   // before the stack
    on.Pool(0x7898ff, 0.6f * shown);
    TPose pose = pop(on.t * 2.4f, std::min<float>(30.0f, on.H * 0.36f));
    pose.Size3(s, 1, 1);
    pose.Y(s * 0.55f).X(-0.1f).To(at);
    TLook look;
    look.alpha = shown;
    on.Solid(shieldForm(0), pose, look);
    // One spark after the other dies on it.
    for (i32 i = 0; i < 6; ++i) {
        TChance chance(on.seed, i);
        const float when = 0.12f + 0.11f * static_cast<float>(i);
        const float fly = part(on.t, when, when + 0.12f);
        const float die = part(on.t, when + 0.12f, when + 0.34f);
        const V3 goal = at + V3{ s * 8, chance(-14, 14), 10 };
        const V3 from = goal + V3{ s * chance(70, 110), chance(-50, 50), 0 };
        if (fly > 0 && fly < 1)
            on.Streak(from + (goal - from) * fly, goal - from, 16, 3, 0xd8e0ff, 1);
        if (die > 0) {
            on.Star(goal, 20 * (1 - die), WHITE, 1 - die, 0.4f);
            sparks(on, 5, goal, 60, die, 0xc8d4ff, 1.4f, static_cast<u32>(i) * 13);
        }
    }
}

void slayer(const TStage& on)
{
    const float HIT = 0.40f;
    const float shown = life(on.t, 0, 0.12f, 0.80f, 1.08f);
    const float size = std::min<float>(33.0f, on.H * 0.38f);
    // The blow comes up from below with the shield.
    const V3 at = { 4, bodyMiddle(on) + lerp(2, 20, ease(part(on.t, 0.18f, HIT))), on.R * 0.9f };
    const float open = easeOut(part(on.t, HIT, 1.0f));
    const float beat = on.t < HIT ? 0 : 1 - part(on.t, HIT, HIT + 0.2f);
    on.Pool(0xff5020, 0.6f * shown * part(on.t, HIT - 0.05f, HIT) + 0.8f * beat);
    TLook look;
    look.alpha = shown;
    if (on.t < HIT) {
        TPose pose = pop(on.t * 2.6f, size);
        pose.Size3(on.side, 1, 1);
        on.Solid(shieldForm(5), pose.Y(0.3f - 0.3f * part(on.t, 0, HIT)).X(-0.1f).To(at), look);
    } else {
        look.glow = 0xff5018;
        look.glowing = 0.45f * beat;
        for (i32 i = 0; i < 2; ++i) {
            const float s = i ? 1.0f : -1.0f;
            // They lean apart, joined at the point a little longer.
            TPose pose = TPose().Size(size).To({ 0, size, 0 }).Size3(on.side, 1, 1);
            pose.Y(s * 0.25f * open).Z(-s * 0.30f * open).X(-0.1f).To({ 0, -size, 0 });
            on.Solid(shieldForm(on.side > 0 ? 3 + i : 4 - i), pose.To(at + V3{ s * (1 + 7 * open), -5 * open * open, 0 }), look);
        }
        // The blood of a dragon burns.
        const float gush = life(on.t, HIT, HIT + 0.05f, 0.75f, 1.05f);
        for (i32 i = 0; i < 22; ++i) {
            TChance chance(on.seed, i);
            const float age = whole((on.t - HIT) * chance(1.6f, 2.6f) + chance());
            const V3 p = at + V3{ chance(-7, 7) * (1 + age), size * chance(-0.2f, 0.7f) - 70 * age * age, 3 };
            on.Puff(p, 8 * (1.1f - age), chance(0, 6), blendRgb(0xffb040, 0xb01008, age), gush * (1 - age), true, i % 2 == 0, 1.6f);
        }
    }
    // The blade falls through the middle.
    const float swing = on.t < HIT ? ease(part(on.t, 0.14f, HIT)) : 1;
    const float raise = sinf(part(on.t, 0.05f, HIT) * PI) * 0.35f;
    TPose blade = TPose().Size(on.H * 0.88f).Z(-lerp(-0.15f, 2.25f, swing) + raise);
    look.glow = 0xfff0d0;
    look.glowing = 0.55f * beat;
    on.Solid(sword(), blade.To(at + V3{ -size * 1.15f, size * lerp(0.35f, 0.95f, swing), 14 }), look);
    if (beat > 0) {
        on.Star(at + V3{ 0, 8, 20 }, 46 * beat, 0xffc070, beat, 0.3f);
        sparks(on, 22, at, 130, part(on.t, HIT, HIT + 0.5f), 0xffb050, 1.8f);
    }
}

// ---------------------------------------------------------------- blades

void counterstroke(const TStage& on)
{
    const float shown = life(on.t, 0, 0.12f, 0.85f, 1.05f);
    // They meet twice.
    const float first = 0.34f;
    const float second = 0.66f;
    const float apart = on.t < first ? 1 - ease(part(on.t, 0.10f, first))
                      : 0.45f * sinf(part(on.t, first, second) * PI);
    const float beat = std::max<float>(on.t < first ? 0 : 1 - part(on.t, first, first + 0.16f),
                                on.t < second ? 0 : 1 - part(on.t, second, second + 0.2f));
    const V3 meet = { 0, on.H * 0.80f, on.R + 6 };
    on.Pool(0xd0c0ff, 0.4f * shown + 0.7f * beat);
    TLook look;
    look.alpha = shown;
    look.glow = 0xd8d0ff;
    look.glowing = 0.4f * beat;
    for (i32 i = 0; i < 2; ++i) {
        const float s = i ? 1.0f : -1.0f;
        const float angle = s * (0.42f - 0.55f * apart);
        TPose pose = TPose().Size(on.H * 0.92f).Y(s * 0.5f).Z(angle);
        // The hilts stand apart below, the blades cross above.
        on.Solid(sword(), pose.To({ s * on.H * (0.30f + 0.06f * apart), on.H * 0.12f, on.R + 2 + s * 2 }), look);
    }
    if (beat > 0) {
        on.Star(meet, 44 * beat, 0xc8b0ff, 1, on.t * 3);
        on.Dot(meet, 30, 0xb090ff, 0.7f * beat);
    }
    sparks(on, 16, meet, 105, part(on.t, first, first + 0.42f), 0xf0e0ff, 1.7f);
    sparks(on, 20, meet, 120, part(on.t, second, second + 0.5f), 0xffe8c0, 1.7f, 40);
}

void frenzy(const TStage& on)
{
    const float shown = life(on.t, 0, 0.14f, 0.82f, 1.08f);
    on.Pool(0xff5040, 0.7f * shown);
    wind(on, 34, 0, on.H, on.R * 1.05f, on.R * 1.2f, 0xf0e4e4, 0.8f * shown, 22, 2.4f);
    wind(on, 10, 0, on.H, on.R * 1.2f, on.R * 1.35f, 0xff3828, 0.9f * shown, -17, 4);
    TLook look;
    look.alpha = shown;
    look.glow = 0xff4020;
    look.glowing = 0.10f;
    const float turn = 7 * on.t + 9 * on.t * on.t;
    for (i32 i = 0; i < 3; ++i) {
        const float angle = turn + static_cast<float>(i) * 2 * PI / 3;
        TPose pose = TPose().Size(on.H * 0.88f).Y(angle).Z(0.10f * sinf(angle));
        on.Solid(sword(), pose.To(around(angle, on.R * 1.25f, on.H * 0.16f)), look);
        on.Band([&](float s) { return around(angle - 1.1f * s, on.R * 1.25f, on.H * 0.95f); }, 10, 5, 0xffb0a0,
                [&](float s) { return 0.7f * shown * (1 - s); });
    }
}

void deathBlow(const TStage& on)
{
    const float HIT = 0.55f;
    const float shown = life(on.t, 0, 0.12f, 0.82f, 1.05f);
    const float s = -on.side;
    // Lifted for long, down in no time.
    const float swing = on.t < 0.42f ? -0.35f * ease(part(on.t, 0.1f, 0.42f)) : lerp(-0.35f, 1, powf(part(on.t, 0.42f, HIT), 2));
    const float beat = on.t < HIT ? 0 : 1 - part(on.t, HIT, HIT + 0.3f);
    const V3 grip = { -s * on.R * 1.5f, on.H * 0.72f, on.R + 4 };
    const auto turned = [&](float part) { return s * lerp(0.35f, 2.0f, part); };
    on.Pool(0xff4020, 0.3f * shown + beat);
    TLook look;
    look.alpha = shown;
    look.glow = 0xff5020;
    look.glowing = 0.15f + 0.5f * beat;
    const float length = on.H * 1.05f;
    if (on.t > 0.42f)
        on.Band([&](float k) {
                const float angle = turned(swing - 1.2f * k * part(on.t, 0.42f, HIT));
                return grip + V3{ sinf(angle) * length * 0.88f, cosf(angle) * length * 0.88f, 3 };
            }, 16, 15, 0xff7040, [&](float k) { return (1 - k) * (1 - part(on.t, HIT, HIT + 0.22f)); });
    on.Solid(sword(), TPose().Size(length).Z(-turned(swing)).To(grip), look);
    if (beat > 0) {
        const V3 at = { 0, on.H * 0.5f, on.R + 8 };
        on.Dot(at, 60 * beat, 0xffa040, beat);
        for (i32 i = 0; i < 9; ++i) {
            TChance chance(on.seed, i);
            const float angle = chance(0, 2 * PI);
            on.Streak(at + V3{ cosf(angle) * 26, sinf(angle) * 26, 0 }, { cosf(angle), sinf(angle), 0 }, 34 * chance(0.5f, 1), 3, 0xffe0a0, beat);
        }
        sparks(on, 26, at, 150, part(on.t, HIT, HIT + 0.55f), 0xff5028, 2);
    }
}

void precision(const TStage& on)
{
    const float shown = life(on.t, 0, 0.12f, 0.84f, 1.08f);
    const float lock = ease(part(on.t, 0.15f, 0.72f));
    const V3 at = { 0, bodyMiddle(on) + 4, 0 };
    const float size = on.H * 0.50f;
    on.Pool(0xc8dcff, 0.5f * shown);
    TLook look;
    look.alpha = shown;
    look.parted = true;
    // Three hoops tumble until they stand as one sight.
    for (i32 i = 0; i < 3; ++i) {
        const float loose = (1 - lock) * (5.5f + static_cast<float>(i) * 1.7f);
        TPose pose = TPose().Size(size * (1.12f - 0.13f * static_cast<float>(i)));
        pose.X(PI / 2 - 0.41f + loose * (i == 1 ? 0.3f : 1)).Y(loose * (i == 0 ? 0.4f : 1.1f)).To(at);
        look.glow = 0xd8ecff;
        look.glowing = 0.35f * part(on.t, 0.66f, 0.76f);
        on.Solid(ringForm(), pose, look);
    }
    const float aim = life(on.t, 0.60f, 0.74f, 0.88f, 1.12f);
    const V3 front = at + V3{ 0, 0, on.R + 4 };
    for (i32 i = 0; i < 4; ++i) {
        const float angle = static_cast<float>(i) * PI / 2;
        const V3 way = { cosf(angle), sinf(angle), 0 };
        on.Streak(front + way * (size * lerp(1.7f, 0.82f, easeOut(aim))), way, size * 0.42f, 2.2f, 0xe8f4ff, aim);
    }
    on.Star(front, 15 + 26 * aim * (1 - part(on.t, 0.8f, 1.1f)), 0xc8e0ff, std::max<float>(0.55f * shown, aim), on.t);
}

// ---------------------------------------------------------------- the elements

// A curtain of one element goes around the stack. A star over its head burns
// down through it, and the curtain falls to sparks.
void protection(const TStage& on, i32 kind)
{
    static const u32 lights[] = { 0xe0ecff, 0x58a8ff, 0xff8030, 0xd8b070 };
    const float shown = life(on.t, 0, 0.16f, 0.55f, 0.95f);
    const float top = on.H * 0.98f;
    const float r = on.R * 1.15f;
    on.Pool(lights[kind], 0.75f * life(on.t, 0, 0.16f, 0.85f, 1.15f));
    if (kind == 0) {
        wind(on, 38, 2, top, r * 0.95f, r * 1.08f, 0xd8e2ec, 0.9f * shown, 15, 3);
    } else if (kind == 1) {
        for (i32 row = 0; row < 7; ++row) {
            const float y = top * (0.08f + 0.14f * static_cast<float>(row));
            const float rr = r * (0.72f + 0.06f * static_cast<float>(row));
            for (i32 i = 0; i < 13; ++i) {
                TChance chance(on.seed, row * 13 + i);
                const float angle = (static_cast<float>(i) + 0.5f * static_cast<float>(row % 2)) * 2 * PI / 13 + on.t * (row % 2 ? 2.4f : 1.8f);
                const V3 p = around(angle, rr, y + 3 * sinf(on.t * 9 + angle * 3) - 26 * part(on.t, 0.55f + chance(0, 0.2f), 1.1f));
                const float a = shown * (on.Here(1) ? 0.85f : 0.65f);
                on.Blot(p, 9, 9, 0x2c60c8, a);
                on.Blot(p + V3{ 0, 0.8f, 0 }, 6.6f, 6.6f, 0x78b4f4, a);
                on.Dot(p + V3{ -2, 2.6f, 0 }, 3.2f, WHITE, a);
            }
        }
    } else if (kind == 2) {
        tongues(on, 34, r * 0.95f, on.H * 0.95f, 1.0f * shown);
    } else {
        TLook look;
        look.alpha = shown;
        for (i32 i = 0; i < 34; ++i) {
            TChance chance(on.seed, i);
            const float k = (static_cast<float>(i) + 0.5f) / 34;
            const float angle = static_cast<float>(i) * 2.399f + on.t * 2.6f;
            const float drop = part(on.t, 0.60f + chance(0, 0.15f), 1.0f);
            const float y = lerp(-20, k * top, spring(on.t * 3.5f - 0.5f * k)) - 60 * drop * drop;
            TPose pose = TPose().Size(chance(6.0f, 10.5f)).Size3(1.4f, 0.75f, 1).X(chance(0, 6) + on.t * chance(-3, 3)).Z(chance(-0.4f, 0.4f)).Y(-angle);
            on.Solid(rock(i), pose.To(around(angle, r * chance(0.92f, 1.08f), y)), look);
        }
    }
    const u32 star = kind == 1 ? 0xd8f0ff : kind == 0 ? WHITE : 0xffe880;
    const float burn = life(on.t, 0.10f, 0.28f, 0.45f, 0.75f);
    on.Star({ 0, on.H + 12, 6 }, 42 * burn, star, burn, on.t);
    // The front of sparks sinks.
    const float sink = part(on.t, 0.25f, 1.05f);
    for (i32 i = 0; i < 34 && sink > 0 && sink < 1; ++i) {
        TChance chance(on.seed + 9, i);
        const float own = clamp01(sink * 1.5f - chance(0, 0.5f));
        const float angle = chance(0, 2 * PI) + on.t * 2;
        on.Star(around(angle, r * 1.05f * sqrtf(clamp01(own * 5)), lerp(on.H + 10, -4, own)), chance(6, 13), star,
                sinf(own * PI) * (0.7f + 0.3f * sinf(on.t * 40 + chance(0, 6))));
    }
}

void tailWind(const TStage& on)
{
    const float shown = life(on.t, 0, 0.16f, 0.82f, 1.1f);
    const float tall = on.H * 1.12f;
    on.Pool(0xd0dce8, 0.4f * shown);
    // It leans, and its foot wanders.
    const auto axis = [&](float k) {
        return V3{ on.side * 12 * k * k + 7 * sinf(on.t * 9 + k * 3) * (1 - k * 0.5f), 0, 5 * cosf(on.t * 8 + k * 2.5f) };
    };
    for (i32 i = 0; i < 64; ++i) {
        TChance chance(on.seed, i);
        const float k = whole(chance() + on.t * chance(0.25f, 0.5f));
        const float r = lerp(on.R * 0.30f, on.R * 1.75f, powf(k, 1.6f));
        const float start = chance(0, 2 * PI) + on.t * lerp(26, 13, k);
        const float length = chance(1.6f, 3.4f);
        const float a = shown * std::min<float>(1.0f, 2.2f * sinf(powf(k, 0.6f) * PI)) * chance(0.6f, 1);
        // So many pieces that none is a fifth of a pixel off the curve.
        const i32 pieces = std::min<float>(16, std::max<float>(8, ceilf(length * sqrtf(r / 1.6f))));
        const u32 rgb = blendRgb(0x7c8894, WHITE, chance());
        on.Band([&](float s) { return axis(k) + around(start + length * s, r, tall * (k + 0.05f * s)); }, pieces,
                chance(2.5f, 6.5f), rgb, [&](float s) { return a * sinf(s * PI); }, i % 4 == 0);
    }
    for (i32 i = 0; i < 16; ++i) {
        TChance chance(on.seed + 3, i);
        const float age = whole(on.t * chance(1.5f, 2.5f) + chance());
        on.Puff(around(chance(0, 6.28f) + on.t * 9, on.R * (0.4f + 1.2f * age), 14 * age), 8 + 12 * age, chance(0, 6), 0xc8c0a8,
                0.5f * shown * (1 - age));
    }
    // Speed: streaks that run ahead.
    const float run = part(on.t, 0.55f, 1.15f);
    for (i32 i = 0; i < 9 && run > 0; ++i) {
        TChance chance(on.seed + 6, i);
        const float own = clamp01(run * 1.6f - chance(0, 0.6f));
        on.Streak({ on.side * lerp(-on.R * 1.4f, on.R * 3, own), chance(6, on.H * 0.9f), chance(-10, 16) }, { 1, 0, 0 }, 34, 2, 0xe8f4ff, sinf(own * PI));
    }
}

void muck(const TStage& on)
{
    const float shown = life(on.t, 0, 0.18f, 0.88f, 1.2f);
    const float r = on.R * 1.35f;
    for (i32 i = 0; i < 30; ++i) {
        TChance chance(on.seed, i);
        const float angle = static_cast<float>(i) * 2.399f;
        const float far = r * sqrtf(static_cast<float>(i) / 30) * easeOut(on.t * 4);
        on.Blot(around(angle, far, 0), 26, 13, chance() > 0.5f ? 0x4a2c10 : 0x5e3a18, 0.80f * shown);
    }
    TLook look;
    look.alpha = shown;
    for (i32 i = 0; i < 17; ++i) {
        TChance chance(on.seed + 2, i);
        const float angle = static_cast<float>(i) * 2.399f + 0.7f;
        const float far = r * lerp(0.62f, 1.0f, chance());
        const float beat = whole(on.t * chance(1.1f, 1.8f) + chance());
        const float tall = on.H * chance(0.22f, 0.52f) * sinf(beat * PI) * shown;
        const float wide = chance(13, 19);
        TPose pose = TPose().Size3(wide, std::max<float>(2.0f, tall), wide).Z(-0.25f * cosf(angle) + 0.1f * sinf(on.t * 12 + angle));
        on.Solid(spike(), pose.To(around(angle, far, -2)), look);
        // A drop leaves the tip and falls back.
        const V3 tip = around(angle, far * 0.9f, tall + 14 * sinf(clamp01(beat * 1.3f - 0.3f) * PI));
        if (beat > 0.4f) {
            on.Blot(tip, 4.5f, 6, 0x3c2008, shown);
            on.Blot(tip + V3{ -0.8f, 1, 0 }, 2, 2.6f, 0xb88850, shown);
        }
    }
    // The mud drags at the legs.
    for (i32 i = 0; i < 7; ++i) {
        TChance chance(on.seed + 4, i);
        const float angle = chance(0.15f, PI - 0.15f);
        const float tall = on.H * chance(0.15f, 0.38f) * shown;
        on.Cord([&](float s) { return around(angle, on.R * (1.1f - 0.45f * s), tall * s + 2 * sinf(on.t * 10 + s * 5)); }, 7, 5, 0x6a4420,
                [&](float s) { return 0.9f * shown * (1 - s * 0.8f); }, [](float s) { return 1.2f - s; });
    }
}

void disease(const TStage& on)
{
    const float shown = life(on.t, 0, 0.1f, 0.80f, 1.05f);
    on.Pool(0xb0b030, 0.4f * shown);
    smoke(on, 14, { 0, on.H * 0.35f, 0 }, on.R * 1.2f, 40, 26, 0x5a6018, 0.6f, on.t);
    // It is poured out over the stack and runs down.
    for (i32 i = 0; i < 34; ++i) {
        TChance chance(on.seed, i);
        const float start = chance(0, 0.45f);
        const float down = part(on.t, start, start + 0.62f);
        const float angle = static_cast<float>(i) * 2.399f;
        const float r = on.R * chance(0.35f, 0.95f);
        const float size = chance(6, 12) * std::min<float>(1, down * 6);
        const V3 p = around(angle, r, lerp(on.H * 1.12f, chance(0, 12), powf(down, 1.8f)));
        TLook look;
        look.alpha = shown * (down > 0 ? 1.0f : 0.0f);
        look.tint = chance() > 0.5f ? 0x9a9020 : 0x70761a;
        on.Solid(rock(i), TPose().Size(size).X(chance(0, 6) + on.t).Y(chance(0, 6)).To(p), look);
        on.Dot(p + V3{ -size * 0.3f, size * 0.45f, 0.1f }, size * 0.34f, 0xf4f4a0, 0.8f * look.alpha);
    }
    for (i32 i = 0; i < 9; ++i) {   // flies
        TChance chance(on.seed + 8, i);
        const float a = on.t * chance(9, 16) + chance(0, 6);
        const V3 p = { on.R * 1.3f * cosf(a), on.H * chance(0.4f, 1.1f) + 9 * sinf(a * 2.3f), on.R * sinf(a) };
        on.Blot(p, 2.6f, 2.2f, 0x0c0c08, shown);
    }
}

// ---------------------------------------------------------------- blessings

void prayer(const TStage& on)
{
    const float shown = life(on.t, 0, 0.18f, 0.80f, 1.15f);
    on.Pool(0xffe890, shown, 1.1f);
    on.Beam(0, -1, 34, 0xffe48c, 0.55f * shown);
    for (i32 i = 0; i < 6; ++i) {
        TChance chance(on.seed, i);
        const float angle = static_cast<float>(i) * PI / 3 + on.t * 1.1f;
        const V3 p = around(angle, on.R * 0.85f, 0);
        on.Beam(p.x, p.z, chance(5, 9), 0xfff4c8, 0.42f * shown * (0.75f + 0.25f * sinf(on.t * 12 + chance(0, 6))));
    }
    on.Beam(0, 1, 15, 0xfff8dc, 0.30f * shown);
    // Attack, defense, speed: three rings come down and lie at the feet.
    for (i32 i = 0; i < 3; ++i) {
        const float down = ease(part(on.t, 0.08f + 0.15f * static_cast<float>(i), 0.55f + 0.15f * static_cast<float>(i)));
        on.Wave(on.R * (1.0f + 0.18f * static_cast<float>(i) * down), 0xffe08c, 0.9f * shown * std::min<float>(1, down * 6),
                on.H * 1.5f * (1 - down));
    }
    starfall(on, 22, on.H * 1.7f, 0, on.R * 1.2f, 0xfff0b0, shown, 9, 0.9f);
}

void bless(const TStage& on)
{
    const float shown = life(on.t, 0, 0.12f, 0.88f, 1.08f);
    const float tilt = ease(part(on.t, 0.18f, 0.42f)) * (1 - ease(part(on.t, 0.78f, 0.92f)));
    const float size = std::min<float>(21.0f, on.H * 0.26f);
    const V3 at = { -on.side * 14, above(on, on.H + size * 1.1f, size * 1.2f), 8 };
    const V3 lip = at + V3{ on.side * size * 0.85f, size * 0.12f, 2 };
    on.Pool(0xffd870, 0.35f * shown + 0.65f * tilt);
    TLook look;
    look.alpha = shown;
    look.glow = 0xffe8a0;
    look.glowing = 0.10f + 0.12f * tilt;
    on.Dot(at, size * 2.2f, 0xffd060, 0.35f * shown);
    const TPose pose = pop(on.t * 2.4f, size).Y(on.t * 2.2f).X(0.12f).Z(-on.side * 1.15f * tilt).To(at);
    on.Alike(at, size, 1.5f, [&](const TStage& one) { one.Solid(chalice(), pose, look); });
    // Light runs over the lip and down on the stack.
    const float pour = tilt;
    if (pour > 0) {
        const V3 end = { 0, on.H * 0.62f, 6 };
        const auto way = [&](float s) {
            return V3{ lerp(lip.x, end.x, 1 - (1 - s) * (1 - s)), lerp(lip.y, end.y, s * s * 0.6f + s * 0.4f), 6 };
        };
        on.Band(way, 12, 9, GOLD, [&](float) { return 0.8f * pour; });
        on.Band(way, 12, 3.6f, 0xfffce0, [&](float s) { return pour * (0.8f + 0.2f * sinf(s * 20 - on.t * 60)); });
        on.Dot(end, 34, 28, 0xffe490, 0.6f * pour);
        for (i32 i = 0; i < 26; ++i) {
            TChance chance(on.seed, i);
            const float age = whole(on.t * chance(1.4f, 2.2f) + chance());
            const float angle = chance(0, 2 * PI);
            const V3 p = around(angle, on.R * (0.25f + 0.85f * sqrtf(age)), lerp(on.H * 0.85f, 0, age * age));
            on.Star(p, chance(5, 11), 0xffec90, pour * sinf(age * PI));
        }
    }
    const float last = part(on.t, 0.80f, 1.25f);
    on.Wave(on.R * (0.7f + 1.1f * easeOut(last)), 0xffe08c, sinf(last * PI));
}

// Wings spread over the stack: gold for joy, black for grief.
void eagle(const TStage& on, bool glad)
{
    const float shown = life(on.t, 0, 0.12f, 0.86f, 1.08f);
    const float night = glad ? 0 : ease(part(on.t, 0.18f, 0.45f));
    const float size = std::min<float>(41.0f, on.H * 0.5f);
    const V3 at = { 0, above(on, on.H - size * 0.02f, size * 0.55f) + (glad ? 1.5f * sinf(on.t * 8) : -3 * night), 6 };
    // Joy lifts the wings, grief lets them hang: the arms a little, the long feathers far.
    const float lift = glad ? ease(part(on.t, 0.05f, 0.36f)) : 1 - night;
    const float beat = 0.05f * sinf(on.t * 9) * lift;
    const float arm = lerp(-0.10f, 0.20f, lift) + beat;
    const float hand = lerp(-0.50f, 0.34f, lift) + beat * 1.6f;
    const u32 light = glad ? 0xffd860 : blendRgb(0xffd060, 0x5860a0, night);
    on.Pool(light, 0.7f * shown * (1 - 0.4f * night));
    if (glad)
        on.Dot(at, size * 1.9f, size * 1.0f, 0xffc850, 0.22f * shown);
    TLook look;
    look.alpha = shown;
    look.tint = blendRgb(WHITE, 0x46424c, night);
    look.glow = 0xffa010;
    look.glowing = 0.10f * (1 - night);
    // The original's looks aside, against the way of the stack.
    const float turn = 0.12f * sinf(on.t * 5);
    on.Alike(at, size, 1.4f, [&](const TStage& one) {
        for (i32 i = 0; i < 2; ++i) {
            const float s = i ? -1.0f : 1.0f;
            for (i32 joint = 0; joint < 2; ++joint) {
                TPose wing;
                if (joint == 0)
                    wing.Z(hand).To(EAGLE_WRIST);
                wing.Z(arm).To({ 0.10f, 0.17f, -0.03f });
                // Mirrored, and turned with the body.
                wing.a.x *= s; wing.b.x *= s; wing.c.x *= s; wing.at.x *= s;
                wing.Y(turn).X(-0.05f);
                wing.Size(size);
                wing.at = wing.at * size;
                one.Solid(joint == 0 ? eagleHand() : eagleWing(), wing.To(at), look);
            }
        }
        TPose body = TPose().Size(size).Size3(on.side, 1, 1);
        one.Solid(eagleBody(), body.Y(turn).X(-0.05f - 0.1f * night).To(at), look);
    });
    if (glad) {
        starfall(on, 90, on.H * 0.98f, 0, on.R * 0.72f, 0xffe850, shown * part(on.t, 0.12f, 0.35f), 15, 0.8f);
        return;
    }
    // Black feathers rain from the wings, so many that they hide the stack, and
    // a grey veil comes down with them.
    const float front = part(on.t, 0.20f, 0.50f);
    on.batch.Use(LIGHT_GLOW, platform::overlayBlends);
    for (i32 i = 0; i < 170; ++i) {
        TChance chance(on.seed, i);
        const float age = whole(on.t * chance(1.0f, 1.7f) + chance());
        const float a = shown * night * std::min<float>(1.0f, sinf(age * PI) * 2.2f) * (age < front * 1.1f ? 1 : 0);
        const V3 p = around(chance(0, 2 * PI) + sinf(age * 6) * 0.25f, on.R * sqrtf(chance(0.02f, 0.62f)), lerp(on.H * 0.84f, -2, age));
        if (a <= 0 || !on.Here(p.z))
            continue;
        const float lean = sinf(on.t * 6 + chance(0, 6)) * 0.07f;
        const float length = chance(9, 18);
        on.batch.Turned(on.X(p), on.Y(p), 2.8f, length, lean, lightColor(i % 6 == 0 ? 0x383848 : 0x050508, a * on.strength));
        on.batch.Turned(on.X(p), on.Y(p), 1.9f, length * 0.85f, lean, lightColor(i % 6 == 0 ? 0x4c4c60 : 0x08080c, a * on.strength));
    }
    for (i32 i = 0; i < 12; ++i) {
        TChance chance(on.seed + 1, i);
        const float down = part(on.t, 0.25f + chance(0, 0.2f), 0.95f);
        on.Puff(around(chance(0, 6.28f), on.R * chance(0.2f, 0.9f), lerp(on.H * 1.1f, on.H * 0.2f, down)), 24, chance(0, 6), 0x14141c,
                0.55f * shown * night * sinf(down * PI));
    }
}

void luck(const TStage& on, bool good)
{
    const float shown = life(on.t, 0, 0.12f, 0.86f, 1.08f);
    const float size = std::min<float>(22.0f, on.H * 0.27f);
    const float fall = good ? 0 : powf(part(on.t, 0.55f, 0.95f), 2);
    const V3 at = { 0, above(on, on.H + size * 0.55f, size * 1.1f) - (good ? 0 : on.H * 0.45f * fall), good ? 8.0f : 8 + 18 * fall };
    const u32 light = good ? 0xffd860 : 0x90b090;
    on.Pool(light, (good ? 0.7f : 0.35f) * shown);
    if (good)
        on.Dot(at, size * 2.1f, 0xffc850, 0.45f * shown);
    TLook look;
    look.alpha = shown * (1 - part(on.t, 0.9f, 1.05f));
    look.glow = light;
    look.glowing = good ? 0.10f : 0;
    TPose pose = pop(on.t * 2.4f, size);
    if (good)
        pose.Y(1.1f * sinf(on.t * 5.5f));
    else   // it hangs the wrong way, so that the luck runs out, and slips from its nail
        pose.Z(PI + 0.25f * sinf(on.t * 9) + 1.6f * fall).Y(0.45f * sinf(on.t * 5));
    on.Solid(horseshoe(good), pose.To(at), look);
    if (good) {
        const float glint = life(on.t, 0.2f, 0.4f, 0.45f, 0.65f);
        on.Star(at + V3{ size * 0.75f, size * 0.5f, 14 }, 26 * glint, WHITE, glint, 0.2f);
        starfall(on, 26, on.H * 0.98f, 0, on.R * 1.1f, 0xfff0a0, shown * part(on.t, 0.1f, 0.3f), 11, 1.1f);
        return;
    }
    for (i32 i = 0; i < 30; ++i) {
        TChance chance(on.seed, i);
        const float age = whole(on.t * chance(0.9f, 1.4f) + chance());
        const V3 p = around(chance(0, 6.28f), on.R * chance(0.2f, 1.1f), lerp(on.H * 0.98f, 0, powf(age, 1.4f)));
        on.Blot(p, 11, 9, 0x0a0c08, 0.55f * shown * part(on.t, 0.08f, 0.3f) * sinf(age * PI));
        on.Puff(p, chance(13, 22), chance(0, 6) + age, i % 4 ? 0x10140f : 0x3c4c3c, 1.0f * shown * part(on.t, 0.08f, 0.3f) * sinf(age * PI));
    }
}

void cure(const TStage& on)
{
    const float shown = life(on.t, 0, 0.1f, 0.88f, 1.15f);
    on.Pool(0xa8dcff, 0.75f * shown);
    // Three trails wind up around the stack and take the evil with them.
    for (i32 k = 0; k < 3; ++k) {
        const float head = lerp(-0.1f, 1.45f, on.t);
        for (i32 i = 0; i < 26; ++i) {
            TChance chance(on.seed, k * 40 + i);
            const float s = head - 0.024f * static_cast<float>(i);
            if (s < 0 || s > 1.12f)
                continue;
            const float angle = static_cast<float>(k) * 2 * PI / 3 + s * 8.5f;
            const float old = static_cast<float>(i) / 26;
            const V3 p = around(angle, on.R * (1.2f - 0.25f * s) + chance(-3, 3), on.H * 1.1f * s + chance(-4, 4));
            on.Star(p, lerp(15, 4, old) * chance(0.7f, 1.2f), k == 1 ? 0xf0a8ff : 0x90ccff, (1 - old) * shown, 0.3f);
        }
        on.Band([&](float s) {
                const float at = clamp01(head - 0.6f * s);
                return around(static_cast<float>(k) * 2 * PI / 3 + at * 8.5f, on.R * (1.2f - 0.25f * at), on.H * 1.1f * at);
            }, 24, 6, 0x78bcff, [&](float s) { return 0.55f * (1 - s) * shown; });
    }
    const float beat = part(on.t, 0.60f, 1.2f);
    on.Dot({ 0, bodyMiddle(on), 4 }, on.R * 1.3f, on.H * 0.7f, 0xd8f4ff, 0.7f * sinf(beat * PI));
    on.Wave(on.R * (0.6f + 1.3f * easeOut(beat)), 0xb0e4ff, sinf(beat * PI));
}

void stoneSkin(const TStage& on)
{
    const float gone = part(on.t, 0.78f, 1.08f);
    const i32 ROWS = 6;
    const float wide = on.R * 1.02f;
    const i32 COLUMNS = std::max<float>(9, static_cast<i32>(wide * 2 * PI / 21));
    const float size = 2 * PI * wide / static_cast<float>(COLUMNS) * 0.60f;
    on.Pool(0xa8b8c8, 0.4f * life(on.t, 0, 0.2f, 0.8f, 1.1f));
    const float glint = part(on.t, 0.60f, 0.86f);
    for (i32 row = 0; row < ROWS; ++row) {
        const float up = (static_cast<float>(row) + 0.35f) / ROWS;
        for (i32 i = 0; i < COLUMNS; ++i) {
            TChance chance(on.seed, row * 50 + i);
            const float start = 0.46f * up + chance(0, 0.08f);
            const float in = spring(part(on.t, start, start + 0.24f));
            const float alpha = std::min<float>(1, part(on.t, start, start + 0.08f)) * (1 - ease(gone));
            if (alpha <= 0)
                continue;
            const float angle = (static_cast<float>(i) + 0.5f * static_cast<float>(row % 2)) * 2 * PI / static_cast<float>(COLUMNS);
            const float r = wide * (1.75f - 0.75f * in + 0.25f * ease(gone));
            TLook look;
            look.alpha = alpha;
            look.tint = blendRgb(0xb0b8c4, WHITE, chance());
            look.glow = 0xd8ecff;
            look.glowing = 0.85f * clamp01(1 - std::abs(up - glint * 1.4f + 0.2f) * 6) * sinf(glint * PI);
            // The faces look away from the stack.
            TPose pose = TPose().Size(size).Z(0.52f).X(-0.12f + 2 * (1 - in)).Y(PI / 2 - angle);
            on.Solid(plate(), pose.To(around(angle, r, on.H * 0.98f * up)), look);
        }
    }
}

// ---------------------------------------------------------------- curses

void lookOfSkull(const TStage& on, TPose pose, float alpha, float open, u32 eyes, float burning, u32 tint = WHITE)
{
    TLook look;
    look.alpha = alpha;
    look.tint = tint;
    TPose low = TPose().X(0.30f * open);
    low.at = { 0, 0.10f - 0.16f * open, 0 };
    const auto put = [&](const TPose& own) {
        TPose all;
        all.a = pose.Turn(own.a);
        all.b = pose.Turn(own.b);
        all.c = pose.Turn(own.c);
        all.at = pose.Place(own.at);
        return all;
    };
    on.Solid(jaw(), put(low), look);
    on.Solid(skull(), pose, look);
    const float size = sqrtf(dot(pose.a, pose.a));
    for (i32 i = -1; i <= 1; i += 2) {
        V3 eye = pose.Place({ static_cast<float>(i) * 0.27f, -0.08f, 0.72f });
        eye.z = std::max<float>(eye.z, on.behind ? eye.z : 0.1f);
        on.Dot(eye, size * 0.34f, eyes, alpha * burning);
        on.Dot(eye, size * 0.13f, blendRgb(eyes, WHITE, 0.6f), alpha * burning);
    }
}

void curse(const TStage& on)
{
    const float shown = life(on.t, 0, 0.12f, 0.86f, 1.06f);
    const float beat = powf(std::max<float>(0, sinf(on.t * 13)), 3);
    const float size = std::min<float>(33.0f, on.H * 0.40f);
    const V3 at = { on.side * 12, on.H + 2 + 4 * sinf(on.t * 9), 9 };
    on.Pool(0xff3020, 0.55f * shown * (0.6f + 0.4f * beat));
    smoke(on, 16, { 0, 0, 0 }, on.R * 1.1f, on.H * 0.7f, 24, 0x1c0408, 0.8f, on.t);
    TPose pose = pop(on.t * 2.4f, size).Y(-on.side * 0.35f).Z(-on.side * (0.95f + 0.22f * sinf(on.t * 9)));
    TLook look;
    look.alpha = shown;
    pose.To(at);
    on.Alike(at, size, 2.1f, [&](const TStage& one) { one.Solid(mace(), pose, look); });
    const V3 head = pose.Place({ 0, 0.26f, 0 });
    for (i32 i = -1; i <= 1; i += 2)
        on.Dot(pose.Place({ static_cast<float>(i) * 0.10f, 0.24f, 0.28f }) + V3{ 0, 0, 3 }, 6, 0xff2010, shown * (0.6f + 0.4f * beat));
    // Blood drips from the skull on the stack.
    for (i32 i = 0; i < 22; ++i) {
        TChance chance(on.seed, i);
        const float age = whole(on.t * chance(1.3f, 2.0f) + chance());
        const float a = shown * part(on.t, 0.14f, 0.3f) * (age < 0.85f ? 1 : (1 - age) / 0.15f);
        const V3 p = { head.x + chance(-13, 13), lerp(head.y - 8, on.H * 0.05f, age * age), chance(4, 18) };
        on.Blot(p, 3.0f, 5 + 7 * age, 0x780408, a);
        on.Blot(p - V3{ 0, 2, 0 }, 2, 3, 0xff3028, a);
    }
}

void fear(const TStage& on)
{
    const float shown = life(on.t, 0, 0.16f, 0.80f, 1.05f);
    const float size = std::min<float>(36.0f, on.H * 0.42f) * (1 + 0.45f * part(on.t, 0.7f, 1.05f));
    on.Pool(0x6040a0, 0.35f * shown);
    smoke(on, 24, { 0, on.H * 0.2f, -1 }, on.R * 1.5f, on.H * 0.7f, 34, 0x0c0814, 0.85f, on.t);
    smoke(on, 8, { 0, 0, on.R * 1.2f }, on.R * 0.5f, on.H * 0.4f, 24, 0x140c20, 0.6f, on.t);
    const float open = 0.5f + 0.5f * sinf(on.t * 22);
    TPose pose = TPose().Size(size).Y(0.35f * sinf(on.t * 6)).X(-0.1f).To({ 0, on.H * 0.72f + 6 * on.t, on.R });
    lookOfSkull(on, pose, 0.78f * shown, open, 0xff2818, 0.7f + 0.3f * sinf(on.t * 25));
}

void weakness(const TStage& on, bool acid)
{
    const float shown = life(on.t, 0, 0.12f, 0.80f, 1.08f);
    const u32 dark = acid ? 0xc05808 : 0x187c10;
    const u32 light = acid ? 0xffc030 : 0x90ff40;
    const u32 core = acid ? 0xfffcc8 : 0xf0ffc0;
    on.Pool(light, 0.7f * shown);
    for (i32 i = 0; i < 44; ++i) {
        TChance chance(on.seed, i);
        // They come together on the stack, then run down and take its strength.
        const float in = easeOut(part(on.t, chance(0, 0.25f), 0.62f));
        const float drop = part(on.t, 0.55f + chance(0, 0.2f), 1.1f);
        const float lat = chance(-0.95f, 0.95f);
        const float angle = chance(0, 2 * PI) + on.t * 2.4f;
        const float far = lerp(1.7f, 0.98f, in);
        const float ring = sqrtf(1 - lat * lat);
        V3 p = around(angle, on.R * 1.15f * far * ring, bodyMiddle(on) + on.H * 0.52f * far * lat);
        p.y = lerp(p.y, 2, drop * drop);
        const float size = chance(4.5f, 10) * (0.7f + 0.3f * sinf(on.t * 14 + chance(0, 6)));
        on.Dot(p, size * 1.9f, light, 0.42f * shown);
        on.Blot(p, size, size * (1 + 0.5f * drop), dark, shown);
        on.Blot(p, size * 0.72f, size * 0.75f, light, shown);
        on.Dot(p + V3{ -size * 0.2f, size * 0.25f, 0 }, size * 0.42f, core, shown);
    }
    if (acid)
        smoke(on, 14, { 0, on.H * 0.3f, 0 }, on.R, on.H * 0.8f, 20, 0xd8d8a0, 0.55f, on.t - 0.2f);
    else
        on.Wave(on.R * (1.7f - 0.9f * ease(on.t)), 0x80ff40, 0.6f * shown);
}

void berserk(const TStage& on)
{
    const float shown = life(on.t, 0, 0.12f, 0.80f, 1.12f);
    const float wild = 1 + 0.10f * sinf(on.t * 40);
    on.Pool(0xff3020, 0.8f * shown);
    on.Dot({ 0, on.H * 0.78f, 4 }, on.R * 0.9f, on.H * 0.3f, 0xff1808, 0.45f * shown * (0.6f + 0.4f * sinf(on.t * 24)));
    for (i32 k = 0; k < 4; ++k) {
        const float own = static_cast<float>(k);
        const float y = on.H * (0.18f + 0.24f * own);
        const float turn = on.t * (k % 2 ? -11.0f : 10.0f) + own * 1.9f;
        const float tilt = 0.55f * sinf(on.t * 7 + own * 2.1f);
        const auto way = [&](float s) {
            const float a = turn + s * 4.6f;
            V3 p = around(a, on.R * 1.12f * wild * (1 + 0.12f * sinf(s * 9 + own)), y);
            p.y += tilt * p.x + 9 * sinf(s * 6 + on.t * 9 + own);
            return p;
        };
        const auto wide = [](float s) { return 0.25f + 0.9f * sinf(s * PI); };
        on.Band(way, 34, 11, 0xff2010, [&](float s) { return 0.5f * shown * sinf(s * PI); });
        on.Cord(way, 34, 4.2f, 0xd81410, [&](float) { return shown; }, wide, 0.75f);
    }
    sparks(on, 18, { 0, on.H * 0.6f, 0 }, 100, part(on.t, 0.55f, 1.2f), 0xff5038, 1.6f);
}

void hypnotize(const TStage& on)
{
    const float shown = life(on.t, 0, 0.12f, 0.86f, 1.06f);
    const float angle = 0.62f * sinf(on.t * 9.5f);
    const float rope = on.H * 0.72f;
    const V3 pin = { 0, on.H * 1.18f, on.R + 2 };
    const V3 down = { sinf(angle), -cosf(angle), 0 };
    const V3 ballAt = pin + down * rope;
    const float size = std::min<float>(17.0f, on.H * 0.20f);
    on.Pool(0xb090ff, 0.55f * shown);
    // The eye follows: rings go out from the ball.
    for (i32 i = 0; i < 4; ++i) {
        const float age = whole(on.t * 1.6f + static_cast<float>(i) * 0.25f);
        on.Halo(ballAt - V3{ 0, 0, 1 }, size + on.H * 0.75f * age, i % 2 ? 0xd0a0ff : 0x8070ff, 0.65f * shown * (1 - age) * std::min<float>(1.0f, age * 5));
    }
    TLook look;
    look.alpha = shown;
    const i32 LINKS = 9;
    for (i32 i = 0; i < LINKS; ++i) {
        const float s = (static_cast<float>(i) + 0.4f) / LINKS;
        on.Solid(link(), TPose().Size(4.6f).Y(i % 2 ? 1.25f : 0.25f).Z(angle).To(pin + down * ((rope - size) * s)), look);
    }
    if (on.Here(ballAt.z)) {
        // The spiral is wound and turns as in the original: outward with the clock,
        // turning against it. The mesh lies along its arms, or they would be ragged.
        const i32 RINGS = 18;
        const i32 ARM = 5;
        const i32 AROUND = 4 * (ARM + 1);
        const float spin = on.t * 4.1f + on.side * angle;
        platform::OverlayPoint net[2][AROUND + 1];
        on.batch.Use(LIGHT_PLAIN, platform::overlayBlends);
        for (i32 ring = 0; ring <= RINGS + 1; ++ring) {
            const float v = std::min<float>(1.0f, static_cast<float>(ring) / RINGS);   // the last is the soft outline
            const float r = sinf(v * PI / 2);
            const float reach = ring > RINGS ? size + 1.0f : size * r;
            const float soft = std::min<float>(0.35f, 0.4f / (size * r + 0.1f));
            for (i32 i = 0; i <= AROUND; ++i) {
                const i32 column = i % AROUND;
                const bool dark = column / (ARM + 1) % 2 != 0;
                const float inside = lerp(soft, PI / 2 - soft, static_cast<float>(column % (ARM + 1)) / ARM);
                const float a = spin - 8.0f * r - static_cast<float>(column / (ARM + 1)) * PI / 2 - inside;
                const float x = on.side * cosf(a);
                const float y = sinf(a);
                const float lit = std::max<float>(0, r * (-0.50f * x + 0.62f * y) + 0.60f * cosf(v * PI / 2));
                const u32 rgb = scaleRgb(dark ? 0x0c0c0e : 0xf8f8f8, 0.66f + 0.40f * lit);
                net[1][i] = corner(on.X(ballAt) + reach * x, on.Y(ballAt) - reach * y, 0, 0,
                                   lightColor(rgb, ring > RINGS ? 0 : shown * on.strength));
            }
            for (i32 i = 0; ring > 0 && i < AROUND; ++i) {
                const platform::OverlayPoint quad[4] = { net[0][i], net[0][i + 1], net[1][i], net[1][i + 1] };
                on.batch.Quad(quad);
            }
            std::copy(net[1], net[1] + AROUND + 1, net[0]);
        }
    }
    on.Star(ballAt + V3{ -size * 0.4f, size * 0.5f, size }, 11 + 4 * sinf(on.t * 30), WHITE, 0.9f * shown);
}

void forgetfulness(const TStage& on)
{
    const float shown = life(on.t, 0, 0.14f, 0.72f, 1.1f);
    const float loose = ease(part(on.t, 0.55f, 1.15f));
    const float y = on.H * 0.84f;
    on.Pool(0xb0a0ff, 0.55f * shown);
    // A knot around the head, that comes apart.
    const auto knot = [&](float s) {
        const float a = s * 2 * PI * 2;
        const float b = s * 2 * PI * 5;
        const float r = on.R * (1.05f + 0.42f * cosf(b)) * (1 + 0.7f * loose);
        V3 p = around(a + on.t * 3.2f, r, y + (on.H * 0.17f + 26 * loose * sinf(s * 23)) * sinf(b));
        return p;
    };
    const auto left = [&](float s) { return shown * clamp01((1 - loose) * 1.6f - 0.6f * whole(s * 7.3f)); };
    on.Band(knot, 64, 13, 0x7060ff, [&](float s) { return 0.55f * left(s); });
    on.Band(knot, 64, 6.5f, 0x5448c8, left, false);
    on.Band(knot, 64, 4.2f, 0xc4b0f8, left, false, TShare(), -1.2f);
    on.Band(knot, 64, 1.7f, WHITE, [&](float s) { return left(s) * (0.55f + 0.45f * sinf(s * 60 + on.t * 30)); }, true, TShare(), -2.0f);
    for (i32 i = 0; i < 26; ++i) {   // thoughts that fly off
        TChance chance(on.seed, i);
        const float age = part(on.t, 0.45f + chance(0, 0.25f), 1.3f);
        const float angle = chance(0, 2 * PI) + age;
        on.Dot(around(angle, on.R * (1 + 1.4f * age), y + 34 * age * chance(0, 1.4f)), chance(3, 7), i % 2 ? 0xffb8f0 : 0xb0c0ff, sinf(age * PI));
    }
}

void blind(const TStage& on)
{
    const float y = on.H * 0.80f;
    const float beat = life(on.t, 0.42f, 0.60f, 0.66f, 0.92f);
    on.Pool(0xc8d0ff, 0.4f * life(on.t, 0, 0.1f, 0.8f, 1.1f) + 0.8f * beat);
    // What is left is the dark before its eyes.
    const float dark = life(on.t, 0.60f, 0.80f, 1.0f, 1.35f);
    for (i32 i = 0; i < 7; ++i) {
        TChance chance(on.seed + 2, i);
        on.Puff({ chance(-0.7f, 0.7f) * on.R, y + chance(-7, 7), 5 }, 19, chance(0, 6) + on.t, 0x05040c, 0.8f * dark);
    }
    for (i32 i = 0; i < 12; ++i) {
        TChance chance(on.seed, i);
        const float when = 0.02f + 0.055f * static_cast<float>(i);
        const float own = life(on.t, when, when + 0.10f, when + 0.12f, when + 0.34f);
        const V3 p = { chance(-1, 1) * on.R * 1.2f, y + chance(-22, 26), chance(4, 14) };
        on.Star(p, chance(18, 38) * own, 0xa8b0ff, own);
    }
    const V3 eyes = { 0, y, 16 };
    on.Star(eyes, 95 * beat, 0x98a4ff, beat);
    on.Star(eyes, 46 * beat, 0xc0c8ff, beat, PI / 4);
    on.Dot(eyes, 70 * beat, 0x8894ff, 0.55f * beat);
}

// ---------------------------------------------------------------- spheres

enum EOrb { ORB_LIFE, ORB_BONES, ORB_OFFERING, ORB_DRAIN, ORB_HEAL };

// The shades of the original's sprites. Those that raise the dead are gray, all three.
struct TOrbInk { u32 bright[2]; u32 dark[2]; u32 light; };
const TOrbInk g_grayOrb = { { 0x8c8c8e, 0xdcdcde }, { 0x3a3638, 0x807a7e }, 0xe4e4ec };
const TOrbInk g_greenOrb = { { 0x46b846, 0xbcecbc }, { 0x184c18, 0x42a83a }, 0x50f070 };
const TOrbInk g_blueOrb = { { 0x4a6cc0, 0xb4ccff }, { 0x000004, 0x21397b }, 0x6088ff };

// Light and dark turn into each other, and the stack stands inside. As in the
// original they go against the clock, and are mirrored if the stack looks to the left.
void orb(const TStage& on, EOrb kind)
{
    const bool swirls = kind == ORB_DRAIN || kind == ORB_HEAL;
    const TOrbInk& ink = kind == ORB_DRAIN ? g_greenOrb : kind == ORB_HEAL ? g_blueOrb : g_grayOrb;
    const float shown = life(on.t, 0, 0.18f, 0.76f, 1.08f);
    const float size = std::max<float>(on.H * 0.60f, on.R * 1.05f) * (0.75f + 0.25f * spring(on.t * 2.2f)) * (1 + 0.25f * ease(part(on.t, 0.76f, 1.08f)));
    const V3 at = { 0, bodyMiddle(on) + 2, 0 };
    on.Pool(ink.light, 0.5f * shown, 1.1f);
    if (kind == ORB_LIFE || kind == ORB_OFFERING) {
        on.Beam(0, -1, on.R * 1.2f, ink.light, 0.30f * shown);
        on.Beam(0, 1, on.R * 0.5f, WHITE, 0.14f * shown);
    }
    if (kind == ORB_BONES)
        smoke(on, 18, { 0, 0, 0 }, on.R * 1.5f, on.H * 0.6f, 26, 0x1c1a1e, 0.75f, on.t);

    // The mesh lies along the line between the two, so that the line is sharp.
    const i32 RINGS = 20;
    const i32 HALF = 20;
    const i32 AROUND = 2 * (HALF + 1);
    const float turn = (-163 + 406 * on.t) * PI / 180;
    // The swirl unwinds, and winds up again the other way.
    const float twist = swirls ? (0.48f - on.t) * (on.t < 0.48f ? 10.2f : 17.0f) : 0.0f;
    const float flash = 0.30f * part(on.t, 0.78f, 1.05f);
    platform::OverlayPoint net[2][AROUND + 1];
    on.batch.Use(LIGHT_PLAIN, platform::overlayBlends);
    for (i32 ring = 0; ring <= RINGS + 1; ++ring) {
        // The last ring is the soft outline.
        const float v = std::min<float>(1.0f, static_cast<float>(ring) / RINGS);
        const float r = sinf(v * PI / 2);
        const float reach = ring > RINGS ? size + 1.0f : size * r;
        const float near = cosf(v * PI / 2);
        const float soft = std::min<float>(0.3f, 0.5f / (size * r + 0.1f));
        const float line = turn + twist * (1 - r) + PI - v * PI / 2;
        const float clear = ring > RINGS ? 0 : on.behind ? 0.55f : lerp(0.88f, 0.46f, near);
        for (i32 i = 0; i <= AROUND; ++i) {
            const i32 column = i % AROUND;
            const bool dark = column > HALF;
            const float u = static_cast<float>(column % (HALF + 1)) / HALF;
            const float inside = lerp(soft, PI - soft, u);   // from the line, within its half
            const float a = line - inside - (dark ? PI : 0);
            const float x = r * cosf(a);
            const float y = r * sinf(a);
            // Veins, that go with the swirl.
            const float px = r * cosf(a - turn - twist * (1 - r));
            const float py = r * sinf(a - turn - twist * (1 - r));
            const float bent = 1.6f * sinf(3.1f * py + 2.2f * px + (dark ? 2.0f : 0.0f));
            const float vein = 0.5f + 0.5f * sinf(7.0f * px + bent + on.t * 2) * cosf(5.0f * py - bent * 0.7f);
            const u32* const pair = dark ? ink.dark : ink.bright;
            u32 rgb = blendRgb(pair[0], pair[1], vein);
            if (swirls && !dark)   // the bright rim of the arm
                rgb = blendRgb(rgb, WHITE, 0.85f * powf(1 - u, 7) * std::min<float>(1.0f, fabsf(twist)));
            const float lit = std::max<float>(0, -0.50f * x + 0.62f * y + 0.60f * near);
            rgb = blendRgb(scaleRgb(rgb, 0.84f + 0.24f * lit), WHITE, flash);
            net[1][i] = corner(on.X(at) + on.side * reach * cosf(a), on.Y(at) - reach * sinf(a), 0, 0,
                               lightColor(rgb, clear * shown * on.strength));
        }
        for (i32 i = 0; ring > 0 && i < AROUND; ++i) {
            const platform::OverlayPoint quad[4] = { net[0][i], net[0][i + 1], net[1][i], net[1][i + 1] };
            on.batch.Quad(quad);
        }
        std::copy(net[1], net[1] + AROUND + 1, net[0]);
    }

    on.Halo(at + V3{ 0, 0, 1 }, size * 1.02f, ink.light, 0.30f * shown);
    // One star stays, the other comes from the middle and goes over it to the edge.
    const float way = part(on.t, 0.13f, 0.68f);
    const float glint = 0.8f + 0.2f * sinf(on.t * 20);
    const V3 front = at + V3{ 0, 0, 1 };
    on.Star(front + V3{ on.side * size * -0.45f, size * 0.42f, 0 }, 17 * glint, WHITE, shown, 0.3f);
    on.Star(front + V3{ on.side * size * lerp(0.30f, -0.95f, way), size * (0.62f * sinf(way * PI) - 0.10f), 0 },
            (18 + 14 * sinf(way * PI)) * glint, WHITE, shown * (1 - part(on.t, 0.66f, 0.76f)), 0.45f);
    if (kind == ORB_DRAIN || kind == ORB_BONES)
        starfall(on, 16, 0, on.H * 1.2f, on.R * 1.4f, ink.light, shown, 7, 1.0f);
    else
        starfall(on, 20, 0, on.H * 1.5f, on.R * 1.3f, blendRgb(ink.light, WHITE, 0.4f), shown, 9, 1.0f);
    const float burst = part(on.t, 0.78f, 1.3f);
    on.Wave(on.R * (0.8f + 1.5f * easeOut(burst)), ink.light, sinf(burst * PI));
}

void antiMagic(const TStage& on)
{
    const float shown = life(on.t, 0, 0.12f, 0.80f, 1.12f);
    const float grown = spring(on.t * 2.2f) * (1 + 0.12f * part(on.t, 0.8f, 1.1f));
    const V3 at = { 0, bodyMiddle(on) + 2, 0 };
    on.Pool(0xb8ffd8, 0.7f * shown);
    const float tall = on.H * 0.62f * grown;
    const float wide = on.R * 1.3f * grown;
    // Stars on the nodes of a net.
    for (i32 row = 0; row < 6; ++row) {
        const float b = (static_cast<float>(row) + 0.5f) * PI / 6;
        const i32 count = std::max<float>(3, static_cast<i32>(11 * sinf(b)));
        for (i32 i = 0; i < count; ++i) {
            TChance chance(on.seed, row * 20 + i);
            const float a = 2 * PI * (static_cast<float>(i) + 0.5f * static_cast<float>(row % 2)) / static_cast<float>(count) + on.t * (row % 2 ? 1.6f : -1.6f);
            const V3 p = at + V3{ cosf(a) * sinf(b) * wide, cosf(b) * tall, sinf(a) * sinf(b) * wide };
            on.Star(p, chance(9, 17) * (0.75f + 0.25f * sinf(on.t * 26 + chance(0, 6))), i % 3 ? 0xa8ffc8 : 0xa0c8ff, shown);
        }
    }
    for (i32 k = 0; k < 3; ++k) {
        const float lean = static_cast<float>(k) * PI / 3 + on.t * 1.2f;
        on.Band([&](float s) {
                const float a = s * 2 * PI;
                return at + V3{ cosf(a) * wide * cosf(lean), sinf(a) * tall, cosf(a) * wide * sinf(lean) };
            }, 40, 4, 0x90f0c8, [&](float) { return 0.45f * shown; });
    }
    // The rosette in the middle.
    const float rays = shown * (1 - part(on.t, 0.62f, 0.95f));
    const V3 front = at + V3{ 0, 0, on.R };
    for (i32 i = 0; i < 12; ++i) {
        const float a = static_cast<float>(i) * PI / 6 + on.t * 1.5f;
        const float length = tall * (i % 2 ? 0.40f : 0.62f);
        on.Streak(front + V3{ cosf(a) * length * 0.6f, sinf(a) * length * 0.6f, 0 }, { cosf(a), sinf(a) / UP, 0 }, length * 0.7f, 2.2f,
                  i % 2 ? 0x80a0ff : 0xc0ffd0, 0.85f * rays);
    }
    on.Star(front, 26, WHITE, rays, on.t * 2);
    on.Halo(at + V3{ 0, 0, 2 }, tall * 1.02f, 0x80e0ff, 0.20f * shown);
}

void dispel(const TStage& on)
{
    const V3 at = { 0, bodyMiddle(on) + 2, 0 };
    const float grown = easeOut(on.t * 0.95f);
    const float fade = 1 - ease(part(on.t, 0.62f, 1.05f));
    const float r = lerp(8, on.H * 0.95f, grown);
    on.Pool(0x90a0ff, fade);
    on.Star(at + V3{ 0, 0, on.R }, 60 * (1 - part(on.t, 0, 0.3f)), 0x98a8ff, 1);
    on.Halo(at + V3{ 0, 0, 1 }, r, 0x4050ff, 0.42f * fade);
    on.Band([&](float s) { return at + V3{ cosf(s * 2 * PI) * r, sinf(s * 2 * PI) * r / UP, 1 }; }, 48, 4.5f, 0xb0b8ff,
            [&](float) { return 0.8f * fade; });
    for (i32 i = 0; i < 64; ++i) {
        TChance chance(on.seed + static_cast<u32>(on.t * 24), i);
        const float a = static_cast<float>(i) * 2 * PI / 64;
        const float length = chance(6, 24) * (0.5f + 0.5f * grown);
        on.Streak(at + V3{ cosf(a) * r, sinf(a) * r / UP, 1 }, { cosf(a), sinf(a) / UP, 0 }, length, 2.1f, i % 3 ? 0xe4e8ff : 0x8890ff, fade);
    }
    on.Wave(on.R * (0.5f + 2.1f * grown), 0x6070ff, 0.45f * fade);
    // What was laid on the stack comes off in pieces of every color.
    static const u32 colors[] = { 0xffd060, 0xff6040, 0x60ff80, 0x60b0ff, 0xd080ff };
    for (i32 i = 0; i < 30; ++i) {
        TChance chance(on.seed + 5, i);
        const float age = part(on.t, chance(0.1f, 0.4f), chance(0.9f, 1.3f));
        const float a = chance(0, 2 * PI) + age * 1.5f;
        on.Dot(around(a, on.R * (0.8f + 1.3f * age), on.H * chance(0.1f, 0.9f) + 46 * age), chance(3, 6.5f), colors[i % 5], sinf(age * PI));
    }
}

void removeObstacle(const TStage& on)
{
    const float shown = life(on.t, 0, 0.12f, 0.80f, 1.0f);
    const float close = ease(part(on.t, 0.72f, 1.0f));
    const float r = on.R * 1.55f * spring(on.t * 2.4f) * (1 - 0.9f * close);
    on.Pool(0x6080ff, shown, 1.1f);
    const TDye dye = [&](V3 p, V3 facing) {
        const float wave = 0.5f + 0.5f * sinf(p.x * 6 + on.t * 14) * cosf(p.y * 7 - on.t * 11);
        return TInk{ blendRgb(0x1c28c0, 0x88a8ff, wave), static_cast<float>(p.y < -0.05f ? 0 : 0.16f + 0.5f * powf(1 - facing.x, 1.7f)) };
    };
    TLook look;
    look.alpha = shown;
    look.parted = true;
    look.dye = &dye;
    on.Solid(ballForm(), TPose().Size3(r, r * 0.95f, r).To({ 0, 0, 0 }), look);
    const V3 top = { 0, r * 0.95f, 0 };
    for (i32 i = 0; i < 9; ++i) {
        const float a = static_cast<float>(i) * 2 * PI / 9 + on.t * 0.9f;
        const u32 shape = static_cast<u32>(on.t * 20) * 17 + static_cast<u32>(i);
        const auto way = [&](float s) {
            TChance chance(on.seed + shape, static_cast<i32>(s * 9 + 0.5f));
            const float b = s * PI / 2;
            return around(a + chance(-0.16f, 0.16f) * sinf(s * PI), r * sinf(b), top.y * cosf(b));
        };
        on.Band(way, 9, 6, 0x6078ff, [&](float) { return 0.6f * shown; });
        on.Band(way, 9, 1.9f, 0xe8ecff, [&](float) { return shown; });
        on.Star(around(a, r, 1), 17 + 6 * sinf(on.t * 30 + a * 3), 0xb0c0ff, shown);
    }
    on.Star({ 0, r * 0.4f, r + 2 }, 80 * life(on.t, 0.88f, 0.98f, 0.98f, 1.2f), 0xa0b0ff, 1);
    on.Wave(on.R * 2.2f * easeOut(part(on.t, 0.92f, 1.4f)), 0x90a8ff, 1 - part(on.t, 0.92f, 1.4f));
}

// ---------------------------------------------------------------- creatures

void drained(const TStage& on)   // a wraith's or a leprechaun's share of the spell points
{
    const float shown = life(on.t, 0, 0.12f, 0.82f, 1.12f);
    static const u32 colors[] = { 0xffd040, 0x90ff40, 0x40ff98, 0x50e0ff };
    on.Pool(0x80ffb0, 0.6f * shown);
    for (i32 k = 0; k < 2; ++k)
        for (i32 i = 0; i < 26; ++i) {
            const float s = whole(static_cast<float>(i) / 26 + on.t * 0.55f);
            const float angle = s * 9 + static_cast<float>(k) * PI + on.t * 2;
            const u32 rgb = colors[std::min<i32>(3, static_cast<i32>((1 - s) * 4))];
            on.Star(around(angle, on.R * (0.75f + 0.5f * s), on.H * 1.15f * s), 13 * (0.6f + 0.4f * sinf(on.t * 25 + static_cast<float>(i))), rgb,
                    shown * sinf(s * PI));
        }
}

void channel(const TStage& on, bool in)
{
    const float shown = life(on.t, 0, 0.10f, 0.85f, 1.1f);
    const u32 rgb = in ? 0xff8050 : 0x7090ff;
    const float way = in ? 1 - ease(on.t * 0.95f) : easeOut(on.t);
    on.Pool(rgb, 0.8f * shown);
    const V3 root = { 0, on.H * 0.25f, on.R };
    for (i32 i = 0; i < 46; ++i) {
        TChance chance(on.seed, i);
        const float s = chance() * way;
        const float angle = chance(0, 2 * PI) + s * 6 + on.t * 4;
        const V3 p = root + V3{ cosf(angle) * on.R * 1.1f * s, on.H * 1.05f * s, sinf(angle) * on.R * 0.9f * s };
        on.Star(p, chance(9, 17) * (0.7f + 0.3f * sinf(on.t * 28 + chance(0, 6))), rgb, shown);
    }
    on.Star(root, 34 * shown * (in ? 0.5f + 0.5f * on.t : 1.0f), rgb, shown, on.t * 2);
}

void poison(const TStage& on)
{
    const float shown = life(on.t, 0, 0.14f, 0.82f, 1.06f);
    const float size = std::min<float>(31.0f, on.H * 0.38f);
    const V3 at = { 0, size + 2, on.R };
    on.Pool(0x50ff60, 0.75f * shown);
    smoke(on, 22, { 0, size * 1.6f, on.R }, on.R * 0.65f, on.H * 0.9f, 28, 0x28b444, 0.9f, on.t);
    smoke(on, 12, { 0, 0, -1 }, on.R * 1.2f, on.H * 0.7f, 26, 0x145c24, 0.6f, on.t);
    TPose head = TPose().Size(size * 0.86f * (0.7f + 0.3f * on.t)).Y(0.25f * sinf(on.t * 5)).X(-0.1f);
    head.To({ 0, size * 1.7f + on.H * 0.42f * easeOut(on.t * 1.4f), on.R });
    lookOfSkull(on, head, 0.75f * shown, 0.3f + 0.3f * sinf(on.t * 9), 0xc0ff60, 0.8f, 0x60f078);
    TLook look;
    look.alpha = 0.80f * shown;
    look.glow = 0x40ff60;
    look.glowing = 0.10f + 0.06f * sinf(on.t * 20);
    on.Solid(flask(), pop(on.t * 2.4f, size).Y(on.t).X(0.1f).To(at), look);
    for (i32 i = 0; i < 12; ++i) {
        TChance chance(on.seed, i);
        const float age = whole(on.t * chance(1.4f, 2.4f) + chance());
        on.Dot(at + V3{ chance(-0.6f, 0.6f) * size * (1 - 0.6f * age), size * lerp(-0.8f, 0.4f, age), 3 }, chance(2, 4.4f), 0xc0ffb0, shown);
    }
}

void bind(const TStage& on, bool whole_)
{
    const float shown = 1 - ease(part(on.t, 0.86f, 1.12f));
    const float grown = easeOut(part(on.t, 0, 0.62f));
    const u32 bark = whole_ ? 0xc8b088 : 0x9a6c3c;
    on.Pool(whole_ ? 0xd8c890 : 0x90b050, 0.4f * shown * grown);
    for (i32 i = 0; i < 14; ++i) {   // the earth breaks open
        TChance chance(on.seed + 3, i);
        TLook look;
        look.alpha = shown * std::min<float>(1.0f, on.t * 8);
        on.Solid(rock(i), TPose().Size(chance(3, 6.5f) * std::min<float>(1.0f, on.t * 6)).X(chance(0, 6)).To(around(chance(0, 6.28f), on.R * chance(0.95f, 1.35f), 1)), look);
    }
    if (whole_) {
        // Vines close around all of the stack, narrower toward the top.
        for (i32 k = 0; k < 4; ++k) {
            const float turns = 2.6f + 0.35f * static_cast<float>(k);
            const float sign = k % 2 ? -1.0f : 1.0f;
            const auto way = [&](float s) {
                const float a = static_cast<float>(k) * PI / 2 + sign * s * turns * 2 * PI * 0.62f * 1.6f;
                return around(a, on.R * lerp(1.35f, 0.55f, s) * (1 + 0.05f * sinf(s * 40)), on.H * 1.12f * s);
            };
            on.Cord(way, 60, 4.8f, k % 2 ? bark : 0xa88c60, [&](float s) { return s < grown ? shown : 0; }, [&](float s) { return 1.15f - 0.75f * s; }, 0.45f);
        }
        return;
    }
    static const u32 barks[] = { 0xb87c4c, 0x8c5830, 0xa46a44, 0x6c4224 };
    const auto grows = [&](float s) { return s < grown ? shown : 0; };
    for (i32 k = 0; k < 5; ++k) {   // thick ones lie around the feet
        TChance chance(on.seed + 40, k);
        const float start = chance(0, 6.28f);
        const float sign = k % 2 ? -1.0f : 1.0f;
        const float far = on.R * chance(0.85f, 1.25f);
        const float up = chance(2, 13);
        on.Cord([&](float s) {
            const float a = start + sign * s * 5.4f;
            return around(a, far * (1 + 0.12f * sinf(a * 5 + static_cast<float>(k))), up + 6 * sinf(a * 4 + static_cast<float>(k) * 2));
        }, 44, 5.4f, barks[k % 4], grows, [](float s) { return 1.15f - 0.6f * s; }, 0.35f);
    }
    for (i32 k = 0; k < 18; ++k) {   // the others rise, and curl up at their ends
        TChance chance(on.seed, k);
        const float a = static_cast<float>(k) * 2.399f;
        const float tall = on.H * chance(0.10f, 0.50f);
        const float curl = chance(4, 11.5f);
        const float thick = chance(2.4f, 5.2f);
        const float sign = k % 2 ? -1.0f : 1.0f;
        const V3 foot = around(a, on.R * chance(0.6f, 1.45f), 0);
        const V3 lean = { foot.x * chance(-0.6f, 0.3f), 0, -foot.z * 0.22f };
        on.Cord([&](float s) {
            const float rise = std::min<float>(1.0f, s / 0.45f);
            const float turn = part(s, 0.45f, 1) * 5.2f;
            const float r = curl * (1 - 0.5f * part(s, 0.45f, 1));
            return foot + lean * rise + V3{ sign * (curl - cosf(turn) * r) + 3 * sinf(rise * 5 + a), tall * rise + sinf(turn) * r, 0 };
        }, 28, thick, barks[k % 4], grows, [](float s) { return 1.25f - 0.75f * s; }, 0.35f);
    }
}

void age(const TStage& on)
{
    const float shown = life(on.t, 0, 0.12f, 0.86f, 1.08f);
    const float size = std::min<float>(34.0f, on.H * 0.41f);
    const V3 at = { 0, bodyMiddle(on) + 4, on.R };
    const float turn = 2 * PI * (ease(on.t * 0.5f) * 2);
    on.Pool(0xffc070, 0.6f * shown);
    smoke(on, 16, { 0, 0, -1 }, on.R * 1.3f, on.H * 0.9f, 28, 0x8c8478, 0.6f, on.t);
    TLook look;
    look.alpha = shown;
    const auto posed = [&]() { return TPose().Size(size).Y(on.t * 2.5f).Z(turn).X(0.08f).To(at); };
    // The sand glows inside the glass.
    const TPose pose = posed();
    for (i32 i = 0; i < 2; ++i) {
        const V3 p = pose.Place({ 0, i ? 0.52f : -0.55f, 0 });
        const float full = i ? 1 - on.t : on.t;
        on.Blot(p, size * 0.60f, size * 0.60f, 0xf4ece0, 0.8f * shown);
        on.Blot(p - V3{ 0, size * 0.10f, 0 }, size * 0.38f, size * 0.38f, 0xf0a850, shown * (0.25f + 0.75f * full));
        on.Dot(p, size * 0.46f, 0xffd070, 0.25f * shown);
    }
    on.Solid(hourglass(), posed(), look);
    look.alpha = 0.42f * shown;
    on.Solid(glassBulbs(), posed(), look);
    for (i32 i = 0; i < 26; ++i) {   // years run out
        TChance chance(on.seed, i);
        const float own = whole(on.t * chance(0.9f, 1.4f) + chance());
        const float a = chance(0, 2 * PI) + own * 5;
        on.Dot(around(a, on.R * (0.6f + 0.9f * own), lerp(on.H, 0, own)), chance(2, 4), 0xffd890, shown * sinf(own * PI));
    }
}

// Hot clots drop on the stack out of the air until they bury it. Then they fall
// into themselves, and what is left bursts.
void implosion(const TStage& on)
{
    const float BURST = 0.80f;
    const float in = ease(part(on.t, 0.60f, BURST));
    const V3 middle = { 0, bodyMiddle(on), 2 };
    on.Pool(0xff4020, 0.8f * life(on.t, 0, 0.3f, BURST, 1.2f));
    if (on.t < BURST + 0.03f) {
        struct TClot { V3 at; float size; float alpha; i32 kind; };
        static std::vector<TClot> clots;
        clots.clear();
        const i32 COUNT = 66;
        for (i32 i = 0; i < COUNT; ++i) {
            TChance chance(on.seed, i);
            // The lowest come first, and the others pile up on them.
            const float level = (static_cast<float>(i) + chance()) / static_cast<float>(COUNT);
            const float start = level * 0.34f;
            const float age = part(on.t, start, start + 0.26f);
            if (on.t < start)
                continue;
            const float a = static_cast<float>(i) * 2.399f;
            const float far = on.R * 1.38f * sqrtf(chance(0.08f, 1)) * (1.05f - 0.35f * level);
            V3 at = around(a, far * lerp(0.75f, 1, age), lerp(on.H * 1.05f + chance(35, 60), on.H * (0.06f + 0.90f * level), age * age));
            at = at + V3{ 1.5f * sinf(on.t * 14 + a), 1.5f * cosf(on.t * 12 + a), 0 };
            at = at + (middle - at) * (0.86f * in);
            const float size = (i % 4 == 0 ? chance(14, 19) : chance(6, 13)) * std::min<float>(1.0f, 0.4f + 5 * (on.t - start)) * (1 - 0.45f * in);
            clots.push_back({ at, size, std::min<float>(1.0f, (on.t - start) * 16), i });
        }
        std::sort(clots.begin(), clots.end(), [](const TClot& a, const TClot& b) { return a.at.z < b.at.z; });
        TLook look;
        look.tint = blendRgb(0xb49c9c, WHITE, in);
        look.glow = 0xff3808;
        for (const TClot& clot_ : clots) {
            look.alpha = clot_.alpha;
            look.glowing = 0.02f + 0.06f * sinf(on.t * 16 + static_cast<float>(clot_.kind)) * (1 - in) + 0.42f * in * in;
            on.Solid(clot(), TPose().Size3(1, 1.12f, 1).Size(clot_.size).Y(static_cast<float>(clot_.kind)).Z(on.t * 2).To(clot_.at), look);
        }
        on.Dot(middle, 26 + 40 * in, 0xff6030, 0.8f * in * in);
        return;
    }
    const float out = part(on.t, BURST + 0.03f, 1.35f);
    on.Dot(middle, 95, 0xff4018, (1 - out) * (1 - out));
    on.Dot(middle, 42, 0xffe0c0, clamp01(1 - out * 5));
    on.Wave(on.R * (0.8f + 2.2f * easeOut(out)), 0xff7048, 0.7f * (1 - out) * (1 - out));
    TLook look;
    look.glow = 0xff3808;
    look.glowing = 0.25f * (1 - out);
    look.alpha = clamp01(2 - out * 2.4f);
    for (i32 i = 0; i < 26; ++i) {
        TChance chance(on.seed + 9, i);
        const V3 v = around(static_cast<float>(i) * 2.399f, chance(60, 150), chance(20, 150));
        const V3 at = middle + v * out - V3{ 0, 190 * out * out, 0 };
        if (at.y > 0)
            on.Solid(clot(), TPose().Size(chance(2.5f, 5.5f) * (1 - 0.6f * out)).To(at), look);
    }
    smoke(on, 14, { 0, on.H * 0.25f, 0 }, on.R, on.H * 0.6f, 24, 0x3a100c, 0.5f, out);
    sparks(on, 24, middle, 150, out, 0xff8050, 1.6f);
}

void deathCloud(const TStage& on)
{
    const float shown = life(on.t, 0, 0.16f, 0.76f, 1.12f);
    on.Pool(0x50d878, 0.6f * shown, 1.3f);
    for (i32 i = 0; i < 40; ++i) {
        TChance chance(on.seed, i);
        const float a = static_cast<float>(i) * 2.399f + on.t * chance(-1, 1.6f);
        const float r = 62 * sqrtf(chance()) * easeOut(on.t * 2.4f + 0.2f);
        const float y = chance(-4, 80) + 12 * on.t;
        on.Puff(around(a, r, y), chance(24, 40), chance(0, 6) + on.t, i % 4 == 0 ? 0x68c880 : i % 4 == 1 ? 0x0c1c12 : 0x2c5c3c, 0.62f * shown);
    }
    TLook look;
    look.alpha = 0.62f * shown;
    look.tint = 0x8cd8a0;
    TPose head = TPose().Size(27 * (0.8f + 0.3f * on.t)).Y(0.3f * sinf(on.t * 4)).X(-0.12f).To({ 0, 52 + 14 * on.t, 40 });
    lookOfSkull(on, head, 0.72f * shown, 0.35f + 0.35f * sinf(on.t * 8), 0xa0ff80, 0.9f, 0x90d8a0);
    for (i32 i = 0; i < 12; ++i) {
        TChance chance(on.seed + 5, i);
        const float a = static_cast<float>(i) * 2.399f;
        on.Puff(around(a, 22 + 34 * chance(), 6 + 24 * chance()) + V3{ 0, 0, 46 }, chance(18, 28), chance(0, 6) - on.t, 0x30684a, 0.55f * shown);
    }
}

void deathStare(const TStage& on)
{
    const float shown = life(on.t, 0, 0.22f, 0.80f, 1.08f);
    const float size = std::min<float>(46.0f, on.H * 0.52f);
    const float up = easeOut(on.t * 2);
    on.Pool(0x70ff90, 0.35f * shown);
    smoke(on, 20, { 0, 0, -1 }, on.R * 1.4f, on.H * 0.7f, 30, 0x0a0a0c, 0.85f, on.t);
    const V3 at = { 0, on.H * lerp(-0.25f, 0.12f, up), on.R * 0.9f };
    const float sway = 0.22f * sinf(on.t * 5);
    TLook look;
    look.alpha = 0.95f * shown;
    on.Solid(cloak(), TPose().Size(size).Y(sway).To(at), look);
    TPose head = TPose().Size(size * 0.27f).X(-0.12f).Y(sway).To(at + V3{ 0, size * 1.66f, size * 0.12f });
    lookOfSkull(on, head, shown, 0.2f, 0x70ff60, 0.65f + 0.35f * sinf(on.t * 16));
    smoke(on, 14, { 0, -4, on.R * 1.2f }, on.R, on.H * 0.35f, 24, 0x101014, 0.8f, on.t);
    // The look itself.
    const float stare = life(on.t, 0.45f, 0.58f, 0.62f, 0.85f);
    for (i32 i = -1; i <= 1; i += 2)
        on.Star(at + V3{ static_cast<float>(i) * size * 0.075f, size * 1.64f, size * 0.5f }, 30 * stare, 0x80ff70, stare);
}

void poof(const TStage& on)
{
    on.Pool(0xffc090, 0.9f * (1 - part(on.t, 0, 0.8f)));
    for (i32 pass = 0; pass < 2; ++pass)
        for (i32 i = 0; i < 26; ++i) {
            TChance chance(on.seed, i);
            const float age = part(on.t, chance(0, 0.3f), chance(0.7f, 1.15f));
            const V3 p = around(chance(0, 6.28f), on.R * chance(0, 0.7f) * easeOut(age * 2), on.H * 1.05f * easeOut(age) * chance(0.2f, 1));
            on.Puff(p, chance(16, 30) * (0.5f + 0.7f * age), chance(0, 6) + age, blendRgb(0xffd8a8, 0x9a7480, age * 1.2f),
                    (pass ? 0.35f * (1 - age) : 0.8f) * sinf(powf(age, 0.5f) * PI), true, pass != 0);
        }
    sparks(on, 14, { 0, on.H * 0.3f, 0 }, 90, on.t * 1.1f, 0xffc880, 1.6f);
}

// ---------------------------------------------------------------- rays, dust and offerings

void disruption(const TStage& on)
{
    const V3 at = { 0, bodyMiddle(on) + 4, on.R * 0.8f };
    const float flash = 1 - part(on.t, 0, 0.25f);
    on.Pool(0xff7088, 1 - part(on.t, 0.3f, 1.0f));
    smoke(on, 14, at - V3{ 0, 8, 0 }, 26, 22, 22, 0x584880, 0.8f, on.t * 1.1f);
    // The armor cracks where the ray came in; four waves of it run off.
    const float out = easeOut(on.t * 1.1f);
    const float fade = 1 - ease(part(on.t, 0.55f, 1.05f));
    for (i32 k = 0; k < 4; ++k) {
        const float a = PI / 4 + static_cast<float>(k) * PI / 2 + 0.15f;
        const V3 way = { cosf(a), sinf(a) * 0.8f, 0 };
        const V3 across = { -way.y, way.x, 0 };
        const float far = 12 + 62 * out;
        const auto wave = [&](float s) {
            const float d = far - 40 * s * std::min<float>(1, out * 2);
            return at + way * std::max<float>(2.0f, d) + across * (6.5f * sinf(s * 13 + on.t * 30));
        };
        on.Band(wave, 26, 8, 0xff3850, [&](float s) { return 0.8f * fade * sinf(s * PI); });
        on.Band(wave, 26, 2.8f, 0xffd8d0, [&](float s) { return fade * sinf(s * PI); });
    }
    for (u32 i = 0; i < 7; ++i) {
        TChance chance(on.seed + 4, static_cast<i32>(i));
        const float a = chance(0, 2 * PI);
        const float length = on.H * chance(0.25f, 0.5f) * easeOut(on.t * 3);
        arc(on, at, at + V3{ cosf(a) * length, sinf(a) * length, 0 }, 6, 0xff5068, 1.3f, 0.85f * fade * (1 - part(on.t, 0.35f, 0.8f)), i);
    }
    // Splinters of the armor.
    for (i32 i = 0; i < 12; ++i) {
        TChance chance(on.seed + 6, i);
        const float a = chance(0, 2 * PI);
        const float fast = chance(40, 110);
        TLook look;
        look.alpha = fade;
        look.tint = 0xb8c0d8;
        const V3 p = at + V3{ cosf(a) * fast * on.t, (sinf(a) + 0.6f) * fast * on.t - 120 * on.t * on.t, chance(0, 10) };
        on.Solid(plate(), TPose().Size(chance(3, 6)).X(on.t * chance(5, 14)).Y(on.t * chance(-9, 9)).To(p), look);
    }
    on.Star(at, 62 * flash, 0xffa0b0, flash, 0.4f);
}

void dust(const TStage& on)   // where a bolt has struck
{
    const V3 at = { 0, bodyMiddle(on), 0 };
    const float out = easeOut(on.t * 1.3f);
    const float fade = 1 - ease(part(on.t, 0.45f, 1.05f));
    on.Pool(0xa8a0ff, fade);
    for (i32 i = 0; i < 90; ++i) {
        TChance chance(on.seed, i);
        const float lat = chance(-1, 1);
        const float a = chance(0, 2 * PI);
        const float r = chance(16, 58) * out;
        const float ring = sqrtf(1 - lat * lat);
        const V3 p = at + V3{ cosf(a) * ring * r, lat * r - 34 * on.t * on.t, sinf(a) * ring * r };
        on.Dot(p, chance(2.4f, 5.0f), i % 3 ? 0xf0ecff : 0xa088ff, fade * (0.6f + 0.4f * sinf(on.t * 40 + a * 5)));
    }
    for (u32 i = 0; i < 6; ++i) {
        TChance chance(on.seed + 2, static_cast<i32>(i) + static_cast<i32>(on.t * 16) * 7);
        const V3 from = around(chance(0, 6.28f), on.R * 0.9f, on.H * chance(0.1f, 1));
        const V3 to = around(chance(0, 6.28f), on.R * 1.1f, on.H * chance(0, 1));
        arc(on, from, to, 7, 0x8070ff, 1.8f, fade, i);
    }
}

void offering(const TStage& on)   // the stack that is given away
{
    const float shown = life(on.t, 0, 0.10f, 0.70f, 1.0f);
    const V3 at = { 0, bodyMiddle(on), 0 };
    const float r = on.H * lerp(0.75f, 0.42f, ease(on.t * 1.8f)) * (1 + 1.1f * easeOut(part(on.t, 0.66f, 1.05f)));
    on.Pool(0xffa040, 1.1f * shown, 1.2f);
    tongues(on, 26, on.R * 1.1f, on.H * 0.9f, 0.8f * shown);
    on.Halo(at + V3{ 0, 0, on.R }, r, 0xff8020, shown);
    on.Halo(at + V3{ 0, 0, on.R }, r * 0.96f, 0xfff0c0, 0.9f * shown);
    for (i32 i = 0; i < 6; ++i) {
        const float a = static_cast<float>(i) * PI / 3 + on.t * 3.4f;
        const float length = on.H * lerp(0.16f, 0.36f, on.t);
        on.Streak(at + V3{ cosf(a) * (r + length * 0.4f), sinf(a) * (r + length * 0.4f) / UP, on.R }, { cosf(a), sinf(a) / UP, 0 }, length, 7, 0xff9030, shown);
        on.Streak(at + V3{ cosf(a) * (r + length * 0.4f), sinf(a) * (r + length * 0.4f) / UP, on.R }, { cosf(a), sinf(a) / UP, 0 }, length * 0.9f, 3, 0xfff4d0, shown);
    }
    // Its life goes up as a light.
    const float up = part(on.t, 0.50f, 1.35f);
    const V3 soul = { 6 * sinf(up * 9), lerp(on.H * 0.5f, on.H * 2.2f, ease(up)), 6 };
    on.Star(soul, 34 * sinf(up * PI), 0xffe8a0, sinf(up * PI), on.t);
    on.Band([&](float s) { return soul - V3{ 6 * sinf(s * 5), 60 * s * sinf(up * PI), 0 }; }, 10, 8, 0xffd080, [&](float s) { return (1 - s) * sinf(up * PI); });
}

void bloodLust(const TStage& on)
{
    const float shown = life(on.t, 0, 0.2f, 0.75f, 1.1f);
    const float beat = std::max<float>(powf(std::max<float>(0, sinf(on.t * 2 * PI * 2)), 4), 0.7f * powf(std::max<float>(0, sinf(on.t * 2 * PI * 2 - 0.9f)), 4));
    on.Pool(0xff2818, shown * (0.6f + 0.6f * beat));
    on.Dot({ 0, bodyMiddle(on), 3 }, on.R * 1.2f, on.H * 0.65f, 0xe01008, shown * (0.22f + 0.35f * beat));
    for (i32 i = 0; i < 26; ++i) {
        TChance chance(on.seed, i);
        const float age = whole(on.t * chance(1.1f, 1.8f) + chance());
        const float a = chance(0, 2 * PI);
        const V3 p = around(a, on.R * (1.15f - 0.25f * age), on.H * 1.15f * age);
        on.Puff(p, 13 * (1.2f - 0.5f * age), chance(-0.4f, 0.4f), age < 0.5f ? 0xff3018 : 0x901008, 0.75f * shown * sinf(age * PI), true, i % 2 == 0, 2.0f);
        if (i < 14)
            on.Streak(around(a + 1, on.R * 1.1f, on.H * 1.2f * age), { 0, 1, 0 }, 15, 1.7f, 0xff7058, shown * sinf(age * PI));
    }
    for (i32 i = 0; i < 2; ++i) {
        const float ring = whole(on.t * 2 + 0.72f - 0.14f * static_cast<float>(i));
        on.Wave(on.R * (0.6f + 1.2f * ring), 0xff3020, shown * (1 - ring));
    }
}

void teleport(const TStage& on, bool in)
{
    const float t = in ? 1 - on.t : on.t;
    const float shown = life(on.t, 0, 0.15f, 0.70f, 1.1f);
    const float thin = 1 - 0.75f * ease(t);
    on.Pool(0x9080ff, shown);
    on.Beam(0, -1, on.R * 1.2f * thin, 0x8070ff, 0.6f * shown);
    on.Beam(0, 1, on.R * 0.55f * thin, 0xd8d0ff, 0.5f * shown);
    for (i32 i = 0; i < 6; ++i) {
        const float s = whole(static_cast<float>(i) / 6 + (in ? -1.0f : 1.0f) * on.t * 1.4f);
        on.Wave(on.R * 1.2f * thin * (0.8f + 0.2f * s), i % 2 ? 0xc0a8ff : 0x7090ff, 0.95f * shown * sinf(s * PI), on.H * 1.25f * s);
    }
    for (i32 i = 0; i < 34; ++i) {
        TChance chance(on.seed, i);
        const float age = whole(on.t * chance(1.2f, 2.2f) + chance());
        const float s = in ? 1 - age : age;
        on.Streak(around(chance(0, 6.28f) + s * 4, on.R * 1.25f * thin, on.H * 1.6f * s), { 0, 1, 0 }, 13, 2, 0xd0c8ff, shown * sinf(age * PI));
    }
    const float flash = in ? 1 - part(on.t, 0, 0.4f) : life(on.t, 0.55f, 0.72f, 0.75f, 1.05f);
    on.Star({ 0, bodyMiddle(on), 12 }, 70 * flash, 0xb0a0ff, flash);
}

void clone(const TStage& on)
{
    const float shown = life(on.t, 0, 0.15f, 0.75f, 1.12f);
    on.Pool(0x90d0ff, 0.8f * shown);
    // A sheet of glass goes through the stack from side to side, twice.
    for (i32 k = 0; k < 2; ++k) {
        const float way = part(on.t, 0.05f + 0.22f * static_cast<float>(k), 0.70f + 0.22f * static_cast<float>(k));
        const float x = lerp(-1.5f, 1.5f, ease(way)) * on.R * (k ? -1.0f : 1.0f);
        const float a = sinf(way * PI);
        const V3 low = { x, -4, 6 };
        const V3 high = { x, on.H * 1.12f, 6 };
        on.Band([&](float s) { return low + (high - low) * s; }, 8, 21, 0x60a8ff, [&](float s) { return 0.55f * a * sinf(s * PI * 0.9f + 0.15f); });
        on.Band([&](float s) { return low + (high - low) * s; }, 8, 3.2f, WHITE, [&](float s) { return a * sinf(s * PI); });
        for (i32 i = 0; i < 12; ++i) {
            TChance chance(on.seed + static_cast<u32>(k) * 9, i);
            on.Star({ x + chance(-15, 15), on.H * chance(0, 1.05f), 10 }, chance(6, 15) * a, 0xb8e0ff, a * (0.6f + 0.4f * sinf(on.t * 40 + chance(0, 6))));
        }
    }
    on.Wave(on.R * (0.7f + 1.2f * easeOut(on.t)), 0x90d0ff, shown);
}

void summon(const TStage& on, i32 kind)
{
    static const u32 lights[] = { 0xff8028, 0xd0a060, 0x50a8ff, 0xd8e8ff };
    const float shown = life(on.t, 0, 0.12f, 0.72f, 1.12f);
    const float in = ease(on.t);
    on.Pool(lights[kind], 1.1f * shown, 1.2f);
    // The element gathers from all around and stands up.
    const i32 COUNT = 40;
    for (i32 i = 0; i < COUNT; ++i) {
        TChance chance(on.seed, i);
        const float k = static_cast<float>(i) / COUNT;
        const float angle = static_cast<float>(i) * 2.399f + on.t * 9;
        const float r = on.R * lerp(2.6f * chance(0.8f, 1.2f), 0.75f + 0.35f * sinf(k * PI), in);
        const V3 p = around(angle, r, on.H * 1.05f * k * in + 4);
        if (kind == 0) {
            on.Puff(p, 19, angle, flame(0.15f + 0.4f * chance()), 0.8f * shown, true, i % 2 == 0, 1.5f);
        } else if (kind == 1) {
            TLook look;
            look.alpha = shown;
            on.Solid(rock(i), TPose().Size(chance(5, 11)).X(angle).Y(on.t * 5).To(p), look);
        } else if (kind == 2) {
            const float size = chance(7, 13);
            on.Blot(p, size, size, 0x2c60c8, 0.8f * shown);
            on.Blot(p + V3{ 0, 1, 0 }, size * 0.7f, size * 0.7f, 0x78b4f4, 0.8f * shown);
            on.Dot(p + V3{ -size * 0.25f, size * 0.3f, 0 }, size * 0.35f, WHITE, shown);
        } else {
            on.Band([&](float s) { return around(angle - 1.6f * s, r, p.y - 6 * s); }, 10, chance(3, 7), 0xe0ecf8,
                    [&](float s) { return shown * (1 - s) * 0.8f; });
        }
    }
    if (kind == 3)
        for (u32 i = 0; i < 4; ++i)
            arc(on, around(on.t * 9 + static_cast<float>(i) * 1.6f, on.R, on.H * 0.9f), around(on.t * 9 + static_cast<float>(i) * 1.6f + 0.6f, on.R, 4), 9, 0xa8c0ff, 1.4f, 0.8f * shown, i);
    if (kind == 2)
        for (i32 i = 0; i < 3; ++i)
            on.Wave(on.R * 2.2f * whole(on.t * 1.3f + static_cast<float>(i) / 3), 0x78c0ff, 0.7f * shown * (1 - whole(on.t * 1.3f + static_cast<float>(i) / 3)));
    const float burst = part(on.t, 0.70f, 1.25f);
    on.Dot({ 0, bodyMiddle(on), 5 }, on.R * 1.7f, on.H * 0.8f, lights[kind], 0.9f * sinf(burst * PI));
    on.Wave(on.R * (0.6f + 1.8f * easeOut(burst)), lights[kind], sinf(burst * PI));
    sparks(on, 24, { 0, on.H * 0.5f, 0 }, 140, burst, blendRgb(lights[kind], WHITE, 0.3f), 1.9f);
}

// ---------------------------------------------------------------- on the ground

// The panes and flames of a wall lean as its sprite does: one hex for each step up.
void fireWall(const TStage& on, i32 hexes, bool comes)
{
    const float shown = comes ? life(on.t, 0, 0.25f, 0.7f, 1.2f) : life(on.t, 0, 0.08f, 0.35f, 1.0f);
    on.Pool(0xff8028, 1.2f * shown);
    const i32 COUNT = 26 * hexes;
    for (i32 pass = 0; pass < 2; ++pass)
        for (i32 i = 0; i < COUNT; ++i) {
            TChance chance(on.seed, i);
            const float age = whole(on.t * chance(1.6f, 3.0f) + chance());
            const float row = floorf(chance() * static_cast<float>(hexes));
            const float x = chance(-20, 20) + (hexes == 1 ? 0 : hexes == 2 ? 22 * row : row == 1.0f ? 22 : 0);
            const V3 p = { x * (1 - 0.3f * age), 46 * row + (comes ? 96 : 60) * age * shown, 4 };
            on.Puff(p, chance(13, 22) * (1.1f - 0.6f * age), chance(-0.5f, 0.5f), comes ? flame(0.08f + 0.62f * age) : blendRgb(0x90a0ff, 0x282840, age),
                    (pass ? 0.5f : 0.75f) * shown * sinf(powf(age, 0.6f) * PI), true, pass != 0, 1.6f);
        }
    sparks(on, 24, { 0, 10, 4 }, 130, part(on.t, 0.05f, 0.9f), comes ? 0xffc060 : 0xc0c8ff, 1.7f);
}

void forceField(const TStage& on, i32 hexes, bool comes)
{
    const float shown = life(on.t, 0, 0.3f, 0.6f, 1.25f);
    const float open = comes ? easeOut(on.t * 1.8f) : 1 + 0.35f * easeOut(on.t);
    on.Pool(0x6078ff, shown);
    // The panes stand as they do in the wall that is there afterwards.
    struct TPane { float x, y, half, lean; };
    static const TPane one[] = { { 5, 50, 50, 0.32f } };
    static const TPane two[] = { { 10, 44, 40, 0.34f }, { 9, 101, 35, -0.36f } };
    const TPane* const panes = hexes < 3 ? one : two;
    for (i32 k = 0; k < hexes - 1; ++k) {
        const TPane& pane = panes[k];
        const V3 at = { pane.x, pane.y, 4 };
        if (on.Here(1)) {
            on.batch.Use(LIGHT_GLOW, platform::overlayAdds);
            on.batch.Turned(on.X(at), on.Y(at), 22, pane.half * 1.15f * open, pane.lean,
                            lightColor(0x4058e0, 0.75f * shown * on.strength));
            on.batch.Use(LIGHT_RING, platform::overlayAdds);
            for (i32 i = 0; i < 3; ++i) {   // circles in it, as in water
                const float own = whole(on.t * 1.3f + static_cast<float>(i) / 3);
                on.batch.Turned(on.X(at), on.Y(at), 17 * own * open, pane.half * 1.1f * own * open, pane.lean,
                                lightColor(0x8898ff, shown * (1 - own) * on.strength));
            }
        }
        for (i32 i = 0; i < 9; ++i) {
            TChance chance(on.seed + static_cast<u32>(k), i);
            const float a = chance(0, 2 * PI);
            const float up = sinf(a) * pane.half * open;
            on.Star(at + V3{ cosf(a) * 12 + up * pane.lean, up, 2 }, chance(7, 15) * (0.7f + 0.3f * sinf(on.t * 30 + a)),
                    0xb0c0ff, shown);
        }
    }
    if (!comes)
        sparks(on, 34, { 10, 50, 4 }, 130, on.t * 0.9f, 0xb0b8ff, 2);
}

// The ground turns to sand that runs into a hole in its middle.
void quicksand(const TStage& on, bool comes)
{
    const float shown = life(on.t, 0, 0.16f, 0.72f, 1.2f);
    const float wide = 31 * (comes ? easeOut(on.t * 2.6f + 0.25f) : 1 - 0.45f * ease(on.t));
    on.Pool(0xf0c888, 0.5f * shown, 0.7f);
    for (i32 i = 0; i < 34; ++i) {   // the patch
        TChance chance(on.seed + 8, i);
        const float r = wide * sqrtf((static_cast<float>(i) + 0.5f) / 34);
        const V3 p = around(static_cast<float>(i) * 2.399f, r, 0);
        const V3 flat = { p.x, 0, 1 };
        on.Blot(flat + V3{ 0, -p.z * DOWN / UP * 1.25f, 0 }, chance(11, 15), chance(6.5f, 9), blendRgb(0xe4b874, 0xb8864c, chance()), 0.85f * shown);
    }
    const V3 hole = { 0, 0, 1 };
    for (i32 i = 0; i < 60; ++i) {   // it runs inward, round and round
        TChance chance(on.seed, i);
        const float age = whole(on.t * chance(0.8f, 1.5f) + chance());
        const float r = wide * (comes ? 1 - age : age);
        const float a = chance(0, 2 * PI) + age * 5;
        on.Band([&](float s) { return around(a - 0.8f * s, r, 0.5f); }, 5, chance(2.2f, 3.6f), i % 3 == 0 ? 0x684018 : i % 3 == 1 ? 0xffe4b0 : 0xb8803c,
                [&](float s) { return shown * sinf(age * PI) * (1 - s); }, false);
    }
    on.Blot(hole, wide * 0.50f, wide * 0.27f, 0x6a4420, 0.8f * shown);
    on.Blot(hole, wide * 0.30f, wide * 0.15f, 0x2c1808, 0.95f * shown);
    for (i32 i = 0; i < 44; ++i) {   // grains leap at the edge
        TChance chance(on.seed + 21, i);
        const float age = whole(on.t * chance(1.4f, 2.4f) + chance());
        const V3 p = around(chance(0, 2 * PI), wide * chance(0.6f, 1.05f) * (1 - 0.3f * age), chance(10, 34) * 4 * age * (1 - age));
        on.Blot(p, 2.2f, 2.2f, i % 3 ? 0xf0d090 : 0x906030, shown);
    }
    smoke(on, 14, { 0, 4, -1 }, 34, 26, 14, 0xd4b080, 0.45f, on.t);
}

void landMine(const TStage& on, bool comes)
{
    const float in = comes ? on.t : 1 - on.t;
    const float shown = comes ? life(on.t, 0, 0.12f, 0.85f, 1.05f) : life(on.t, 0, 0.05f, 0.45f, 0.9f);
    on.Pool(0xff5030, 0.9f * shown, 0.7f);
    TLook look;
    look.alpha = shown;
    look.glow = 0xff4020;
    look.glowing = 0.45f * clamp01(1 - in * 2.4f);
    // It turns itself into the ground.
    on.Solid(minePlate(), TPose().Size(25).Y(7 * (1 - in) * (1 - in)).To({ 0, 5 + 34 * (1 - easeOut(in * 1.2f)), 2 }), look);
    const float blink = powf(std::max<float>(0, sinf(on.t * 19)), 6);
    on.Star({ 0, 22 + 34 * (1 - easeOut(in * 1.2f)), 6 }, 20 * blink, 0xffb050, shown * blink);
    sparks(on, 14, { 0, 3, 2 }, 60, part(on.t, 0.35f, 1.0f), 0xff9040, 1.4f);
}

}

bool Knows(i32 effect)
{
    switch (effect) {
    case eSpellEffectPrayer: case eSpellEffectAirShield: case eSpellEffectBacklash: case eSpellEffectAnimateDead:
    case eSpellEffectAntiMagic: case eSpellEffectBlind: case eSpellEffectCounterstroke: case eSpellEffectFireShield:
    case eSpellEffectDisruptiveRay_Burst: case eSpellEffectFear: case eSpellEffectFrenzy: case eSpellEffectFortune:
    case eSpellEffectMuckAndMire: case eSpellEffectMirth: case eSpellEffectHypnotize: case eSpellEffectProtectionFromAir:
    case eSpellEffectProtectionFromWater: case eSpellEffectProtectionFromFire: case eSpellEffectPrecision:
    case eSpellEffectProtectionFromEarth: case eSpellEffectShield: case eSpellEffectSlayer: case eSpellEffectSorrow:
    case eSpellEffectTailWind: case eSpellEffectForcefield_2: case eSpellEffectForcefield_3: case eSpellEffectRemoveObstacle:
    case eSpellEffectBerserk: case eSpellEffectBless: case eSpellEffectChainLightning_Dust: case eSpellEffectCure:
    case eSpellEffectCurse: case eSpellEffectDispel: case eSpellEffectForgetfulness: case eSpellEffectFirewall_2:
    case eSpellEffectFirewall_3: case eSpellEffectLandMine: case eSpellEffectMisfortune: case eSpellEffectLightning_Dust:
    case eSpellEffectResurrection: case eSpellEffectSacrifice_Slay: case eSpellEffectSacrifice_Resurrect:
    case eSpellEffectToughSkin: case eSpellEffectQuicksand: case eSpellEffectWeakness: case eSpellEffectDispelQuicksand:
    case eSpellEffectDispelLandMine: case eSpellEffectDispelForcefield_2: case eSpellEffectDispelForcefield_3:
    case eSpellEffectDispelFirewall_2: case eSpellEffectDispelFirewall_3: case eSpellEffectFirewall_1:
    case eSpellEffectDispelFirewall_1: case eSpellEffectPoison: case eSpellEffectBind: case eSpellEffectDisease:
    case eSpellEffectParalyze: case eSpellEffectAge: case eSpellEffectDeathCloud: case eSpellEffectDeathBlow:
    case eSpellEffectDrainLife: case eSpellEffectMagicChannel_Suck: case eSpellEffectMagicChannel_Spew:
    case eSpellEffectMagicDrain: case eSpellEffectMagicResistance: case eSpellEffectRegenerate: case eSpellEffectDeathStare:
    case eSpellEffectAcidBreath: case eSpellEffectPoof: case eSpellEffectDecay:
        return true;
    default:
        return effect >= CHARM_BLOODLUST && effect <= CHARM_SUMMON_AIR;
    }
}

float LengthOf(i32 effect, float ofSprite)
{
    switch (effect) {
    case eSpellEffectForcefield_2: case eSpellEffectForcefield_3: case eSpellEffectFirewall_1: case eSpellEffectFirewall_2:
    case eSpellEffectFirewall_3: case eSpellEffectQuicksand: case eSpellEffectDispelQuicksand:
    case eSpellEffectDispelForcefield_2: case eSpellEffectDispelForcefield_3: case eSpellEffectDispelFirewall_1:
    case eSpellEffectDispelFirewall_2: case eSpellEffectDispelFirewall_3:
        return std::max<float>(800.0f, ofSprite);
    default:
        return ofSprite;
    }
}

void Paint(TLightBatch& batch, float strength, bool behind, const TCharm& charm)
{
    if (charm.t < 0 || charm.t >= END)
        return;
    const TStage on(batch, strength, behind, charm);
    switch (charm.effect) {
    case eSpellEffectPrayer: prayer(on); break;
    case eSpellEffectShield: shield(on, 0); break;
    case eSpellEffectAirShield: shield(on, 1); break;
    case eSpellEffectFireShield: shield(on, 2); break;
    case eSpellEffectBacklash: backlash(on); break;
    case eSpellEffectAnimateDead: orb(on, ORB_BONES); break;
    case eSpellEffectResurrection: orb(on, ORB_LIFE); break;
    case eSpellEffectSacrifice_Resurrect: orb(on, ORB_OFFERING); break;
    case eSpellEffectDrainLife: orb(on, ORB_DRAIN); break;
    case eSpellEffectRegenerate: orb(on, ORB_HEAL); break;
    case eSpellEffectAntiMagic: antiMagic(on); break;
    case eSpellEffectBlind: blind(on); break;
    case eSpellEffectCounterstroke: counterstroke(on); break;
    case eSpellEffectDisruptiveRay_Burst: disruption(on); break;
    case eSpellEffectFear: fear(on); break;
    case eSpellEffectFrenzy: frenzy(on); break;
    case eSpellEffectFortune: luck(on, true); break;
    case eSpellEffectMisfortune: luck(on, false); break;
    case eSpellEffectMuckAndMire: muck(on); break;
    case eSpellEffectMirth: eagle(on, true); break;
    case eSpellEffectSorrow: eagle(on, false); break;
    case eSpellEffectHypnotize: hypnotize(on); break;
    case eSpellEffectProtectionFromAir: protection(on, 0); break;
    case eSpellEffectProtectionFromWater: protection(on, 1); break;
    case eSpellEffectProtectionFromFire: protection(on, 2); break;
    case eSpellEffectProtectionFromEarth: protection(on, 3); break;
    case eSpellEffectPrecision: precision(on); break;
    case eSpellEffectSlayer: slayer(on); break;
    case eSpellEffectTailWind: tailWind(on); break;
    case eSpellEffectRemoveObstacle: removeObstacle(on); break;
    case eSpellEffectBerserk: berserk(on); break;
    case eSpellEffectBless: bless(on); break;
    case eSpellEffectChainLightning_Dust:
    case eSpellEffectLightning_Dust: dust(on); break;
    case eSpellEffectCure: cure(on); break;
    case eSpellEffectCurse: curse(on); break;
    case eSpellEffectDispel: dispel(on); break;
    case eSpellEffectForgetfulness: forgetfulness(on); break;
    case eSpellEffectSacrifice_Slay: offering(on); break;
    case eSpellEffectToughSkin: stoneSkin(on); break;
    case eSpellEffectWeakness: weakness(on, false); break;
    case eSpellEffectAcidBreath: weakness(on, true); break;
    case eSpellEffectPoison: poison(on); break;
    case eSpellEffectBind: bind(on, false); break;
    case eSpellEffectParalyze: bind(on, true); break;
    case eSpellEffectDisease: disease(on); break;
    case eSpellEffectAge: age(on); break;
    case eSpellEffectDeathCloud: deathCloud(on); break;
    case eSpellEffectDeathBlow: deathBlow(on); break;
    case eSpellEffectMagicChannel_Suck: channel(on, true); break;
    case eSpellEffectMagicChannel_Spew: channel(on, false); break;
    case eSpellEffectMagicDrain: drained(on); break;
    case eSpellEffectMagicResistance: resisted(on); break;
    case eSpellEffectDeathStare: deathStare(on); break;
    case eSpellEffectPoof: poof(on); break;
    case eSpellEffectFirewall_1: fireWall(on, 1, true); break;
    case eSpellEffectFirewall_2: fireWall(on, 2, true); break;
    case eSpellEffectFirewall_3: fireWall(on, 3, true); break;
    case eSpellEffectDispelFirewall_1: fireWall(on, 1, false); break;
    case eSpellEffectDispelFirewall_2: fireWall(on, 2, false); break;
    case eSpellEffectDispelFirewall_3: fireWall(on, 3, false); break;
    case eSpellEffectForcefield_2: forceField(on, 2, true); break;
    case eSpellEffectForcefield_3: forceField(on, 3, true); break;
    case eSpellEffectDispelForcefield_2: forceField(on, 2, false); break;
    case eSpellEffectDispelForcefield_3: forceField(on, 3, false); break;
    case eSpellEffectDecay: implosion(on); break;
    case eSpellEffectQuicksand: quicksand(on, true); break;
    case eSpellEffectDispelQuicksand: quicksand(on, false); break;
    case eSpellEffectLandMine: landMine(on, true); break;
    case eSpellEffectDispelLandMine: landMine(on, false); break;
    case CHARM_BLOODLUST: bloodLust(on); break;
    case CHARM_TELEPORT_OUT: teleport(on, false); break;
    case CHARM_TELEPORT_IN: teleport(on, true); break;
    case CHARM_CLONE: clone(on); break;
    case CHARM_SUMMON_FIRE: summon(on, 0); break;
    case CHARM_SUMMON_EARTH: summon(on, 1); break;
    case CHARM_SUMMON_WATER: summon(on, 2); break;
    case CHARM_SUMMON_AIR: summon(on, 3); break;
    default: break;
    }
}

void PaintLasting(TLightBatch& batch, float strength, ELasting kind, float x, float feet, float seconds)
{
    const TCharm place = { 0, seconds, x, feet, 80, 24, 1, 7 + static_cast<u32>(x + feet * 3) };
    const TStage on(batch, strength, false, place);
    const float phase = whole(x * 0.137f + feet * 0.071f) * 6;
    switch (kind) {
    case LASTING_FIRE: {
        const float flicker = 0.85f + 0.10f * sinf(seconds * 11 + phase) + 0.05f * sinf(seconds * 23 + phase);
        batch.Use(LIGHT_POOL, platform::overlayMultiplies);
        batch.Glow(x, feet, 105, 58, scaleRgb(0xff8028, 0.7f * flicker * strength));
        for (i32 i = 0; i < 12; ++i) {
            TChance chance(on.seed, i);
            const float own = whole(seconds * chance(0.9f, 1.5f) + chance());
            on.Puff({ chance(-15, 15), 92 * own, 4 }, chance(12, 19) * (1.1f - 0.6f * own), 0.5f * sinf(own * 5 + phase), flame(0.05f + 0.7f * own),
                    0.5f * sinf(powf(own, 0.6f) * PI), true, true, 1.6f);
        }
        for (i32 i = 0; i < 4; ++i) {
            TChance chance(on.seed + 2, i);
            const float own = whole(seconds * chance(0.4f, 0.7f) + chance());
            on.Dot({ chance(-16, 16) + 7 * sinf(own * 9), 40 + 95 * own, 4 }, 2.6f, 0xffb040, sinf(own * PI));
        }
        break;
    }
    case LASTING_FORCE: {
        const float own = whole(seconds * 0.45f + phase);
        batch.Use(LIGHT_POOL, platform::overlayMultiplies);
        batch.Glow(x, feet, 85, 46, scaleRgb(0x7088ff, 0.45f * strength));
        on.Dot({ 0, 46, 4 }, 20, 60, 0x4458e8, 0.22f + 0.05f * sinf(seconds * 3 + phase));
        // A gleam climbs the pane.
        on.Dot({ -5 + 14 * own, 100 * own, 5 }, 15, 9, 0xc0ccff, 0.6f * sinf(own * PI));
        break;
    }
    case LASTING_SAND:
        for (i32 i = 0; i < 7; ++i) {
            TChance chance(on.seed, i);
            const float own = whole(seconds * chance(0.25f, 0.4f) + chance());
            const float a = chance(0, 6.28f) + own * 3;
            on.Dot(around(a, 20 * (1 - own), 2), 2.4f, 1.6f, 0xffe0a0, 0.6f * sinf(own * PI));
        }
        break;
    case LASTING_MINE: {
        const float blink = powf(std::max<float>(0, sinf(seconds * 2.6f + phase)), 12);
        on.Dot({ 0, 8, 2 }, 20, 11, 0xff3818, 0.5f * blink);
        break;
    }
    }
}

}
