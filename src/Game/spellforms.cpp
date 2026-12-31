#include "spellforms.h"

#include <algorithm>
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

// Half its width at this height: 0 at the top, 1 at the point.
static float shieldHalf(float v) { return v < 0.42f ? 0.80f - 0.05f * sinf(v / 0.42f * PI) : 0.80f * sqrtf(c01(1 - powf((v - 0.42f) / 0.58f, 2.1f))); }
static V3 shieldAt(float u, float v)   // u -1 to 1
{
    const float x = u * shieldHalf(v);
    const float top = v < 0.01f ? 0.09f * (1 - std::abs(std::abs(u) * 2 - 1)) * 0 : 0;
    return { x, 1 - 2 * v + top + 0.13f * (1 - v) * (std::abs(u) < 0.5f ? 1 - 2 * std::abs(u) : (std::abs(u) - 0.5f) * 1.1f), 0.30f * (1 - x * x) };
}
const TForm& shieldForm(i32 kind)
{
    static TForm made[5];
    TForm& m = made[kind];
    if (!m.sides.empty()) return m;
    const u32 field[] = { 0x2434b8, 0x54687c, 0xb01c10, 0x8c2a1c, 0x8c2a1c };
    const float from = kind == 4 ? 0.0f : -1.0f, to = kind == 3 ? 0.0f : 1.0f;
    const auto jag = [&](float u, float v) {   // a torn edge where it is cloven
        return kind < 3 ? u : u + (std::abs(u) < 0.05f ? 0.12f * sinf(v * 31) : 0);
    };
    for (i32 back = 0; back < 2; ++back)
        m.Add(sheet(12, 14, false, [&](float u, float v) {
            const V3 p = shieldAt(jag(from + (to - from) * u, v), std::min<float>(v, 0.995f)) - V3{ 0, 0, back ? 0.07f : 0.0f };
            return TSpot{ p, p + V3{ 0, 0, back ? 1.0f : -1.0f } };
        }, [&](float u, float v) {
            if (back) return 0x5a4028u;
            const float x = from + (to - from) * u;
            return blendRgb(field[kind], 0xffffff, 0.10f * (1 - v) + 0.06f * (x < 0));
        }, back ? 0.1f : 0.45f), TPose());
    vector<V3> rim;
    if (kind != 4) for (i32 i = 0; i <= 14; ++i) rim.push_back(shieldAt(-1, 0.995f * (14 - i) / 14));
    const float a = kind == 4 ? 0.0f : -1.0f, b = kind == 3 ? 0.0f : 1.0f;
    for (i32 i = 1; i < 8; ++i) rim.push_back(shieldAt(a + (b - a) * i / 8, 0));
    if (kind != 3) for (i32 i = 0; i <= 14; ++i) rim.push_back(shieldAt(1, 0.995f * i / 14));
    m.Add(tube(rim, 0.085f, 0.085f, 7, kind == 2 ? 0xc8b48c : 0xcad0da, 1), TPose());
    // A gold lion would be a smear at this size: a lozenge with four arms stands for it.
    if (kind < 3) {
        for (i32 i = 0; i < 4; ++i)
            m.Add(leaf(i == 2 ? 0.74f : i ? 0.46f : 0.52f, 0.15f, 0.06f, 0xffc848, 0xf0a020, 0.9f, true),
                  TPose().Z(i * PI / 2).To({ 0, 0.12f, 0.33f }));
        m.Add(blob({ 0.16f, 0.16f, 0.10f }, 0xffd868, 1), TPose().To({ 0, 0.12f, 0.35f }));
    }
    m.Join();
    return m;
}
const TForm& buckler()
{
    static TForm m;
    if (m.sides.empty()) {
        const TForm dish = lathe({ { 0, 0.34f, 0 }, { 0.16f, 0.32f, 0 }, { 0.22f, 0.24f, 0 }, { 0.5f, 0.17f, 0 }, { 0.8f, 0.06f, 0 }, { 0.97f, -0.06f, 0 } }, 28, 0xc8965c, 1);
        m.Add(dish, TPose().X(PI / 2));
        vector<V3> rim; for (i32 i = 0; i <= 28; ++i) rim.push_back({ cosf(i * PI / 14), sinf(i * PI / 14), -0.06f });
        m.Add(tube(rim, 0.075f, 0.075f, 7, 0xe8c890, 1), TPose());
        for (i32 i = 0; i < 8; ++i) m.Add(blob({ 0.06f, 0.06f, 0.06f }, 0xfff0c0, 1, 8, 5), TPose().To({ 0.7f * cosf(i * PI / 4), 0.7f * sinf(i * PI / 4), 0.12f }));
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
const TForm& eagleBody()
{
    static TForm m;
    if (m.sides.empty()) {
        const u32 g = 0xe8ac3c;
        m.Add(blob({ 0.17f, 0.32f, 0.16f }, g, 0.9f), TPose());
        m.Add(blob({ 0.10f, 0.16f, 0.10f }, 0xf4c050, 0.9f), TPose().Z(-0.25f).To({ 0.03f, 0.33f, 0.03f }));
        m.Add(blob({ 0.095f, 0.085f, 0.09f }, 0xffd060, 1), TPose().To({ 0.08f, 0.47f, 0.05f }));
        m.Add(tube({ { 0.14f, 0.48f, 0.06f }, { 0.22f, 0.47f, 0.07f }, { 0.25f, 0.42f, 0.07f } }, 0.045f, 0.005f, 6, 0xfff0a0, 1), TPose());
        for (i32 i = -2; i <= 2; ++i) m.Add(leaf(0.42f, 0.06f, 0.025f, 0xc88828, 0xffd060, 0.9f, true), TPose().Z(PI + i * 0.2f).To({ 0, -0.2f, -0.04f }));
        for (i32 i = -1; i <= 1; i += 2) m.Add(tube({ { i * 0.07f, -0.25f, 0.06f }, { i * 0.09f, -0.38f, 0.1f }, { i * 0.09f, -0.44f, 0.16f } }, 0.03f, 0.012f, 5, 0xfff0a0, 1), TPose());
        m.Join();
    }
    return m;
}
const TForm& eagleWing()   // the right one, from its joint at 0
{
    static TForm m;
    if (m.sides.empty()) {
        m.Add(tube({ { 0, 0, 0 }, { 0.22f, 0.15f, 0 }, { 0.5f, 0.2f, 0 }, { 0.8f, 0.14f, 0 }, { 0.98f, 0.05f, 0 } }, 0.085f, 0.03f, 7, 0xf4bc48, 0.9f), TPose());
        for (i32 i = 0; i < 11; ++i) {
            const float k = i / 10.0f;
            const float x = 0.04f + 0.92f * k, y = 0.2f * sinf(k * PI * 0.9f);
            m.Add(leaf(0.40f + 0.28f * k, 0.062f, 0.018f, 0xc08020, 0xffd468, 0.9f, true), TPose().Z(-PI + 0.12f + 1.15f * k * k).To({ x, y, -0.02f - 0.004f * i }));
            if (i < 10) m.Add(leaf(0.24f + 0.10f * k, 0.055f, 0.02f, 0xe0a030, 0xffe088, 0.9f, true), TPose().Z(-PI + 0.12f + 1.1f * k * k).To({ x, y + 0.02f, 0.035f }));
        }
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
