#ifndef HOMM3_SPELLFORMS_H
#define HOMM3_SPELLFORMS_H

#include <math.h>
#include <functional>
#include <vector>
#include "lightbatch.h"

// The solid things of the spells (spellcharms.h): shields, swords, a horseshoe, a
// skull. Each is a small mesh that the game makes itself, once, when a spell first
// needs it. x is to the right, y up and z toward the player; most are 1 in size.
struct V3 {
    // The game reckons in double where it is told float (-ffp-eval-method), and a
    // list in braces does not round by itself.
    V3() : x(0), y(0), z(0) {}
    V3(double toRight, double up, double near)
        : x(static_cast<float>(toRight)), y(static_cast<float>(up)), z(static_cast<float>(near)) {}
    float x, y, z;
};
inline V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V3 operator*(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline V3 unit(V3 a) { const float l = sqrtf(dot(a, a)); return l > 1e-6f ? a * (1 / l) : V3{ 0, 1, 0 }; }

// Turned, then sized, then moved.
struct TPose {
    V3 a = { 1, 0, 0 }, b = { 0, 1, 0 }, c = { 0, 0, 1 }, at = { 0, 0, 0 };
    V3 Turn(V3 p) const { return a * p.x + b * p.y + c * p.z; }
    V3 Place(V3 p) const { return Turn(p) + at; }
    TPose& X(float r); TPose& Y(float r); TPose& Z(float r);
    TPose& Size(float k) { a = a * k; b = b * k; c = c * k; return *this; }
    TPose& Size3(float x, float y, float z) { a = a * x; b = b * y; c = c * z; return *this; }
    TPose& To(V3 p) { at = at + p; return *this; }
};

struct TForm {
    struct TCorner { V3 at, normal; u32 rgb; float metal; };
    struct TSide { i32 corner[3]; i32 next[3]; };
    std::vector<TCorner> corners;
    std::vector<TSide> sides;
    void Join();                // finds which sides meet, after all are there
    void Add(const TForm& other, const TPose& pose);
    void Flat();                // a hard edge between all sides
    void Paint(const std::function<u32(V3, V3)>& color);
};

struct TSpot { V3 at, inside; };
// A sheet bent into any shape. Its bright side looks away from "inside".
TForm sheet(i32 across, i32 down, bool closed, const std::function<TSpot(float, float)>& shape,
            const std::function<u32(float, float)>& color, float metal);
TForm lathe(const std::vector<V3>& radiusHeight, i32 around, u32 rgb, float metal);
TForm tube(const std::vector<V3>& way, float thick, float thin, i32 around, u32 rgb, float metal);
TForm ball(i32 around, i32 down, u32 rgb, float metal);

const TForm& shieldForm(i32 kind);   // 0 blue, 1 air, 2 fire; the slayer's: 3 left half, 4 right half, 5 whole
const TForm& buckler();
const TForm& sword();
const TForm& horseshoe(bool gold);
const TForm& eagleBody();
const TForm& eagleWing();
const TForm& eagleHand();           // it bends against the wing at this place
const V3 EAGLE_WRIST = { 0.34f, 0.03f, 0 };
const TForm& chalice();
const TForm& skull();
const TForm& jaw();
const TForm& mace();
const TForm& hourglass();
const TForm& glassBulbs();
const TForm& flask();
const TForm& ringForm();
const TForm& plate();
const TForm& rock(i32 which);
const TForm& cloak();
const TForm& ballForm();
const TForm& link();
const TForm& minePlate();
const TForm& clot();
const TForm& spike();

u32 blendRgb(u32 a, u32 b, float share);
u32 scaleRgb(u32 a, float k);
#endif
