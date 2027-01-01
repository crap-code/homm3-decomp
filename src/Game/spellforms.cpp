#include "spellforms.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
using std::vector;
static const float PI = 3.14159265f;
static float c01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float ss(float a, float b, float v) { v = c01((v - a) / (b - a)); return v * v * (3 - 2 * v); }

u32 blendRgb(u32 a, u32 b, float s)
{
    s = c01(s); u32 r = 0;
    for (i32 k = 0; k < 24; k += 8) { const float p = static_cast<float>((a >> k) & 255), q = static_cast<float>((b >> k) & 255); r |= static_cast<u32>(p + (q - p) * s) << k; }
    return r;
}
u32 scaleRgb(u32 a, float m)
{
    u32 r = 0;
    for (i32 k = 0; k < 24; k += 8) r |= static_cast<u32>(std::min<float>(255.0f, static_cast<float>((a >> k) & 255) * m)) << k;
    return r;
}
static V3 rot(V3 p, i32 axis, float r)
{
    const float c = cosf(r), s = sinf(r);
    if (axis == 0) return { p.x, p.y * c - p.z * s, p.y * s + p.z * c };
    if (axis == 1) return { p.x * c + p.z * s, p.y, -p.x * s + p.z * c };
    return { p.x * c - p.y * s, p.x * s + p.y * c, p.z };
}
TPose& TPose::X(float r) { a = rot(a, 0, r); b = rot(b, 0, r); c = rot(c, 0, r); at = rot(at, 0, r); return *this; }
TPose& TPose::Y(float r) { a = rot(a, 1, r); b = rot(b, 1, r); c = rot(c, 1, r); at = rot(at, 1, r); return *this; }
TPose& TPose::Z(float r) { a = rot(a, 2, r); b = rot(b, 2, r); c = rot(c, 2, r); at = rot(at, 2, r); return *this; }

void TForm::Join()
{
    std::map<std::tuple<i32, i32, i32>, i32> places;
    vector<i32> place(corners.size());
    for (size_t i = 0; i < corners.size(); ++i) {
        const V3 p = corners[i].at;
        const auto key = std::make_tuple(static_cast<i32>(lroundf(p.x * 500)), static_cast<i32>(lroundf(p.y * 500)), static_cast<i32>(lroundf(p.z * 500)));
        place[i] = places.emplace(key, static_cast<i32>(places.size())).first->second;
    }
    std::map<std::pair<i32, i32>, std::pair<i32, i32>> edges;
    for (i32 s = 0; s < static_cast<i32>(sides.size()); ++s)
        for (i32 e = 0; e < 3; ++e) {
            sides[s].next[e] = -1;
            i32 p = place[sides[s].corner[e]], q = place[sides[s].corner[(e + 1) % 3]];
            if (p > q) std::swap(p, q);
            const auto found = edges.find({ p, q });
            if (found == edges.end()) { edges[{ p, q }] = { s, e }; continue; }
            sides[s].next[e] = found->second.first;
            sides[found->second.first].next[found->second.second] = s;
        }
}
void TForm::Add(const TForm& o, const TPose& pose)
{
    const i32 first = static_cast<i32>(corners.size());
    for (TCorner c : o.corners) { c.at = pose.Place(c.at); c.normal = unit(pose.Turn(c.normal)); corners.push_back(c); }
    for (TSide s : o.sides) { for (i32& c : s.corner) c += first; sides.push_back(s); }
}
void TForm::Flat()
{
    vector<TCorner> out;
    for (TSide& s : sides) {
        TCorner c[3] = { corners[s.corner[0]], corners[s.corner[1]], corners[s.corner[2]] };
        V3 n = unit(cross(c[1].at - c[0].at, c[2].at - c[0].at));
        if (dot(n, c[0].normal + c[1].normal + c[2].normal) < 0) n = n * -1;
        for (i32 i = 0; i < 3; ++i) { c[i].normal = n; s.corner[i] = static_cast<i32>(out.size()); out.push_back(c[i]); }
    }
    corners = out;
}
void TForm::Paint(const std::function<u32(V3, V3)>& color) { for (TCorner& c : corners) c.rgb = color(c.at, c.normal); }

TForm sheet(i32 nu, i32 nv, bool closed, const std::function<TSpot(float, float)>& f,
            const std::function<u32(float, float)>& color, float metal)
{
    TForm m; const i32 wide = nu + 1;
    for (i32 j = 0; j <= nv; ++j) for (i32 i = 0; i <= nu; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(nu), v = static_cast<float>(j) / static_cast<float>(nv), h = 0.004f;
        const TSpot s = f(u, v);
        // At a pole, look a little beside it.
        const float w = std::max<float>(h * 2, std::min<float>(1 - h * 2, v));
        const float uu = closed ? u : std::max<float>(h, std::min<float>(1 - h, u));
        V3 n = unit(cross(f(uu + h, w).at - f(uu - h, w).at, f(uu, w + h).at - f(uu, w - h).at));
        if (dot(n, f(uu, w).at - f(uu, w).inside) < 0) n = n * -1;
        m.corners.push_back({ s.at, n, color(u, v), metal });
    }
    for (i32 j = 0; j < nv; ++j) for (i32 i = 0; i < nu; ++i) {
        const i32 a = j * wide + i;
        const V3 p = m.corners[a].at, q = m.corners[a + 1].at, r = m.corners[a + wide].at, s = m.corners[a + wide + 1].at;
        if (dot(p - q, p - q) > 1e-9f) m.sides.push_back({ { a, a + 1, a + wide }, {} });
        if (dot(r - s, r - s) > 1e-9f) m.sides.push_back({ { a + 1, a + wide + 1, a + wide }, {} });
    }
    return m;
}
TForm lathe(const vector<V3>& p, i32 around, u32 rgb, float metal)
{
    const i32 n = static_cast<i32>(p.size()) - 1;
    return sheet(around, n, true, [&](float u, float v) {
        const float at = c01(v) * n; const i32 i = std::min<float>(n - 1, static_cast<i32>(at)); const float k = at - i;
        const float r = p[i].x + (p[i + 1].x - p[i].x) * k, y = p[i].y + (p[i + 1].y - p[i].y) * k;
        const float a = u * 2 * PI;
        const float sign = p[i].z < 0 ? 4.0f : 0.0f;   // the inner side of a bowl
        return TSpot{ { cosf(a) * r, y, sinf(a) * r }, sign > 0 ? V3{ cosf(a) * r * 4, y - 0.4f, sinf(a) * r * 4 } : V3{ 0, y, 0 } };
    }, [&](float, float) { return rgb; }, metal);
}
TForm tube(const vector<V3>& way, float thick, float thin, i32 around, u32 rgb, float metal)
{
    const i32 n = static_cast<i32>(way.size()) - 1;
    const auto at = [&](float v) { v = c01(v) * n; const i32 i = std::min<float>(n - 1, static_cast<i32>(v)); return way[i] + (way[i + 1] - way[i]) * (v - i); };
    return sheet(around, n, true, [&](float u, float v) {
        const V3 c = at(v), d = unit(at(v + 0.5f / n) - at(v - 0.5f / n));
        const V3 side = unit(cross(d, std::abs(d.z) < 0.9f ? V3{ 0, 0, 1 } : V3{ 0, 1, 0 })), up = cross(d, side);
        const float a = u * 2 * PI, r = thick + (thin - thick) * v;
        return TSpot{ c + side * (cosf(a) * r) + up * (sinf(a) * r), c };
    }, [&](float, float) { return rgb; }, metal);
}
TForm ball(i32 around, i32 down, u32 rgb, float metal)
{
    return sheet(around, down, true, [](float u, float v) {
        const float a = u * 2 * PI, b = v * PI;
        return TSpot{ { cosf(a) * sinf(b), cosf(b), sinf(a) * sinf(b) }, { 0, 0, 0 } };
    }, [&](float, float) { return rgb; }, metal);
}
static TForm blob(V3 size, u32 rgb, float metal, i32 a = 12, i32 b = 8) { TForm m; m.Add(ball(a, b, rgb, metal), TPose().Size3(size.x, size.y, size.z)); return m; }
// A long leaf with a lens for a section: a feather, a blade.
static TForm leaf(float length, float half, float thick, u32 root, u32 tip, float metal, bool hard)
{
    TForm m = sheet(4, 6, true, [=](float u, float v) {
        const float a = u * 2 * PI;
        const float w = half * (v < 0.75f ? 0.7f + 0.4f * v : (1 - v) / 0.25f);
        return TSpot{ { cosf(a) * w, v * length, sinf(a) * thick * (1 - 0.7f * v) }, { 0, v * length, 0 } };
    }, [=](float, float v) { return blendRgb(root, tip, v); }, metal);
    if (hard) m.Flat();
    return m;
}

