#include "particles.h"

#include <math.h>

#include "atmosphere.h"

void TParticles::Add(EParticle kind, float x, float y, float vx, float vy, float size, u32 rgb,
                     float alpha, float life, float depth)
{
    if (m_count >= CAPACITY || life <= 0)
        return;
    const TParticle particle = { kind, rgb, x, y, vx, vy, size, alpha, 0, life,
                                 atmosphere::Between(0, 6.28f), depth };
    m_particles[m_count++] = particle;
}

void TParticles::Burst(EParticle kind, i32 count, float x, float y, float speed, float size,
                       u32 rgb, float alpha, float life, float depth)
{
    for (i32 i = 0; i < count; ++i) {
        const float angle = atmosphere::Between(0, 6.28f);
        const float fast = speed * atmosphere::Between(0.25f, 1);
        Add(kind, x, y, cosf(angle) * fast, sinf(angle) * fast * 0.7f - speed * 0.3f,
            size * atmosphere::Between(0.6f, 1.3f), rgb, alpha,
            life * atmosphere::Between(0.5f, 1.2f), depth);
    }
}

void TParticles::Update(float seconds)
{
    for (i32 i = 0; i < m_count;) {
        TParticle& p = m_particles[i];
        p.age += seconds;
        if (p.age >= p.life) {
            p = m_particles[--m_count];
            continue;
        }
        float sway = 0;
        switch (p.kind) {
        case PARTICLE_EMBER:
            sway = 14 * sinf(p.phase + p.age * 3.1f);
            break;
        case PARTICLE_SPARK:
            p.vy += 320 * seconds;
            p.vx *= 1 - 1.5f * seconds;
            break;
        case PARTICLE_SNOW:
            sway = 9 * sinf(p.phase + p.age * 1.3f);
            break;
        case PARTICLE_ASH:
            sway = 7 * sinf(p.phase + p.age * 1.9f);
            break;
        case PARTICLE_DUST:
            sway = 4 * sinf(p.phase + p.age * 0.7f);
            break;
        case PARTICLE_FIREFLY:
            sway = 12 * sinf(p.phase + p.age * 0.9f);
            p.y += 8 * cosf(p.phase * 2 + p.age * 1.4f) * seconds;
            break;
        case PARTICLE_SMOKE:
            p.size += p.size * 0.35f * seconds;
            sway = 3 * sinf(p.phase + p.age * 0.8f);
            break;
        case PARTICLE_GLINT:
            break;
        }
        p.x += (p.vx + sway) * seconds;
        p.y += p.vy * seconds;
        ++i;
    }
}

void TParticles::Move(float x, float y)
{
    for (i32 i = 0; i < m_count; ++i) {
        m_particles[i].x += x;
        m_particles[i].y += y;
    }
}

void TParticles::Draw(TLightBatch& batch, float shiftX, float shiftY, float strength,
                      TBehind behind) const
{
    if (strength <= 0)
        return;
    DrawKind(batch, true, shiftX, shiftY, strength, behind);
    DrawKind(batch, false, shiftX, shiftY, strength, behind);
}

void TParticles::DrawKind(TLightBatch& batch, bool smoke, float shiftX, float shiftY,
                          float strength, TBehind behind) const
{
    if (smoke)
        batch.Use(LIGHT_SMOKE, platform::overlayBlends);
    else
        batch.Use(LIGHT_GLOW, platform::overlayAdds);
    for (i32 i = 0; i < m_count; ++i) {
        TParticle p = m_particles[i];
        p.alpha *= strength;
        if ((p.kind == PARTICLE_SMOKE) != smoke)
            continue;
        const float t = p.age / p.life;
        const float x = p.x + shiftX * p.depth;
        const float y = p.y + shiftY * p.depth;
        // In and out softly; what bursts begins at once.
        float shown = t < 0.15f ? t / 0.15f : (1 - t) / 0.85f;
        if (p.kind == PARTICLE_SMOKE) {
            batch.Turned(x, y, p.size, p.size, p.phase + p.age * 0.12f,
                         lightColor(p.rgb, p.alpha * shown));
            continue;
        }
        if (p.kind == PARTICLE_SPARK) {
            const float speed = sqrtf(p.vx * p.vx + p.vy * p.vy);
            batch.Turned(x, y, p.size + speed * 0.022f, p.size, atan2f(p.vy, p.vx),
                         lightColor(p.rgb, p.alpha * (1 - t)));
            continue;
        }
        if (p.kind == PARTICLE_EMBER)
            shown *= (0.75f + 0.25f * sinf(p.phase + p.age * 17))
                * (behind ? 1 - behind(x, y, p.size * 1.6f) : 1);
        else if (p.kind == PARTICLE_FIREFLY)
            shown *= 0.5f + 0.5f * sinf(p.phase + p.age * 2.6f);
        else if (p.kind == PARTICLE_DUST)
            shown *= 0.7f + 0.3f * sinf(p.phase + p.age * 1.7f);
        else if (p.kind == PARTICLE_GLINT)
            shown = sinf(t * 3.14159f);
        // A halo, and a small bright heart in it.
        batch.Glow(x, y, p.size * 2.4f, p.size * 2.4f, lightColor(p.rgb, p.alpha * shown * 0.45f));
        batch.Glow(x, y, p.size, p.size, lightColor(p.rgb | 0x404040, p.alpha * shown));
    }
}
