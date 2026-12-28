#ifndef HOMM3_SMOOTHSTEP_H
#define HOMM3_SMOOTHSTEP_H

#include "additions.h"
#include "fixed_ints.h"
#include "kbwin.h"

// The pictures between two of the original's in a battle, with smooth movement
// on. The original shows a position and waits until the next is due. This wait
// is filled with pictures on the way there, so nothing takes longer:
//
//     original  |0-----------|1-----------|2---
//     here      |0--|--|--|--|1--|--|--|--|2---
//
//     while (steps.Next()) draw(from + steps.Of(way));
//
// Without smooth movement, or in the last step of a way, there are none.
class SmoothStep {
public:
    // The next position is due at end, after so many milliseconds.
    SmoothStep(u32 end, i32 period)
        : m_end(end), m_period(period), m_part(0) {}

    // Waits for the next picture. False once it would come too late.
    bool Next()
    {
        const i32 SHORTEST = 8;  // milliseconds: a display of 120 Hz
        if (!gAdditions.smoothBattle || m_period <= 0)
            return false;
        GameTime::DelayTil(GameTime::Get() + SHORTEST);
        const i32 left = static_cast<i32>(m_end - GameTime::Get());
        if (left < SHORTEST / 2 || left > m_period)
            return false;
        m_part = (m_period - left) * WHOLE / m_period;
        return true;
    }

    // How far the picture is on its way, of WHOLE.
    enum { WHOLE = 256 };
    i32 Part() const { return m_part; }
    i32 Of(i32 way) const { return way * m_part / WHOLE; }

private:
    u32 m_end;
    i32 m_period;
    i32 m_part;
};

#endif