// ---- The shield of the original's sprites: a broad steel frame with a peak and two
// horns, and in it a sunken field with a griffin in relief.
// Made of double for the same reason as V3.
struct TFlat {
    TFlat(double x, double y) : x(static_cast<float>(x)), y(static_cast<float>(y)) {}
    float x, y;
};
static TFlat curve(const vector<TFlat>& p, float t)   // through all the points
{
    const i32 n = static_cast<i32>(p.size()) - 1;
    t = c01(t) * n;
    const i32 i = std::min<float>(n - 1, static_cast<i32>(t));
    const float k = t - i;
    const TFlat b = p[i], c = p[i + 1];
    const TFlat a = i > 0 ? p[i - 1] : TFlat{ 2 * b.x - c.x, 2 * b.y - c.y };
    const TFlat d = i + 2 <= n ? p[i + 2] : TFlat{ 2 * c.x - b.x, 2 * c.y - b.y };
    const auto mix = [k](float e, float f, float g, float h) {
        return static_cast<float>(f + 0.5f * k * (g - e + k * (2 * e - 5 * f + 4 * g - h + k * (3 * (f - g) + h - e))));
    };
    return { mix(a.x, b.x, c.x, d.x), mix(a.y, b.y, c.y, d.y) };
}
// Its right half: from the peak to the horn, and down to the point.
static const vector<TFlat> OUT_TOP = { { 0, 1 }, { 0.10f, 0.865f }, { 0.22f, 0.77f }, { 0.44f, 0.715f }, { 0.66f, 0.72f }, { 0.86f, 0.75f } };
static const vector<TFlat> OUT_SIDE = { { 0.86f, 0.75f }, { 0.76f, 0.52f }, { 0.69f, 0.23f }, { 0.645f, -0.13f }, { 0.585f, -0.43f }, { 0.46f, -0.68f }, { 0.25f, -0.87f }, { 0, -1 } };
static const vector<TFlat> IN_TOP = { { 0, 0.66f }, { 0.08f, 0.575f }, { 0.17f, 0.525f }, { 0.30f, 0.495f }, { 0.42f, 0.495f }, { 0.54f, 0.505f } };
static const vector<TFlat> IN_SIDE = { { 0.54f, 0.505f }, { 0.505f, 0.33f }, { 0.475f, 0.12f }, { 0.44f, -0.14f }, { 0.385f, -0.39f }, { 0.29f, -0.57f }, { 0.15f, -0.70f }, { 0, -0.78f } };
static float bulge(float x) { return 0.16f * (1 - x * x); }
// All around: 0 the peak, 0.2 the right horn, 0.5 the point, 0.8 the left horn.
static TFlat frameAt(float u, float across)
{
    const bool left = u > 0.5f;
    if (left) u = 1 - u;
    const bool top = u < 0.2f;
    const float t = top ? u / 0.2f : (u - 0.2f) / 0.3f;
    const TFlat o = curve(top ? OUT_TOP : OUT_SIDE, t), i = curve(top ? IN_TOP : IN_SIDE, t);
    const float x = o.x + (i.x - o.x) * across;
    return { left ? -x : x, o.y + (i.y - o.y) * across };
}
static float table(const float* v, i32 n, float t) { t = c01(t) * n; const i32 i = std::min<float>(n - 1, static_cast<i32>(t)); return v[i] + (v[i + 1] - v[i]) * (t - i); }

