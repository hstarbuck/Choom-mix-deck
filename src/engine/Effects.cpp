#include "Effects.h"

namespace choom
{
namespace
{
float reverbWetTrimDb (float room, float damping) noexcept
{
    // Measured stationary-noise wet-only level compensation, in dB, at
    // room/damping control values 0, 0.33, 0.66 and 1.0. Bilinear interpolation
    // keeps the compensation smooth between the calibration points.
    static constexpr float trimDb[4][4] =
    {
        { 4.11f, 2.86f, 2.13f, 1.56f },
        { 5.48f, 3.72f, 2.77f, 2.06f },
        { 7.70f, 4.99f, 3.76f, 2.85f },
        { 13.09f, 7.79f, 6.10f, 4.85f }
    };
    const float x = clampv (room, 0.0f, 1.0f) * 3.0f;
    const float y = clampv (damping, 0.0f, 1.0f) * 3.0f;
    const int x0 = std::min (2, (int) x), y0 = std::min (2, (int) y);
    const float tx = x - (float) x0, ty = y - (float) y0;
    const float low = trimDb[x0][y0] + (trimDb[x0 + 1][y0] - trimDb[x0][y0]) * tx;
    const float high = trimDb[x0][y0 + 1] + (trimDb[x0 + 1][y0 + 1] - trimDb[x0][y0 + 1]) * tx;
    return low + (high - low) * ty;
}
}
const double kBeatDivisions[7] = { 0.125, 0.25, 0.5, 0.75, 1.0, 2.0, 4.0 };
const char*  kBeatDivNames[7]  = { "1/8", "1/4", "1/2", "3/4", "1", "2", "4" };
const char* fxName (int t)
{
    static const char* n[] = { "OFF", "HPF", "LPF", "ECHO", "DELAY", "REVERB", "FLANGER", "PHASER", "CHORUS", "BEAT REPEAT", "NOISE" };
    return n[clampv (t, 0, (int) FxType::Count - 1)];
}

void EffectProcessor::prepare (double sampleRate)
{
    sr = sampleRate;
    const int maxDelay = (int) (sr * 4.2);
    for (auto& d : dl) d.init (maxDelay);
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) kMaxBlock, 1 };
    for (auto& f : svf) { f.prepare (spec); }
    reverb.setSampleRate (sr);
    mixSm.reset (sr, 0.02); mixSm.setCurrentAndTargetValue (0.0f);
    recSize = (int) (sr * 4.2);
    for (int c = 0; c < 2; ++c) { rec[c].assign ((size_t) recSize, 0.0f); rep[c].assign ((size_t) recSize, 0.0f); }
    reset();
}

void EffectProcessor::reset()
{
    for (auto& d : dl) d.clear();
    for (auto& f : svf) f.reset();
    reverb.reset();
    for (auto& a : apZ) for (auto& z : a) z = 0;
    fbLp[0] = fbLp[1] = 0; noiseBp[0] = noiseBp[1] = 0;
    // Invalidate the large capture/repeat rings logically. Their samples are
    // overwritten before becoming readable; clearing seconds of audio here would
    // make an effect-type change an unbounded operation on the audio callback.
    recW = 0; recValid = 0; repActive = false; repLen = 0; repPos = 0; lastOn = false; lfo = 0;
    delaySmooth = 0.0f;
}

