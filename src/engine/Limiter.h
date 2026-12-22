#pragma once
#include "Common.h"

namespace choom
{
/** Transparent look-ahead brick-wall peak limiter (no make-up gain, allocation-free).
    Gain = release-smoothed window-minimum of per-sample required gain, averaged over the look-ahead length, so the output
    never exceeds the ceiling and below the ceiling the gain is exactly 1.  Latency = look-ahead (about 1.5 ms). */
class PeakLimiter
{
public:
    void prepare (double sr, float ceilingDb = -1.0f, float releaseMs = 120.0f)
    {
        n = clampv ((int) std::lround (0.0015 * sr), 8, kMax - 1);
        ceiling = dbToGain (ceilingDb);
        relCoef = 1.0f - std::exp (-1.0f / (releaseMs * 0.001f * (float) sr));
        reset();
    }
    void reset()
    {
        dl.fill (0.0f); dr.fill (0.0f); gt.fill (1.0f); box.fill (1.0f);
        w = 0; gRel = 1.0f; sum = (double) (n + 1); minGain.store (1.0f);
    }
    int latencySamples() const noexcept { return n; }
    void process (float* L, float* R, int count) noexcept
    {
        float lowest = 1.0f;
        for (int i = 0; i < count; ++i)
        {
            dl[(size_t) w] = L[i]; dr[(size_t) w] = R[i];
            const float peak = std::max (std::abs (L[i]), std::abs (R[i]));
            gt[(size_t) w] = peak > ceiling ? ceiling / peak : 1.0f;
            float m = 1.0f;
            for (int k = 0; k <= n; ++k) m = std::min (m, gt[(size_t) ((w - k) & kMask)]);
            gRel = m < gRel ? m : gRel + (1.0f - gRel) * relCoef;
            sum += gRel - box[(size_t) ((w - (n + 1)) & kMask)]; box[(size_t) w] = gRel;
            const float g = std::min (1.0f, (float) (sum / (double) (n + 1)));
            const int r = (w - n) & kMask;
            L[i] = dl[(size_t) r] * g; R[i] = dr[(size_t) r] * g;
            lowest = std::min (lowest, g);
            w = (w + 1) & kMask;
        }
        minGain.store (std::min (minGain.load(), lowest));
    }
    std::atomic<float> minGain { 1.0f };      // lowest gain since last read (UI resets with exchange(1))
private:
    static constexpr int kMax = 1024, kMask = kMax - 1;
    std::array<float, kMax> dl {}, dr {}, gt {}, box {};
    int n = 72, w = 0; float ceiling = 0.89f, relCoef = 0.001f, gRel = 1.0f;
    double sum = 73.0;
};
}
