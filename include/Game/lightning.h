#ifndef HOMM3_LIGHTNING_H
#define HOMM3_LIGHTNING_H

#include "lightbatch.h"

// A bolt between two places: the middle of each piece is moved aside, by half
// as much at every depth, and two to four thinner branches leave the trunk.
//
//     from -----------------  depth 0
//           `-.       .-'     1
//        .-'   `-.-'`-'       2 ...            to
//
// The same seed gives the same bolt. The points stay in the object.
class TLightning {
public:
    TLightning() : m_paths(0) {}

    void Make(float fromX, float fromY, float toX, float toY, float spread, u32 seed);
    // Adds light: a wide violet halo, a cyan one and the white core. grown is
    // how much of the way it has come.
    void Draw(TLightBatch& batch, float alpha, float grown, float shiftX, float shiftY) const;

private:
    enum { DEPTH = 6, POINTS = (1 << DEPTH) + 1, PATHS = 5 };
    struct TPath {
        i32 count;
        float leaves;  // where on the trunk it begins
        float width;
        float x[POINTS];
        float y[POINTS];
    };

    float Aside(float spread);
    void Split(TPath& path, i32 first, i32 last, float spread);

    u32 m_seed;
    i32 m_paths;
    TPath m_path[PATHS];
};

#endif
