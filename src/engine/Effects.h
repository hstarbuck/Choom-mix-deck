#pragma once
#include "Common.h"

namespace choom
{
enum class FxType : int { None = 0, HPF, LPF, Echo, Delay, Reverb, Flanger, Phaser, Chorus, BeatRepeat, Noise, Count };
const char* fxName (int t);
extern const double kBeatDivisions[7];     // in beats: 1/8 1/4 1/2 3/4 1 2 4
extern const char*  kBeatDivNames[7];

struct FxSnapshot
{
    FxType type = FxType::None;
    bool   on = false, sync = true;
    float  mix = 0.5f, p1 = 0.5f, p2 = 0.5f;
    int    div = 2;
    double beatSec = 0.5;
};

/** A single effect instance for one stereo signal. All memory is allocated in prepare(). */
class EffectProcessor
{
public:
    void prepare (double sampleRate);
    void reset();
    void process (float* L, float* R, int n, const FxSnapshot& s);

private:
    struct Delay
    {
        std::vector<float> buf; int size = 0, w = 0, valid = 0;
        void init (int n) { buf.assign ((size_t) n, 0.0f); size = n; w = 0; valid = 0; }
        void clear() noexcept { w = 0; valid = 0; }
        void push (float x) { buf[(size_t) w] = x; if (++w >= size) w = 0; if (valid < size) ++valid; }
        float read (double d) const noexcept
        {
            if (size <= 0 || d > (double) valid) return 0.0f;
            double rp = (double) w - d; while (rp < 0) rp += size; while (rp >= size) rp -= size;
            const int i0 = (int) rp, i1 = (i0 + 1) % size; const float f = (float) (rp - i0);
            return buf[(size_t) i0] * (1.0f - f) + buf[(size_t) i1] * f;
        }
    };
    double sr = 44100.0;
    FxType lastType = FxType::None; bool lastOn = false;
    juce::SmoothedValue<float> mixSm;
    std::array<float, kMaxBlock> mixRamp {};
    // delay-based
    Delay dl[2]; float fbLp[2] = { 0, 0 }; float delaySmooth = 0.0f;
    // filters
    juce::dsp::StateVariableTPTFilter<float> svf[2];
    // reverb
    juce::Reverb reverb;
    // phaser
    float apZ[2][6] = {};
    // modulation
    double lfo = 0.0; float p1Cur = 0.5f, p2Cur = 0.5f;
    // beat repeat
    std::vector<float> rec[2], rep[2]; int recW = 0, recSize = 0, recValid = 0, repLen = 0; double repPos = 0.0; bool repActive = false;
    // noise
    juce::Random rng;
    float noiseBp[2] = { 0, 0 };
};
}
