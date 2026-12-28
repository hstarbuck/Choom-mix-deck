#pragma once
#include <algorithm>

namespace choom
{
// Windows 7.1 home-theatre channel order (WAVEFORMATEXTENSIBLE mask 0x63f):
// FL, FR, FC, LFE, BL, BR, SL, SR.
enum class MasterOutputLayout : int { Stereo = 0, Surround51 = 1, Surround71 = 2 };

inline int masterOutputChannelCount (MasterOutputLayout layout) noexcept
{
    return layout == MasterOutputLayout::Surround71 ? 8
         : layout == MasterOutputLayout::Surround51 ? 6 : 2;
}

// A conservative stereo speaker-fill matrix. Front L/R remain untouched;
// centre carries the mono sum, LFE receives a low-passed mono feed, and
// surround pairs receive attenuated left/right feeds. The caller owns the
// one-pole LFE state so this function is allocation-free and callback-safe.
inline void encodeStereoSpeakerFill (float left, float right, MasterOutputLayout layout,
                                    float& lfeState, float lfeAlpha, float* out) noexcept
{
    out[0] = left;
    out[1] = right;
    if (layout == MasterOutputLayout::Stereo)
        return;

    const float mono = 0.5f * (left + right);
    lfeState += lfeAlpha * (mono - lfeState);
    out[2] = mono;
    out[3] = 0.5f * lfeState;
    out[4] = 0.35f * left;
    out[5] = 0.35f * right;
    if (layout == MasterOutputLayout::Surround71)
    {
        out[6] = 0.35f * left;
        out[7] = 0.35f * right;
    }
}
}
