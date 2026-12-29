#ifndef HOMM3_PARTICLES_H
#define HOMM3_PARTICLES_H

#include "lightbatch.h"

enum EParticle {
    PARTICLE_EMBER,     // rises, flickers, goes out
    PARTICLE_SPARK,     // flies off and falls, drawn as a streak
    PARTICLE_SNOW,
    PARTICLE_DUST,      // motes in the light
    PARTICLE_FIREFLY,
    PARTICLE_ASH,
    PARTICLE_SMOKE,
    PARTICLE_GLINT      // stands still and flashes once
};

// A fixed number of particles that are used again and again. Nothing is
// allocated after the start; a full pool takes no more.
class TParticles {
public:
    enum { CAPACITY = 512 };

    TParticles() : m_count(0) {}

    void Clear() { m_count = 0; }
    i32 Count() const { return m_count; }
    // depth is how much of a shake or a scroll it follows.
    void Add(EParticle kind, float x, float y, float vx, float vy, float size, u32 rgb,
             float alpha, float life, float depth = 1);
    void Burst(EParticle kind, i32 count, float x, float y, float speed, float size, u32 rgb,
               float alpha, float life, float depth = 1);
    void Update(float seconds);
    // The place they are at moved.
    void Move(float x, float y);
    void Draw(TLightBatch& batch, float shiftX, float shiftY, float strength) const;

private:
    struct TParticle {
        EParticle kind;
        u32 rgb;
        float x, y, vx, vy;
        float size, alpha;
        float age, life;  // seconds
        float phase;
        float depth;
    };
    void DrawKind(TLightBatch& batch, bool smoke, float shiftX, float shiftY,
                  float strength) const;

    i32 m_count;
    TParticle m_particles[CAPACITY];
};

#endif
