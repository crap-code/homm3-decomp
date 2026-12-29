#include "lightning.h"

#include <math.h>

#include <algorithm>
#include <cmath>

// -spread to spread.
float TLightning::Aside(float spread)
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return (static_cast<float>(m_seed & 0xffff) / 32767.5f - 1) * spread;
}

void TLightning::Split(TPath& path, i32 first, i32 last, float spread)
{
    if (last - first < 2)
        return;
    const i32 middle = (first + last) / 2;
    const float dx = path.x[last] - path.x[first];
    const float dy = path.y[last] - path.y[first];
    const float length = sqrtf(dx * dx + dy * dy) + 0.001f;
    const float aside = Aside(spread);
    path.x[middle] = (path.x[first] + path.x[last]) / 2 - dy / length * aside;
    path.y[middle] = (path.y[first] + path.y[last]) / 2 + dx / length * aside;
    Split(path, first, middle, spread * 0.5f);
    Split(path, middle, last, spread * 0.5f);
}

void TLightning::Make(float fromX, float fromY, float toX, float toY, float spread, u32 seed)
{
    m_seed = seed * 2654435761u + 1;
    if (!m_seed)
        m_seed = 1;
    TPath& trunk = m_path[0];
    trunk.count = POINTS;
    trunk.leaves = 0;
    trunk.width = 1;
    trunk.x[0] = fromX;
    trunk.y[0] = fromY;
    trunk.x[POINTS - 1] = toX;
    trunk.y[POINTS - 1] = toY;
    Split(trunk, 0, POINTS - 1, spread);

    const float dx = toX - fromX;
    const float dy = toY - fromY;
    const i32 branches = 2 + static_cast<i32>((Aside(1) + 1) * 1.49f);
    m_paths = 1 + branches;
    for (i32 i = 0; i < branches; ++i) {
        TPath& branch = m_path[1 + i];
        const float part = 0.15f + 0.6f * (static_cast<float>(i) + (Aside(1) + 1) / 2)
            / static_cast<float>(branches);
        const i32 at = static_cast<i32>(part * (POINTS - 1));
        const float turn = (Aside(1) > 0 ? 1.0f : -1.0f) * (0.45f + (Aside(1) + 1) * 0.2f);
        const float length = 0.24f + Aside(0.1f);
        const float c = cosf(turn) * length;
        const float s = sinf(turn) * length;
        branch.count = (POINTS - 1) / 4 + 1;
        branch.leaves = part;
        branch.width = 0.45f;
        branch.x[0] = trunk.x[at];
        branch.y[0] = trunk.y[at];
        branch.x[branch.count - 1] = trunk.x[at] + dx * c - dy * s;
        branch.y[branch.count - 1] = trunk.y[at] + dx * s + dy * c;
        Split(branch, 0, branch.count - 1, spread * 0.4f);
    }
}

void TLightning::Draw(TLightBatch& batch, float alpha, float grown, float shiftX,
                      float shiftY) const
{
    static const struct {
        float width;
        u32 rgb;
        float alpha;
        // Takes every such point: a wide line would fold at the small turns.
        i32 step;
    } layers[] = {
        { 30, 0x6a3cff, 0.4f, 16 }, { 11, 0x46c8ff, 0.65f, 4 }, { 3.4f, 0xffffff, 1, 1 }
    };
    float x[POINTS];
    float y[POINTS];
    batch.Use(LIGHT_LINE, platform::overlayAdds);
    for (const auto& layer : layers) {
        for (i32 i = 0; i < m_paths; ++i) {
            const TPath& path = m_path[i];
            const float reach = i ? (grown - path.leaves) / 0.25f : grown;
            const i32 count = std::min(path.count,
                static_cast<i32>(static_cast<float>(path.count) * reach + 0.5f));
            const i32 step = i ? std::max(1, layer.step / 4) : layer.step;
            i32 taken = 0;
            for (i32 k = 0; k < count;
                 k = k + step < count || k == count - 1 ? k + step : count - 1) {
                x[taken] = path.x[k] + shiftX;
                y[taken++] = path.y[k] + shiftY;
            }
            batch.Strip(x, y, taken, layer.width * path.width, i ? 0.3f : 0.8f,
                        lightColor(layer.rgb, layer.alpha * alpha * (i ? 0.75f : 1)));
        }
    }
}
