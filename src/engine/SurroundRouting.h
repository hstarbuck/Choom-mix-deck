#pragma once
#include <algorithm>

namespace choom
{
// Windows/WAVEFORMATEXTENSIBLE 7.1 channel order:
// FL, FR, FC, LFE, BL, BR, SL, SR.
enum class MasterOutputLayout : int { Stereo = 0, Surround51 = 1, Surround71 = 2 };

inline int masterOutputChannelCount (MasterOutputLayout layout) noexcept
{
    return layout == MasterOutputLayout::Surround71 ? 8
         : layout == MasterOutputLayout::Surround51 ? 6 : 2;
}

// Stereo programme speaker-fill. Front L/R remain discrete; centre receives
// a mono sum, LFE a low-passed mono feed, and both rear/side pairs receive
// attenuated left/right ambience. No allocation or locks: safe in audio callback.
inline void encodeStereoSpeakerFill (float left, float right, MasterOutputLayout layout,
                                    float& lfeState, float lfeAlpha, float* out) noexcept
{
    out[0] = left;
    out[1] = right;
    if (layout == MasterOutputLayout::Stereo) return;

    const float mono = 0.5f * (left + right);
    lfeState += lfeAlpha * (mono - lfeState);
    out[2] = mono * 0.70710678f;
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
