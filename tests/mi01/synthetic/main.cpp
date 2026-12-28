#include "analysis/BpmAnalyzer.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace
{
constexpr double pi = 3.14159265358979323846;

struct Case
{
    const char* id;
    double bpm;
    double sampleRate;
    double firstDownbeat;
    double swing;
    double kickAccent;
};

void addTone(std::vector<float>& audio, int start, double sampleRate, double frequency,
             double duration, float amplitude, double decay)
{
    const int count = std::min(static_cast<int>(duration * sampleRate),
                               static_cast<int>(audio.size()) - start);
    for (int i = 0; i < count; ++i)
    {
        const double t = static_cast<double>(i) / sampleRate;
        const double envelope = std::exp(-t / decay);
        audio[static_cast<size_t>(start + i)] += amplitude * static_cast<float>(
            envelope * std::sin(2.0 * pi * frequency * t));
    }
}

void addKick(std::vector<float>& audio, int start, double sampleRate, float amplitude)
{
    addTone(audio, start, sampleRate, 57.0, 0.16, amplitude, 0.052);
    // A short broadband-like deterministic click gives the onset detector a clear edge.
    const int click = std::min(static_cast<int>(0.012 * sampleRate),
                               static_cast<int>(audio.size()) - start);
    for (int i = 0; i < click; ++i)
    {
        const float sign = (i % 2 == 0) ? 1.0f : -1.0f;
        audio[static_cast<size_t>(start + i)] += sign * amplitude * 0.16f *
            std::exp(-static_cast<float>(i) / (0.0018f * static_cast<float>(sampleRate)));
    }
}

std::vector<float> render(const Case& c)
{
    const double beat = 60.0 / c.bpm;
    const int bars = 20;
    const double duration = c.firstDownbeat + bars * 4.0 * beat + 2.0;
    const size_t frames = static_cast<size_t>(std::ceil(duration * c.sampleRate));
    std::vector<float> mono(frames, 0.0f);

    for (int bar = 0; bar < bars; ++bar)
    {
        for (int b = 0; b < 4; ++b)
        {
            const double time = c.firstDownbeat + (bar * 4 + b) * beat;
            const int frame = static_cast<int>(std::llround(time * c.sampleRate));
            const float accent = (b == 0) ? static_cast<float>(c.kickAccent) : 0.56f;
            addKick(mono, frame, c.sampleRate, accent);
            if (b == 1 || b == 3)
                addTone(mono, frame + static_cast<int>(0.035 * c.sampleRate),
                        c.sampleRate, 185.0, 0.10, 0.12f, 0.025);
        }
        // Off-beat hats and a deterministic swung subdivision challenge beat-vs-subdivision selection.
        for (int eighth = 0; eighth < 8; ++eighth)
        {
            if (eighth % 2 == 0) continue;
            const double swingDelay = (eighth == 3 || eighth == 7) ? c.swing : 0.0;
            const double time = c.firstDownbeat + bar * 4.0 * beat +
                (eighth * 0.5 * beat) + swingDelay * beat;
            const int frame = static_cast<int>(std::llround(time * c.sampleRate));
            if (frame >= 0 && frame < static_cast<int>(mono.size()))
                addTone(mono, frame, c.sampleRate, 7600.0, 0.018, 0.035f, 0.004);
        }
    }

    float peak = 0.0f;
    for (float sample : mono) peak = std::max(peak, std::abs(sample));
    if (peak > 0.0f)
        for (float& sample : mono) sample *= 0.85f / peak;
    return mono;
}

double circularError(double actual, double expected, double period)
{
    double delta = std::fmod(actual - expected, period);
    if (delta > period * 0.5) delta -= period;
    if (delta < -period * 0.5) delta += period;
    return std::abs(delta);
}
}

int main()
{
    const std::vector<Case> cases = {
        {"tempo_85_sr44100", 85.0, 44100.0, 0.73, 0.025, 1.45},
        {"tempo_100_sr48000", 100.0, 48000.0, 1.17, 0.018, 1.55},
        {"tempo_120_sr44100", 120.0, 44100.0, 0.41, 0.030, 1.40},
        {"tempo_137_sr48000", 137.0, 48000.0, 0.89, 0.022, 1.60},
        {"tempo_160_sr32000", 160.0, 32000.0, 1.31, 0.015, 1.50},
        {"tempo_174_sr44100", 174.0, 44100.0, 0.57, 0.028, 1.45}
    };

    int failures = 0;
    std::cout << std::setprecision(8);
    for (const auto& c : cases)
    {
        auto audio = render(c);
        auto result = choom::BpmAnalyzer::analyse(audio.data(), audio.data(),
            static_cast<juce::int64>(audio.size()), c.sampleRate);
        const double expectedPeriod = 60.0 / c.bpm;
        const double bpmError = result.valid ? std::abs(result.bpm - c.bpm) : 1.0e9;
        const double phaseError = result.valid
            ? circularError(result.gridOffsetSec, c.firstDownbeat, 4.0 * expectedPeriod)
            : 1.0e9;
        const bool bpmPass = result.valid && bpmError <= 1.0;
        const bool phasePass = result.valid && phaseError <= 0.12;
        const bool pass = bpmPass && phasePass;
        if (!pass) ++failures;
        std::cout << "{\"case\":\"" << c.id << "\",\"valid\":"
                  << (result.valid ? "true" : "false")
                  << ",\"expected_bpm\":" << c.bpm
                  << ",\"actual_bpm\":" << result.bpm
                  << ",\"bpm_error\":" << bpmError
                  << ",\"expected_downbeat_sec\":" << c.firstDownbeat
                  << ",\"actual_grid_offset_sec\":" << result.gridOffsetSec
                  << ",\"downbeat_phase_error_sec\":" << phaseError
                  << ",\"confidence_score\":" << result.confidence
                  << ",\"pass\":" << (pass ? "true" : "false") << "}\n";
    }
    std::cout << "{\"summary\":{\"cases\":" << cases.size()
              << ",\"failures\":" << failures
              << ",\"status\":\"" << (failures == 0 ? "PASS" : "FAIL") << "\"}}\n";
    return failures == 0 ? 0 : 1;
}