void EffectProcessor::process (float* L, float* R, int n, const FxSnapshot& s)
{
    if (s.type != lastType) { reset(); lastType = s.type; mixSm.setCurrentAndTargetValue (0.0f); }
    const bool active = s.on && s.type != FxType::None;
    mixSm.setTargetValue (active ? s.mix : 0.0f);
    float* ch[2] = { L, R };
    const float p1t = s.p1, p2t = s.p2;
    const float p1Step = (p1t - p1Cur) / (float) std::max (1, n), p2Step = (p2t - p2Cur) / (float) std::max (1, n);
    const double beatSec = clampv (s.beatSec, 0.15, 2.0);
    const double div = kBeatDivisions[clampv (s.div, 0, 6)];
    const double syncSec = clampv (beatSec * div, 0.004, 4.0);

    if (s.type == FxType::BeatRepeat)
    {
        const int len = clampv ((int) (syncSec * sr), 64, recSize - 1);
        const bool trig = active && ! lastOn;
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c) rec[c][(size_t) recW] = ch[c][i];
            const int historyValid = recValid;
            if (trig && i == 0)
            {
                const int missing = len - std::min (len, historyValid);
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < len; ++k)
                        rep[c][(size_t) k] = k < missing ? 0.0f
                            : rec[c][(size_t) ((recW - len + k + recSize * 2) % recSize)];
                repLen = len; repPos = 0; repActive = true;
            }
            if (recValid < recSize) ++recValid;
            recW = (recW + 1) % recSize;
            const float m = mixSm.getNextValue();
            if (repActive && repLen > 0)
            {
                const int xf = std::min (96, repLen / 4);
                const int ip = (int) repPos;
                for (int c = 0; c < 2; ++c)
                {
                    float w = rep[c][(size_t) ip];
                    if (ip < xf)            w *= 0.5f + 0.5f * (float) ip / (float) xf;                 // short fade-in/out at the loop seam
                    if (ip >= repLen - xf)  w *= 0.5f + 0.5f * (float) (repLen - ip) / (float) xf;
                    ch[c][i] = ch[c][i] * (1.0f - m) + w * m;
                }
                if (++repPos >= repLen) repPos = 0;
            }
        }
        lastOn = active;
        p1Cur = p1t; p2Cur = p2t;
        return;
    }

    for (int i = 0; i < n; ++i)
    {
        p1Cur += p1Step; p2Cur += p2Step;
        const float m = mixSm.getNextValue();
        mixRamp[(size_t) i] = m;
        float in[2] = { ch[0][i], ch[1][i] }, out[2] = { in[0], in[1] };
        switch (s.type)
        {
            case FxType::None: break;
            case FxType::HPF: case FxType::LPF:
            {
                const bool hp = s.type == FxType::HPF;
                if ((i & 15) == 0)
                {
                    const float cf = hp ? 20.0f * std::pow (10000.0f / 20.0f, p1Cur) : 20000.0f * std::pow (60.0f / 20000.0f, p1Cur);
                    for (auto& f : svf) { f.setType (hp ? juce::dsp::StateVariableTPTFilterType::highpass : juce::dsp::StateVariableTPTFilterType::lowpass); f.setCutoffFrequency (cf); f.setResonance (0.7f + p2Cur * 7.0f); }
                }
                for (int c = 0; c < 2; ++c) { const float w = svf[c].processSample (0, in[c]); out[c] = in[c] * (1.0f - m) + w * m; }
                break;
            }
            case FxType::Echo: case FxType::Delay:
            {
                const bool echo = s.type == FxType::Echo;
                const double tSec = s.sync ? syncSec : (0.02 + (double) p2Cur * 1.2);
                const float tgt = (float) (tSec * sr);
                delaySmooth += 0.0006f * (tgt - delaySmooth);                // glide: tape-style pitch sweep when time changes
                if (std::abs (delaySmooth - tgt) < 1.0f) delaySmooth = tgt;
                const float fb = p1Cur * 0.92f;
                const float d0 = dl[0].read (delaySmooth), d1 = dl[1].read (delaySmooth);
                float f0 = echo ? d1 : d0, f1 = echo ? d0 : d1;               // echo = ping-pong
                if (echo) { fbLp[0] += 0.35f * (f0 - fbLp[0]); fbLp[1] += 0.35f * (f1 - fbLp[1]); f0 = std::tanh (fbLp[0]); f1 = std::tanh (fbLp[1]); }
                dl[0].push (in[0] + f0 * fb); dl[1].push (in[1] + f1 * fb);
                out[0] = in[0] + d0 * m; out[1] = in[1] + d1 * m;
                break;
            }
            case FxType::Reverb:
                break;      // handled block-wise below
            case FxType::Flanger: case FxType::Chorus:
            {
                const bool fl = s.type == FxType::Flanger;
                const double rate = s.sync ? 1.0 / (syncSec * (fl ? 8.0 : 4.0)) : (fl ? 0.05 + (double) p2Cur * (double) p2Cur * 6.0 : 0.2 + (double) p2Cur * 2.0);
                lfo += rate / sr; if (lfo >= 1.0) lfo -= 1.0;
                for (int c = 0; c < 2; ++c)
                {
                    const double ph = lfo + (c ? 0.25 : 0.0);
                    float w;
                    if (fl)
                    {
                        const double dly = (0.0004 + 0.0035 * (0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * ph))) * sr;
                        w = dl[c].read (dly);
                        dl[c].push (in[c] + w * (p1Cur * 1.8f - 0.9f) * 0.9f);
                        out[c] = in[c] + w * m;
                    }
                    else
                    {
                        float acc = 0;
                        for (int v = 0; v < 3; ++v)
                        {
                            const double dly = (0.016 + 0.006 * p1Cur * std::sin (juce::MathConstants<double>::twoPi * (ph + v / 3.0)) + 0.002 * v) * sr;
                            acc += dl[c].read (dly);
                        }
                        dl[c].push (in[c]);
                        out[c] = in[c] + acc * (1.0f / 3.0f) * 0.9f * m;
                    }
                }
                break;
            }
            case FxType::Phaser:
            {
                const double rate = s.sync ? 1.0 / (syncSec * 8.0) : 0.05 + (double) p2Cur * (double) p2Cur * 4.0;
                lfo += rate / sr; if (lfo >= 1.0) lfo -= 1.0;
                for (int c = 0; c < 2; ++c)
                {
                    const double ph = lfo + (c ? 0.15 : 0.0);
                    const double fc = 250.0 * std::pow (16.0, 0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * ph));   // 250 Hz .. 4 kHz
                    const float t = (float) std::tan (juce::MathConstants<double>::pi * fc / sr);
                    const float a = (t - 1.0f) / (t + 1.0f);
                    float x = in[c] + fbLp[c] * (p1Cur * 0.85f);
                    for (int k = 0; k < 6; ++k) { const float y = a * x + apZ[c][k]; apZ[c][k] = x - a * y; x = y; }
                    fbLp[c] = x;
                    out[c] = in[c] * (1.0f - 0.5f * m) + x * 0.5f * m;
                }
                break;
            }
            case FxType::Noise:
            {
                if ((i & 15) == 0) { const float cf = 200.0f * std::pow (60.0f, p1Cur); for (auto& f : svf) { f.setType (juce::dsp::StateVariableTPTFilterType::bandpass); f.setCutoffFrequency (cf); f.setResonance (0.5f + p2Cur * 6.0f); } }
                for (int c = 0; c < 2; ++c) { const float nz = rng.nextFloat() * 2.0f - 1.0f; out[c] = in[c] + svf[c].processSample (0, nz) * 0.9f * m; }
                break;
            }
            default: break;
        }
        ch[0][i] = out[0]; ch[1][i] = out[1];
    }
    if (s.type == FxType::Reverb)
    {
        juce::Reverb::Parameters rp;
        rp.roomSize = 0.3f + 0.69f * p1Cur; rp.damping = p2Cur; rp.wetLevel = 1.0f; rp.dryLevel = 0.0f; rp.width = 1.0f; rp.freezeMode = 0.0f;
        reverb.setParameters (rp);
        float wetL[kMaxBlock], wetR[kMaxBlock];
        std::memcpy (wetL, L, sizeof (float) * (size_t) n); std::memcpy (wetR, R, sizeof (float) * (size_t) n);
        reverb.processStereo (wetL, wetR, n);
        // The reverb processor is configured wet-only. Normalise its measured
        // room/damping-dependent output level before the per-sample dry/wet mix.
        const float wetGain = dbToGain (-reverbWetTrimDb (p1Cur, p2Cur));
        for (int i = 0; i < n; ++i)
        {
            const float m = mixRamp[(size_t) i];
            L[i] = L[i] * (1.0f - m) + wetL[i] * wetGain * m;
            R[i] = R[i] * (1.0f - m) + wetR[i] * wetGain * m;
        }
    }
    lastOn = active; p1Cur = p1t; p2Cur = p2t;
}
}