// A figure in relief is made of limbs that are round and get thinner.
struct TLimb {
    TLimb(double ax, double ay, double bx, double by, double ar, double br, u32 rgb)
        : ax(static_cast<float>(ax)), ay(static_cast<float>(ay)), bx(static_cast<float>(bx)), by(static_cast<float>(by)),
          ar(static_cast<float>(ar)), br(static_cast<float>(br)), rgb(rgb) {}
    float ax, ay, bx, by, ar, br;
    u32 rgb;
};
static float limbFar(const TLimb& l, float x, float y, float& r)
{
    const float dx = l.bx - l.ax, dy = l.by - l.ay;
    const float t = c01(((x - l.ax) * dx + (y - l.ay) * dy) / (dx * dx + dy * dy + 1e-6f));
    r = l.ar + (l.br - l.ar) * t;
    const float ex = x - l.ax - dx * t, ey = y - l.ay - dy * t;
    return sqrtf(ex * ex + ey * ey);
}
static float wingInside(const vector<TFlat>& p, float x, float y)   // above 0 within
{
    float least = 9; bool in = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
        float r;
        least = std::min<float>(least, limbFar({ p[j].x, p[j].y, p[i].x, p[i].y, 0, 0, 0 }, x, y, r));
        if ((p[i].y > y) != (p[j].y > y) && x < (p[j].x - p[i].x) * (y - p[i].y) / (p[j].y - p[i].y) + p[i].x) in = !in;
    }
    return in ? least : -least;
}
struct TRelief { float high; u32 rgb; };
static TRelief relief(const vector<TLimb>& limbs, const vector<TFlat>& wing, u32 wingRgb, u32 field, float x, float y)
{
    TRelief out = { 0, field };
    if (!wing.empty()) {
        const float in = wingInside(wing, x, y), cover = ss(-0.012f, 0.015f, in);
        out.rgb = scaleRgb(field, 1 - 0.55f * ss(-0.07f, 0, in));   // the figure's shadow
        // The skin hangs in folds between the fingers of the wing.
        const float fold = 0.5f + 0.5f * cosf(atan2f(y - wing[1].y, x - wing[1].x) * 15);
        out.high = cover * 0.045f + 0.02f * cover * fold;
        out.rgb = blendRgb(out.rgb, scaleRgb(wingRgb, 0.72f + 0.42f * fold), cover);
    }
    for (const TLimb& l : limbs) {
        float r; const float far = limbFar(l, x, y, r);
        out.rgb = scaleRgb(out.rgb, 1 - 0.38f * ss(r + 0.045f, r, far) * (far > r - 0.02f ? 1 : 0));
        const float cover = ss(r + 0.016f, r - 0.016f, far);
        const float round = sqrtf(c01(1 - far * far / (r * r)));
        out.high = std::max<float>(out.high, cover * (0.05f + 0.8f * r * round));
        out.rgb = blendRgb(out.rgb, scaleRgb(l.rgb, 0.55f + 0.60f * round), cover);
    }
    return out;
}
const TForm& shieldForm(i32 kind)
{
    static TForm made[6];
    TForm& m = made[kind];
    if (!m.sides.empty()) return m;
    const i32 like = kind > 2 ? 3 : kind;   // the slayer's is another one
    const u32 fields[] = { 0x2620a0, 0x22221f, 0xc80c04, 0xb8948a };
    const u32 bones[] = { 0xc88c50, 0xf4ac24, 0xf06420, 0x1c1a1e };
    const u32 skins[] = { 0x745868, 0xa87420, 0xe04812, 0x000000 };
    const u32 steels[] = { 0x829496, 0x7c8a90, 0x9a8a5c, 0xa8b0b6 }, darks[] = { 0x3c464a, 0x3c444c, 0x4c3a28, 0x868e94 };
    const u32 edges[] = { 0x6e3426, 0x74362a, 0x60302a, 0x6c5424 }, lips[] = { 0xc4b8a4, 0xc0b4a4, 0xc0bcb0, 0x6e5a30 };
    const u32 bone = bones[like];
    vector<TLimb> limbs;
    vector<TFlat> wing;
    if (like < 3) {
        wing = { { -0.03f, 0.47f }, { -0.24f, 0.28f }, { -0.33f, 0.08f }, { -0.40f, -0.12f }, { -0.27f, -0.05f }, { -0.14f, -0.05f }, { 0.04f, -0.05f }, { 0.11f, 0.08f }, { 0.07f, 0.28f } };
        limbs = {
            { -0.13f, -0.36f, -0.23f, -0.26f, 0.018f, 0.022f, bone }, { -0.23f, -0.26f, -0.30f, -0.18f, 0.030f, 0.036f, bone },    // the tail
            { 0.04f, -0.36f, 0.12f, -0.50f, 0.050f, 0.028f, bone }, { 0.12f, -0.50f, 0.18f, -0.53f, 0.030f, 0.022f, bone },
            { 0.10f, -0.04f, 0.05f, -0.26f, 0.085f, 0.105f, blendRgb(bone, skins[like], 0.35f) },
            { -0.02f, -0.26f, -0.07f, -0.40f, 0.095f, 0.050f, bone }, { -0.07f, -0.40f, -0.09f, -0.54f, 0.040f, 0.032f, bone },
            { -0.09f, -0.54f, 0.00f, -0.62f, 0.034f, 0.026f, bone },
            { 0.12f, -0.12f, 0.27f, -0.15f, 0.048f, 0.034f, bone }, { 0.27f, -0.15f, 0.31f, -0.22f, 0.030f, 0.018f, bone },
            { 0.18f, -0.04f, 0.30f, -0.05f, 0.050f, 0.036f, bone }, { 0.30f, -0.05f, 0.395f, 0.07f, 0.034f, 0.024f, bone },
            { -0.24f, 0.27f, -0.11f, 0.12f, 0.026f, 0.026f, bone }, { -0.11f, 0.12f, 0.09f, 0.02f, 0.026f, 0.036f, bone },         // the wing's arm
            { 0.10f, 0.20f, 0.155f, 0.01f, 0.062f, 0.092f, bone },
            { 0.08f, 0.31f, 0.06f, 0.40f, 0.030f, 0.010f, bone }, { 0.09f, 0.28f, 0.16f, 0.275f, 0.080f, 0.064f, bone },
            { 0.19f, 0.285f, 0.260f, 0.262f, 0.040f, 0.028f, blendRgb(bone, 0xffffff, 0.15f) }, { 0.260f, 0.262f, 0.268f, 0.195f, 0.026f, 0.008f, bone },
            { 0.19f, 0.215f, 0.235f, 0.200f, 0.018f, 0.008f, 0x3a2010 },
            { 0.145f, 0.300f, 0.180f, 0.296f, 0.017f, 0.012f, 0x100804 }
        };
    } else {   // a black dragon with white spines and a gold throat
        const u32 spine = 0xe8e4e0, gold = 0xd89a34;
        for (i32 i = 0; i < 5; ++i) limbs.push_back({ -0.08f - 0.03f * i, 0.24f - 0.13f * i, -0.26f - 0.03f * i, 0.40f - 0.15f * i, 0.022f, 0.005f, spine });
        limbs.insert(limbs.end(), {
            { 0.02f, 0.16f, -0.12f, -0.16f, 0.120f, 0.130f, bone }, { -0.12f, -0.16f, -0.08f, -0.52f, 0.130f, 0.120f, bone },
            { 0.10f, 0.04f, 0.02f, -0.18f, 0.030f, 0.040f, gold }, { 0.02f, -0.18f, 0.05f, -0.50f, 0.040f, 0.045f, gold },
            { 0.03f, 0.22f, 0.16f, 0.17f, 0.105f, 0.080f, bone }, { 0.16f, 0.17f, 0.36f, 0.09f, 0.062f, 0.034f, bone },
            { 0.12f, 0.09f, 0.29f, -0.02f, 0.040f, 0.020f, bone }, { 0.00f, 0.28f, -0.09f, 0.44f, 0.036f, 0.012f, spine },
            { 0.13f, 0.20f, 0.17f, 0.185f, 0.022f, 0.016f, 0xff2010 },
            { 0.28f, 0.06f, 0.27f, 0.01f, 0.014f, 0.006f, spine }, { 0.21f, 0.05f, 0.20f, 0.01f, 0.014f, 0.006f, spine }
        });
    }
    // The thin ones would break up on the mesh of the field: they are cords.
    const float from = kind == 4 ? 0.0f : -1.0f, to = kind == 3 ? 0.0f : 1.0f;
    for (size_t i = 0; i < limbs.size();) {
        const TLimb l = limbs[i];
        if (std::max<float>(l.ar, l.br) > 0.052f) { ++i; continue; }
        limbs.erase(limbs.begin() + static_cast<std::ptrdiff_t>(i));
        const float middle = (l.ax + l.bx) / 2;
        if (middle < from || middle > to) continue;
        const float up = l.ar < 0.02f || like == 3 ? 0.085f : 0.05f;
        const V3 a = { l.ax, l.ay, bulge(l.ax) - 0.03f + up }, b = { l.bx, l.by, bulge(l.bx) - 0.03f + up };
        m.Add(tube({ a, (a + b) * 0.5f, b }, l.ar, l.br, 5, l.rgb, 0.35f), TPose());
        m.Add(ball(5, 3, l.rgb, 0.35f), TPose().Size(l.br).To(b));
    }
    const auto at = [&](float u, float v) {
        const float y0 = 0.505f - 1.285f * v, a = std::abs(from + (to - from) * u);
        float w = 0;   // half of the field at this height
        for (i32 i = 0; i < 7; ++i)
            if (y0 <= IN_SIDE[i].y && y0 >= IN_SIDE[i + 1].y) w = IN_SIDE[i].x + (IN_SIDE[i + 1].x - IN_SIDE[i].x) * (IN_SIDE[i].y - y0) / (IN_SIDE[i].y - IN_SIDE[i + 1].y);
        const float x = a * w;
        float lift = 0;   // the peak of its upper edge
        if (v < 0.4f) lift = (curve(IN_TOP, a).y - 0.505f) * (1 - v / 0.4f) * (1 - v / 0.4f);
        return TFlat{ from + (to - from) * u < 0 ? -x : x, y0 + lift };
    };
    m.Add(sheet(kind > 2 && kind < 5 ? 14 : 28, 30, false, [&](float u, float v) {
        const TFlat p = at(u, v);
        const V3 spot = { p.x, p.y, bulge(p.x) - 0.055f + relief(limbs, wing, 0, 0, p.x, p.y).high };
        return TSpot{ spot, spot - V3{ 0, 0, 1 } };
    }, [&](float u, float v) {
        const TFlat p = at(u, v);
        const u32 field = blendRgb(fields[like], like == 3 ? 0x5c4640 : 0x000000, (like == 3 ? 0.8f : 0.4f) * c01(0.5f - 0.5f * sinf(p.x * 9 + 2 * sinf(p.y * 7))));
        return relief(limbs, wing, skins[like], field, p.x, p.y).rgb;
    }, 0.15f), TPose());
    // The frame, over the edge of the field.
    static const float across[] = { 0, 0.05f, 0.13f, 0.32f, 0.52f, 0.72f, 0.86f, 0.94f, 1.03f };
    static const float raised[] = { -0.06f, 0.005f, 0.04f, 0.055f, 0.06f, 0.055f, 0.045f, 0.05f, -0.06f };
    const float start = kind == 3 ? 0.5f : 0, length = kind == 3 || kind == 4 ? 0.5f : 1;
    m.Add(sheet(length < 1 ? 15 : 30, 8, false, [&](float u, float v) {
        const TFlat p = frameAt(start + length * u, table(across, 8, v));
        const V3 spot = { p.x, p.y, bulge(p.x) + table(raised, 8, v) };
        return TSpot{ spot, spot - V3{ 0, 0, 1 } };
    }, [&](float u, float v) {
        const TFlat p = frameAt(start + length * u, 0.5f);
        if (v < 0.15f) return edges[like];
        if (v > 0.95f) return scaleRgb(darks[like], 0.35f);
        if (v > 0.80f) return lips[like];
        // Old steel: bright and dull plates, and rust toward the point.
        const float plate = ss(-0.25f, 0.25f, sinf(p.x * 6.2f + 1.1f) * cosf(p.y * 3.4f - 0.6f) + (p.y > 0.7f && std::abs(p.x) < 0.35f ? 0.7f : 0));
        const u32 steel = blendRgb(darks[like], like == 2 ? 0xb4a872 : like == 3 ? 0xd4dce2 : 0xa9bebf, plate);
        return blendRgb(blendRgb(steel, steels[like], 0.15f), 0x74503e, (like == 3 ? 0.0f : 0.55f) * ss(-0.35f, -0.85f, p.y - 0.3f * p.x));
    }, 0.40f), TPose());
    for (i32 i = 0; i < 18; ++i) {
        const float u = (i + 0.5f) / 18;
        if (u < start || u > start + length) continue;
        const TFlat p = frameAt(u, 0.48f);
        m.Add(ball(4, 3, like == 2 ? 0xd8c890 : 0xdce8e8, 0.8f), TPose().Size(0.026f).To({ p.x, p.y, bulge(p.x) + 0.065f }));
    }
    m.Join();
    return m;
}
const TForm& buckler()   // a steel dome with two crossed straps of leather and brass
{
    static TForm m;
    if (m.sides.empty()) {
        const TForm dish = lathe({ { 0, 0.44f, 0 }, { 0.12f, 0.435f, 0 }, { 0.26f, 0.41f, 0 }, { 0.4f, 0.36f, 0 }, { 0.54f, 0.29f, 0 }, { 0.68f, 0.20f, 0 }, { 0.8f, 0.10f, 0 }, { 0.83f, 0.05f, 0 }, { 0.98f, 0.01f, 0 }, { 1, -0.05f, 0 } }, 36, 0xa8a89c, 0.75f);
        m.Add(dish, TPose().X(PI / 2));
        m.Paint([](V3 p, V3) {
            const float r = sqrtf(p.x * p.x + p.y * p.y);
            if (r > 0.82f) return blendRgb(0x5e5e58, 0xa8a89e, ss(-0.4f, 0.8f, p.y));
            // The sky above in it, the dark ground below.
            return blendRgb(blendRgb(0x2c2824, 0x98907c, ss(-0.55f, 0.05f, p.y)), 0xe4e4dc, 0.6f * ss(0.45f, 0.1f, sqrtf((p.x + 0.2f) * (p.x + 0.2f) + (p.y - 0.4f) * (p.y - 0.4f))));
        });
        const auto dome = [](float r) { return static_cast<float>(0.45f * sqrtf(c01(1 - r * r * 0.96f)) + 0.012f); };
        for (i32 i = 0; i < 2; ++i)
            m.Add(sheet(2, 16, false, [&](float u, float v) {
                const float a = (v * 2 - 1) * 0.985f, b = (u * 2 - 1) * (0.085f + 0.05f * a * a);
                const V3 p = { b, a, dome(sqrtf(a * a + b * b)) };
                return TSpot{ p, { 0, 0, -1 } };
            }, [](float, float v) { return blendRgb(0xb06e2c, 0x6a3c14, ss(0.45f, 0.1f, v)); }, 0.5f), TPose().Z(i * PI / 2));
        for (i32 i = 0; i < 12; ++i) {
            const float a = (i + 0.5f) * PI / 6;
            m.Add(ball(6, 4, 0x4c4844, 0.8f), TPose().Size(0.04f).To({ 0.9f * cosf(a), 0.9f * sinf(a), 0.05f }));
        }
        m.Join();
    }
    return m;
}
const TForm& sword()   // points up, the guard at 0, 1 long
{
    static TForm m;
    if (m.sides.empty()) {
        m.Add(leaf(1, 0.062f, 0.022f, 0xc8d4e4, 0xf2f8ff, 1, true), TPose());
        m.Add(tube({ { -0.2f, 0.03f, 0 }, { -0.1f, 0, 0 }, { 0.1f, 0, 0 }, { 0.2f, 0.03f, 0 } }, 0.032f, 0.032f, 6, 0xe0a848, 1), TPose());
        m.Add(blob({ 0.04f, 0.04f, 0.04f }, 0xffc860, 1, 8, 5), TPose().To({ -0.2f, 0.035f, 0 }));
        m.Add(blob({ 0.04f, 0.04f, 0.04f }, 0xffc860, 1, 8, 5), TPose().To({ 0.2f, 0.035f, 0 }));
        m.Add(tube({ { 0, 0, 0 }, { 0, -0.09f, 0 }, { 0, -0.18f, 0 } }, 0.028f, 0.024f, 6, 0x7a4424, 0.2f), TPose());
        m.Add(blob({ 0.045f, 0.045f, 0.045f }, 0xe8b050, 1, 8, 6), TPose().To({ 0, -0.21f, 0 }));
        m.Join();
    }
    return m;
}
const TForm& horseshoe(bool gold)   // open upward
{
    static TForm made[2]; TForm& m = made[gold];
    if (m.sides.empty()) {
        const u32 rgb = gold ? 0xf0b440 : 0x74806c, dark = gold ? 0x6a3c10 : 0x1c241c;
        const auto way = [](float v) { const float a = -PI * 0.5f + (v - 0.5f) * PI * 1.46f; return V3{ 0.72f * cosf(a), 0.95f * sinf(a), 0 }; };
        m = sheet(4, 24, true, [&](float u, float v) {
            const V3 c = way(v), d = unit(way(v + 0.01f) - way(v - 0.01f)), side = { d.y, -d.x, 0 };
            const float a = u * 2 * PI + PI / 4, w = 0.21f * (1 - 0.35f * std::abs(v - 0.5f));
            return TSpot{ c + side * (cosf(a) * w * 1.3f) + V3{ 0, 0, sinf(a) * 0.12f }, c };
        }, [&](float, float) { return rgb; }, 1);
        m.Flat();
        for (float v : { 0.0f, 1.0f }) m.Add(blob({ 0.17f, 0.08f, 0.1f }, rgb, 1, 8, 6), TPose().To(way(v)));
        for (i32 i = 0; i < 7; ++i) m.Add(blob({ 0.05f, 0.05f, 0.03f }, dark, 0, 8, 5), TPose().To(way(0.12f + 0.126f * i) + V3{ 0, 0, 0.09f }));
        m.Join();
    }
    return m;
}
// ---- The eagle of the original's sprites: a cast one of old gold, its breast to the
// player, its head turned aside, and every feather by itself.
static const u32 FEATHER_DARK = 0x462806, FEATHER = 0xd0902c, FEATHER_LIT = 0xffe088;
static TForm feather(float length, float half, u32 rgb, i32 down = 5)   // stands on 0
{
    return sheet(4, down, true, [=](float u, float v) {
        const float a = u * 2 * PI, w = half * (0.55f + 0.45f * ss(0, 0.5f, v)) * sqrtf(c01(1.02f - powf(v, 7)));
        return TSpot{ { cosf(a) * w, v * length, sinf(a) * half * 0.75f * (1 - 0.6f * v) }, { 0, v * length, 0 } };
    }, [=](float u, float v) {   // cast metal: one side of the ridge is lit, the other goes under the next
        const float ridge = 0.5f - 0.5f * cosf(u * 2 * PI);
        const u32 own = blendRgb(FEATHER_DARK, rgb, 0.45f + 0.55f * v);
        return ridge < 0.5f ? blendRgb(FEATHER_DARK, own, ridge * 2) : blendRgb(own, FEATHER_LIT, (ridge - 0.5f) * 2 * (0.25f + 0.55f * v));
    }, 0.7f);
}
static void fan(TForm& m, i32 count, V3 from, V3 to, float turnFrom, float turnTo, float longFrom, float longTo, float half, u32 rgb)
{
    for (i32 i = 0; i < count; ++i) {
        const float k = count > 1 ? static_cast<float>(i) / (count - 1) : 0;
        // Angles count from straight right, and those below it are negative.
        m.Add(feather(longFrom + (longTo - longFrom) * k, half, i % 2 ? rgb : scaleRgb(rgb, 0.88f)),
              TPose().Z(turnFrom + (turnTo - turnFrom) * k - PI / 2).To(from + (to - from) * k + V3{ 0, 0, 0.003f * i }));
    }
}
const TForm& eagleBody()
{
    static TForm m;
    if (m.sides.empty()) {
        // The tail opens like a fan.
        for (i32 i = -5; i <= 5; ++i)
            m.Add(feather(0.42f - 0.0035f * i * i, 0.040f, FEATHER), TPose().Z(PI + i * 0.165f).To({ i * 0.012f, -0.15f, -0.05f - 0.004f * std::abs(i) }));
        for (i32 i = -3; i <= 3; ++i)
            m.Add(feather(0.21f, 0.036f, FEATHER, 4), TPose().Z(PI + i * 0.22f).To({ i * 0.014f, -0.15f, 0.0f }));
        TForm trunk = lathe({ { 0.03f, 0.42f, 0 }, { 0.090f, 0.37f, 0 }, { 0.092f, 0.31f, 0 }, { 0.115f, 0.25f, 0 }, { 0.165f, 0.19f, 0 }, { 0.185f, 0.10f, 0 }, { 0.175f, 0.0f, 0 },
            { 0.14f, -0.10f, 0 }, { 0.10f, -0.18f, 0 }, { 0.06f, -0.24f, 0 }, { 0.01f, -0.27f, 0 } }, 18, 0x8a6024, 0.6f);
        for (TForm::TCorner& c : trunk.corners) c.at.z *= 0.6f;
        m.Add(trunk, TPose());
        // Plumage in rows that part down the middle, the upper over the lower.
        for (i32 row = 0; row < 8; ++row) {
            const float y = -0.10f + 0.066f * row, wide = row < 2 ? 0.09f + 0.035f * row : row < 5 ? 0.15f : 0.15f - 0.032f * (row - 4);
            const i32 pairs = row < 6 ? 3 : 2;
            for (i32 i = 0; i < pairs * 2; ++i) {
                const float side = i % 2 ? 1.0f : -1.0f, x = side * wide * (i / 2 + 0.42f) / pairs;
                const float z = 0.105f * sqrtf(c01(1 - x * x / 0.036f)) - (row > 5 ? 0.030f : 0.0f);
                m.Add(feather(row > 4 ? 0.12f : 0.105f, 0.030f, i % 4 < 2 ? 0xe0ac4c : FEATHER, 3), TPose().Z(PI + side * 0.10f + x * 1.2f).X(0.12f).To({ x, y, z + 0.004f * row }));
            }
        }
        for (i32 i = 0; i < 5; ++i)   // the neck
            m.Add(feather(0.20f, 0.028f, i == 3 ? FEATHER_LIT : 0xd8a444, 4), TPose().Z(PI - 0.10f * (i - 2)).To({ 0.034f * (i - 2), 0.41f, 0.078f - 0.012f * (i - 2) * (i - 2) }));
        m.Add(blob({ 0.096f, 0.070f, 0.078f }, 0xb88434, 0.7f), TPose().To({ -0.005f, 0.415f, 0.02f }));
        m.Add(blob({ 0.066f, 0.052f, 0.056f }, 0xc08a38, 0.7f), TPose().Z(0.25f).To({ -0.075f, 0.395f, 0.035f }));
        m.Add(tube({ { -0.10f, 0.435f, 0.06f }, { -0.03f, 0.470f, 0.05f }, { 0.055f, 0.462f, 0.03f } }, 0.018f, 0.020f, 6, 0x6a4418, 0.5f), TPose());   // the brow
        m.Add(tube({ { -0.10f, 0.400f, 0.035f }, { -0.155f, 0.392f, 0.04f }, { -0.200f, 0.365f, 0.04f }, { -0.222f, 0.325f, 0.04f } }, 0.044f, 0.010f, 7, 0xd8a440, 0.7f), TPose());
        m.Add(blob({ 0.013f, 0.013f, 0.013f }, 0x0c0804, 0.3f, 6, 5), TPose().To({ -0.075f, 0.415f, 0.090f }));
        m.Join();
    }
    return m;
}
const TForm& eagleWing()   // the right one as far as its wrist, from its joint at 0
{
    static TForm m;
    if (m.sides.empty()) {
        const V3 wrist = EAGLE_WRIST;
        fan(m, 10, { 0.00f, -0.02f, -0.03f }, wrist + V3{ 0.01f, -0.02f, -0.03f }, -1.72f, -0.98f, 0.42f, 0.52f, 0.032f, FEATHER);
        fan(m, 9, { 0.00f, 0.00f, 0.00f }, wrist + V3{ 0.01f, 0.00f, 0.00f }, -1.70f, -0.93f, 0.28f, 0.33f, 0.031f, 0xd8a040);
        fan(m, 9, { 0.00f, 0.02f, 0.025f }, wrist + V3{ 0.01f, 0.02f, 0.025f }, -1.66f, -0.88f, 0.16f, 0.20f, 0.029f, 0xecb850);
        fan(m, 9, { -0.02f, 0.035f, 0.045f }, wrist + V3{ 0.03f, 0.04f, 0.045f }, -1.30f, -0.60f, 0.085f, 0.10f, 0.025f, 0xf0c460);
        m.Add(tube({ { -0.05f, 0.00f, 0.02f }, { 0.08f, 0.028f, 0.02f }, { 0.22f, 0.040f, 0.02f }, wrist + V3{ 0, 0.008f, 0.02f }, wrist + V3{ 0.05f, -0.01f, 0.01f } }, 0.036f, 0.024f, 6, 0xd8a444, 0.6f), TPose());
        m.Join();
    }
    return m;
}
const TForm& eagleHand()   // the long feathers, from the wrist at 0
{
    static TForm m;
    if (m.sides.empty()) {
        fan(m, 5, { 0.01f, -0.045f, -0.045f }, { 0.03f, -0.03f, -0.035f }, -1.38f, -0.88f, 0.51f, 0.58f, 0.030f, FEATHER);
        fan(m, 6, { 0.03f, -0.025f, -0.02f }, { 0.03f, 0.01f, -0.01f }, -0.76f, -0.12f, 0.60f, 0.50f, 0.026f, FEATHER);
        fan(m, 8, { 0.00f, -0.03f, 0.005f }, { 0.02f, 0.01f, 0.015f }, -1.25f, -0.12f, 0.29f, 0.26f, 0.029f, 0xd8a040);
        m.Join();
    }
    return m;
}
const TForm& chalice()
{
    static TForm m;
    if (m.sides.empty()) {
        const u32 g = 0xf0b83c;
        m = lathe({ { 0, -0.98f, 0 }, { 0.42f, -1, 0 }, { 0.44f, -0.93f, 0 }, { 0.2f, -0.82f, 0 }, { 0.09f, -0.62f, 0 }, { 0.09f, -0.46f, 0 }, { 0.17f, -0.38f, 0 },
            { 0.09f, -0.29f, 0 }, { 0.12f, -0.2f, 0 }, { 0.4f, -0.02f, 0 }, { 0.54f, 0.24f, 0 }, { 0.57f, 0.55f, 0 }, { 0.63f, 0.66f, 0 } }, 24, g, 1);
        m.Add(lathe({ { 0.62f, 0.66f, -1 }, { 0.54f, 0.5f, -1 }, { 0.5f, 0.44f, -1 } }, 24, 0xffe07a, 1), TPose());
        m.Add(lathe({ { 0.52f, 0.46f, 0 }, { 0, 0.47f, 0 } }, 24, 0xfff8c8, 0), TPose());
        const u32 gems[] = { 0x3060ff, 0xe02828, 0x28c050 };
        for (i32 i = 0; i < 9; ++i) m.Add(blob({ 0.06f, 0.08f, 0.06f }, gems[i % 3], 1, 8, 6), TPose().To({ 0.56f * cosf(i * PI / 4.5f), 0.28f, 0.56f * sinf(i * PI / 4.5f) }));
        m.Join();
    }
    return m;
}
static float skullPit(V3 d, V3 c, float r) { return c01(1 - sqrtf(dot(d - unit(c), d - unit(c))) / r); }
const TForm& skull()
{
    static TForm m;
    if (m.sides.empty()) {
        const V3 left = { -0.36f, -0.10f, 1 }, right = { 0.36f, -0.10f, 1 }, nose = { 0, -0.42f, 1 };
        m = sheet(44, 30, true, [=](float u, float v) {
            const float a = u * 2 * PI, b = v * PI;
            const V3 d = { cosf(a) * sinf(b), cosf(b), sinf(a) * sinf(b) };
            const float low = ss(0.05f, -0.75f, d.y), front = ss(-0.1f, 0.6f, d.z);
            float r = 1 - 0.10f * low;
            r -= 0.30f * ss(0, 1, skullPit(d, left, 0.40f)) + 0.30f * ss(0, 1, skullPit(d, right, 0.40f)) + 0.20f * ss(0, 1, skullPit(d, nose, 0.22f));
            r += 0.07f * front * ss(0.10f, 0.22f, d.y) * ss(0.45f, 0.25f, d.y);              // the brow
            r += 0.10f * skullPit(d, { -0.75f, -0.38f, 0.75f }, 0.35f) + 0.10f * skullPit(d, { 0.75f, -0.38f, 0.75f }, 0.35f);
            V3 p = { d.x * r * (0.80f - 0.30f * low), d.y * r * 0.98f, d.z * r * (0.98f - 0.22f * low * (d.z < 0 ? 1.6f : 0.4f)) };
            p.y = std::max<float>(p.y, -0.80f);
            return TSpot{ p, { 0, 0, 0 } };
        }, [=](float u, float v) {
            const float a = u * 2 * PI, b = v * PI;
            const V3 d = { cosf(a) * sinf(b), cosf(b), sinf(a) * sinf(b) };
            const float dark = std::max<float>(std::max<float>(ss(0.15f, 0.62f, skullPit(d, left, 0.40f)), ss(0.15f, 0.62f, skullPit(d, right, 0.40f))), ss(0.2f, 0.6f, skullPit(d, nose, 0.24f)));
            return blendRgb(blendRgb(0xf0e6cc, 0xb8a47c, ss(0.1f, -0.8f, d.y)), 0x0a0604, dark);
        }, 0.12f);
        for (i32 i = -3; i <= 3; ++i) m.Add(blob({ 0.058f, 0.11f, 0.05f }, 0xfff8e4, 0.3f, 6, 5), TPose().To({ i * 0.105f, -0.80f, 0.66f - 0.018f * i * i }));
        m.Join();
    }
    return m;
}
const TForm& jaw()
{
    static TForm m;
    if (m.sides.empty()) {
        vector<V3> way;
        for (i32 i = 0; i <= 14; ++i) { const float a = PI * i / 14; way.push_back({ -0.50f * cosf(a), -1.02f + 0.42f * powf(std::abs(cosf(a)), 3), 0.02f + 0.60f * sinf(a) }); }
        m = tube(way, 0.11f, 0.11f, 7, 0xd8c8a0, 0.12f);
        for (i32 i = -3; i <= 3; ++i) m.Add(blob({ 0.052f, 0.09f, 0.045f }, 0xfff4dc, 0.3f, 6, 5), TPose().To({ i * 0.1f, -0.93f, 0.62f - 0.02f * i * i }));
        m.Join();
    }
    return m;
}
const TForm& mace()   // the skull on top, the shaft down
{
    static TForm m;
    if (m.sides.empty()) {
        m.Add(tube({ { 0, 0, 0 }, { 0, -0.5f, 0 }, { 0, -1, 0 }, { 0, -1.6f, 0 } }, 0.085f, 0.10f, 8, 0x8a5630, 0.25f), TPose());
        for (float y : { -0.06f, -0.5f, -1.1f, -1.58f }) m.Add(blob({ 0.14f, 0.06f, 0.14f }, 0xe8d090, 0.9f, 10, 6), TPose().To({ 0, y, 0 }));
        m.Add(skull(), TPose().Size(0.36f).To({ 0, 0.26f, 0 }));
        m.Add(jaw(), TPose().Size(0.36f).To({ 0, 0.28f, 0 }));
        m.Join();
    }
    return m;
}
const TForm& hourglass()   // red wood, square at both ends
{
    static TForm m;
    if (m.sides.empty()) {
        for (i32 s = -1; s <= 1; s += 2) {
            TForm board = lathe({ { 0, 0.09f, 0 }, { 0.80f, 0.09f, 0 }, { 0.90f, 0.05f, 0 }, { 0.90f, -0.05f, 0 }, { 0.80f, -0.09f, 0 }, { 0, -0.09f, 0 } }, 4, 0xa82408, 0.12f);
            board.Flat();
            m.Add(board, TPose().Y(PI / 4).To({ 0, s * 0.92f, 0 }));
        }
        for (i32 i = 0; i < 4; ++i) {
            vector<V3> post; const float a = PI / 4 + i * PI / 2;
            const V3 foot = { 0.70f * cosf(a), 0, 0.70f * sinf(a) };
            for (i32 k = 0; k <= 10; ++k) post.push_back(foot + V3{ 0, -0.86f + 1.72f * k / 10, 0 });
            m.Add(tube(post, 0.075f, 0.075f, 6, 0xc83008, 0.2f), TPose());
            for (i32 step = -1; step <= 1; ++step) m.Add(blob({ 0.11f, 0.07f, 0.11f }, 0xdc4c18, 0.35f, 8, 5), TPose().To(foot + V3{ 0, 0.45f * step, 0 }));
        }
        m.Join();
    }
    return m;
}
const TForm& glassBulbs()
{
    static TForm m;
    if (m.sides.empty()) {
        m = lathe({ { 0.2f, 0.84f, 0 }, { 0.38f, 0.7f, 0 }, { 0.42f, 0.5f, 0 }, { 0.3f, 0.25f, 0 }, { 0.06f, 0.03f, 0 }, { 0.06f, -0.03f, 0 }, { 0.3f, -0.25f, 0 }, { 0.42f, -0.5f, 0 }, { 0.38f, -0.7f, 0 }, { 0.2f, -0.84f, 0 } }, 20, 0xe8f4ff, 1);
        m.Join();
    }
    return m;
}
const TForm& flask()
{
    static TForm m;
    if (m.sides.empty()) {
        m = lathe({ { 0, -1, 0 }, { 0.8f, -0.98f, 0 }, { 0.95f, -0.8f, 0 }, { 0.8f, -0.55f, 0 }, { 0.32f, -0.3f, 0 }, { 0.2f, 0, 0 }, { 0.2f, 0.4f, 0 }, { 0.36f, 0.5f, 0 } }, 24, 0x58f070, 1);
        m.Join();
    }
    return m;
}
const TForm& ringForm()   // around the y axis
{
    static TForm m;
    if (m.sides.empty()) {
        m = sheet(4, 40, true, [](float u, float v) {
            const float a = v * 2 * PI, b = u * 2 * PI + PI / 4; const V3 c = { cosf(a), 0, sinf(a) };
            return TSpot{ c + c * (cosf(b) * 0.045f) + V3{ 0, sinf(b) * 0.13f, 0 }, c };
        }, [](float, float) { return 0xc8c4cau; }, 1);
        m.Flat(); m.Join();
    }
    return m;
}
const TForm& plate()   // a stone scale that looks to +z
{
    static TForm m;
    if (m.sides.empty()) {
        m = sheet(6, 3, true, [](float u, float v) {
            const float a = u * 2 * PI, r = v < 0.34f ? 0 : v < 0.67f ? 0.72f : 1;
            const float z = v < 0.67f ? 0.22f : 0;
            return TSpot{ { cosf(a) * r, sinf(a) * r, z }, { 0, 0, -0.6f } };
        }, [](float, float) { return 0x8c98a4u; }, 0.35f);
        m.Flat(); m.Join();
    }
    return m;
}
const TForm& rock(i32 which)
{
    static TForm made[4]; TForm& m = made[which & 3];
    if (m.sides.empty()) {
        const float s = (which & 3) * 2.7f;
        m = sheet(8, 5, true, [=](float u, float v) {
            const float a = u * 2 * PI, b = v * PI; const V3 d = { cosf(a) * sinf(b), cosf(b), sinf(a) * sinf(b) };
            const float r = 0.82f + 0.2f * sinf(d.x * 4 + s) * cosf(d.y * 5 + s * 2) + 0.14f * sinf(d.z * 6 + s * 3);
            return TSpot{ d * r, { 0, 0, 0 } };
        }, [=](float u, float v) { return blendRgb(0x9a7850, 0x6a4c30, 0.5f + 0.5f * sinf(u * 31 + v * 17 + s)); }, 0.1f);
        m.Flat(); m.Join();
    }
    return m;
}
const TForm& cloak()   // of the reaper, 0 to 2 high
{
    static TForm m;
    if (m.sides.empty()) {
        m = sheet(40, 12, true, [](float u, float v) {
            const float a = u * 2 * PI, fold = 1 + 0.10f * v * sinf(a * 9) + 0.06f * v * sinf(a * 5 + 1);
            const float r = (v < 0.2f ? 0.20f + 1.1f * v : 0.42f + 0.30f * (v - 0.2f)) * fold;
            const float hem = v > 0.99f ? 0.14f * sinf(a * 7) : 0;
            return TSpot{ { cosf(a) * r * 1.15f, 1.5f - 1.5f * v + hem, sinf(a) * r * 0.75f }, { 0, 1.5f - 1.5f * v, 0 } };
        }, [](float u, float v) { return blendRgb(0x2c2230, 0x120c14, 0.5f + 0.5f * sinf(u * 2 * PI * 9) * (0.4f + 0.6f * v)); }, 0.15f);
        m.Add(sheet(20, 10, false, [](float u, float v) {   // the hood, open to the front
            const float a = (0.5f + 0.18f + u * 1.64f) * PI, b = v * PI * 0.72f;
            const V3 d = { cosf(a) * sinf(b), cosf(b), sinf(a) * sinf(b) };
            return TSpot{ { d.x * 0.36f, 1.70f + d.y * 0.42f, d.z * 0.36f }, { 0, 1.7f, 0 } };
        }, [](float, float) { return 0x2c2430u; }, 0.15f), TPose());
        m.Join();
    }
    return m;
}
const TForm& ballForm() { static TForm m; if (m.sides.empty()) { m = ball(40, 24, 0xffffff, 1); m.Join(); } return m; }
const TForm& link()
{
    static TForm m;
    if (m.sides.empty()) {
        vector<V3> way; for (i32 i = 0; i <= 12; ++i) way.push_back({ 0.55f * cosf(i * PI / 6), sinf(i * PI / 6), 0 });
        m = tube(way, 0.2f, 0.2f, 5, 0xf0c040, 1); m.Join();
    }
    return m;
}
const TForm& minePlate()   // a heap of red studs, blades that cross and a gold cross
{
    static TForm m;
    if (m.sides.empty()) {
        m = lathe({ { 0, 0.30f, 0 }, { 0.35f, 0.27f, 0 }, { 0.75f, 0.14f, 0 }, { 1, 0, 0 }, { 0.9f, -0.10f, 0 } }, 20, 0x3c0a08, 0.2f);
        for (i32 i = 0; i < 34; ++i) {
            const float far = sqrtf((i + 0.5f) / 34), a = i * 2.399f;
            const float size = 0.10f + 0.035f * sinf(i * 5.1f);
            m.Add(blob({ size, size, size }, i % 3 == 0 ? 0xc83020u : i % 3 == 1 ? 0x8c1610u : 0x5c0c0au, 0.55f, 7, 5),
                  TPose().To({ 0.96f * far * cosf(a), 0.30f - 0.30f * far * far, 0.96f * far * sinf(a) }));
        }
        for (i32 i = 0; i < 6; ++i) {
            const TForm blade = lathe({ { 0, 1, 0 }, { 0.055f, 0.55f, 0 }, { 0.09f, 0, 0 } }, 5, 0x9c9ca8, 1);
            const float a = PI / 6 + i * PI / 3;
            m.Add(blade, TPose().Size(0.80f).Z(-0.62f).Y(-a).To({ 0.30f * cosf(a), 0.18f, 0.30f * sinf(a) }));
        }
        m.Add(blob({ 0.085f, 0.36f, 0.085f }, 0xffc838, 0.8f, 8, 6), TPose().To({ 0, 0.62f, 0.1f }));
        m.Add(blob({ 0.28f, 0.085f, 0.085f }, 0xffc838, 0.8f, 8, 6), TPose().To({ 0, 0.70f, 0.1f }));
        m.Join();
    }
    return m;
}
const TForm& clot()   // a drop of something thick and hot
{
    static TForm m;
    if (m.sides.empty()) {
        m = sheet(12, 8, true, [](float u, float v) {
            const float a = u * 2 * PI, b = v * PI; const V3 d = { cosf(a) * sinf(b), cosf(b), sinf(a) * sinf(b) };
            return TSpot{ d * (0.92f + 0.13f * sinf(d.x * 3 + 1) * cosf(d.y * 4) + 0.09f * sinf(d.z * 5)), { 0, 0, 0 } };
        }, [](float, float) { return 0u; }, 0.5f);
        // Dark, with hot veins.
        m.Paint([](V3 at, V3) {
            const float vein = sinf(at.x * 7 + 2 * sinf(at.y * 5)) * sinf(at.z * 6 + at.y * 4);
            return vein > 0.55f ? blendRgb(0x8c1406, 0xff6a18, (vein - 0.55f) * 1.8f) : blendRgb(0x8c1406, 0x2c0403, 0.5f - 0.6f * vein);
        });
        m.Join();
    }
    return m;
}
const TForm& spike()   // of mud, 1 high
{
    static TForm m;
    if (m.sides.empty()) {
        m = lathe({ { 0, 1, 0 }, { 0.05f, 0.9f, 0 }, { 0.09f, 0.6f, 0 }, { 0.17f, 0.3f, 0 }, { 0.32f, 0.08f, 0 }, { 0.5f, 0, 0 } }, 9, 0x7a4c22, 0.6f);
        m.Join();
    }
    return m;
}
