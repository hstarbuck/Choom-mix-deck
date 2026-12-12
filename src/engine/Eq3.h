#pragma once
#include "Common.h"

namespace choom
{
/** Knob (0..1, 0.5 = flat) -> linear gain. Below ~2 % the band is killed; full CW = +6 dB; full CCW (before kill) = -26 dB. */
inline float eqKnobToGain (float n, bool kill) noexcept
{
    if (kill || n < 0.02f) return 0.0f;
    if (n < 0.5f) return dbToGain (-26.0f * (1.0f - n / 0.5f));
    return dbToGain (6.0f * (n - 0.5f) / 0.5f);
}

/** Three-band isolator-style EQ built on Linkwitz-Riley 4th-order crossovers (flat when all gains are unity).
    Band gains are ramped per sample so there are no zipper noises or jumps. */
class Eq3
{
public:
    void prepare (double sr)
    {
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) kMaxBlock, 2 };
        f1.prepare (spec); f2.prepare (spec); f2ap.prepare (spec);
        for (auto* f : { &f1, &f2, &f2ap }) f->setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        for (auto& s : sm) s.reset (sr, 0.008);
        setCrossovers (250.0f, 2500.0f);
        for (auto& s : sm) s.setCurrentAndTargetValue (1.0f);
        reset();
    }
    void reset() { f1.reset(); f2.reset(); f2ap.reset(); }
    void setCrossovers (float lowHz, float highHz)
    {
        if (lowHz != curLo)  { curLo = lowHz;  f1.setCutoffFrequency (lowHz); }
        if (highHz != curHi) { curHi = highHz; f2.setCutoffFrequency (highHz); f2ap.setCutoffFrequency (highHz); }
    }
    void setGains (float lo, float mid, float hi) { sm[0].setTargetValue (lo); sm[1].setTargetValue (mid); sm[2].setTargetValue (hi); }

    void process (float* L, float* R, int n)
    {
        float* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            const float gl = sm[0].getNextValue(), gm = sm[1].getNextValue(), gh = sm[2].getNextValue();
            for (int c = 0; c < 2; ++c)
            {
                float lo1, hi1, mid, high, a, b;
                f1.processSample (c, ch[c][i], lo1, hi1);
                f2.processSample (c, hi1, mid, high);
                f2ap.processSample (c, lo1, a, b);       // phase-align the low band with the upper split
                ch[c][i] = (a + b) * gl + mid * gm + high * gh;
            }
        }
    }
private:
    juce::dsp::LinkwitzRileyFilter<float> f1, f2, f2ap;
    juce::SmoothedValue<float> sm[3];
    float curLo = -1, curHi = -1;
};

/** Bipolar DJ filter: left of centre = low-pass sweep (20 kHz -> 40 Hz), right = high-pass sweep (20 Hz -> 8 kHz). */
class DjFilter
{
public:
    void prepare (double sr)
    {
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) kMaxBlock, 2 };
        lp.prepare (spec); hp.prepare (spec);
        lp.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        hp.setType (juce::dsp::StateVariableTPTFilterType::highpass);
        smooth.reset (sr, 0.01); smooth.setCurrentAndTargetValue (0.5f);
        lp.reset(); hp.reset();
    }
    void setResonance (float q) { lp.setResonance (q); hp.setResonance (q); }
    void setPosition (float v) { smooth.setTargetValue (v); }
    void process (float* L, float* R, int n)
    {
        float* ch[2] = { L, R };
        int i = 0;
        while (i < n)
        {
            const int m = std::min (16, n - i);
            const float v = smooth.skip (m);
            const float d = v - 0.5f;
            if (std::abs (d) < 0.012f) { if (! bypassed) { lp.reset(); hp.reset(); bypassed = true; } i += m; continue; }   // dead-zone bypass
            bypassed = false;
            if (d < 0) lp.setCutoffFrequency (20000.0f * std::pow (40.0f / 20000.0f, -d / 0.5f));
            else       hp.setCutoffFrequency (20.0f * std::pow (8000.0f / 20.0f, d / 0.5f));
            for (int k = 0; k < m; ++k, ++i)
                for (int c = 0; c < 2; ++c)
                    ch[c][i] = d < 0 ? lp.processSample (c, ch[c][i]) : hp.processSample (c, ch[c][i]);
        }
    }
private:
    juce::dsp::StateVariableTPTFilter<float> lp, hp;
    juce::SmoothedValue<float> smooth;
    bool bypassed = true;
};
}
