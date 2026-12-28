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
constexpr int beatsPerBar = 4;
constexpr int bars = 20;

struct Case
{
    const char* id;
    double startBpm;
    double endBpm;
    double sampleRate;
    double firstDownbeat;
    double swing;
    bool strongBeatTwo = false;
    bool missingDownbeatKick = false;
    bool syncopatedBass = false;
};

void addTone(std::vector<float>& audio, int start, double sampleRate, double frequency,
             double duration, float amplitude, double decay)
{
    if (start < 0 || start >= static_cast<int>(audio.size())) return;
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
    if (amplitude <= 0.0f) return;
    addTone(audio, start, sampleRate, 57.0, 0.16, amplitude, 0.052);
    const int click = std::min(static_cast<int>(0.012 * sampleRate),
                               static_cast<int>(audio.size()) - start);
    for (int i = 0; i < click; ++i)
    {
        const float sign = (i % 2 == 0) ? 1.0f : -1.0f;
        audio[static_cast<size_t>(start + i)] += sign * amplitude * 0.16f *
            std::exp(-static_cast<float>(i) / (0.0018f * static_cast<float>(sampleRate)));
    }
}

double periodAt(const Case& c, int beatIndex)
{
    const double t = static_cast<double>(beatIndex) / (bars * beatsPerBar - 1);
    const double bpm = c.startBpm + (c.endBpm - c.startBpm) * t;
    return 60.0 / bpm;
}

double averagePeriod(const Case& c)
{
    double total = 0.0;
    for (int i = 0; i < bars * beatsPerBar; ++i) total += periodAt(c, i);
    return total / (bars * beatsPerBar);
}

std::vector<double> beatTimes(const Case& c)
{
    std::vector<double> times;
    times.reserve(bars * beatsPerBar);
    double time = c.firstDownbeat;
    for (int i = 0; i < bars * beatsPerBar; ++i)
    {
        times.push_back(time);
        time += periodAt(c, i);
    }
    return times;
}

std::vector<float> render(const Case& c)
{
    const auto beats = beatTimes(c);
    const double duration = beats.back() + 2.0;
    const size_t frames = static_cast<size_t>(std::ceil(duration * c.sampleRate));
    std::vector<float> mono(frames, 0.0f);

    for (int beatIndex = 0; beatIndex < static_cast<int>(beats.size()); ++beatIndex)
    {
        const int position = beatIndex % beatsPerBar;
        const int frame = static_cast<int>(std::llround(beats[static_cast<size_t>(beatIndex)] * c.sampleRate));
        float kick = position == 0 ? 1.45f : 0.56f;
        if (c.strongBeatTwo && position == 1) kick = 1.95f;
        if (c.missingDownbeatKick && position == 0) kick = 0.0f;
        addKick(mono, frame, c.sampleRate, kick);

        if (position == 1 || position == 3)
            addTone(mono, frame + static_cast<int>(0.035 * c.sampleRate),
                    c.sampleRate, 185.0, 0.10, 0.12f, 0.025);

        if (c.syncopatedBass)
        {
            const double offbeat = beats[static_cast<size_t>(beatIndex)] +
                                   0.5 * periodAt(c, beatIndex);
            addKick(mono, static_cast<int>(std::llround(offbeat * c.sampleRate)),
                    c.sampleRate, 1.65f);
        }
    }

    // Offbeat hats with controlled swing.
    for (int bar = 0; bar < bars; ++bar)
    {
        for (int eighth = 1; eighth < 8; eighth += 2)
        {
            const int beatIndex = bar * beatsPerBar + eighth / 2;
            const double delay = (eighth == 3 || eighth == 7) ? c.swing : 0.0;
            const double time = beats[static_cast<size_t>(bar * beatsPerBar)] +
                                (eighth * 0.5 * averagePeriod(c)) + delay * averagePeriod(c);
            addTone(mono, static_cast<int>(std::llround(time * c.sampleRate)),
                    c.sampleRate, 7600.0, 0.018, 0.035f, 0.004);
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

struct Measurement
{
    bool valid = false;
    double expectedBpm = 0.0;
    double actualBpm = 0.0;
    double bpmError = 0.0;
    double phaseError = 0.0;
    double confidence = 0.0;
    bool pass = false;
};

Measurement evaluate(const Case& c)
{
    const auto audio = render(c);
    const auto result = choom::BpmAnalyzer::analyse(audio.data(), audio.data(),
        static_cast<juce::int64>(audio.size()), c.sampleRate);
    const double expectedPeriod = averagePeriod(c);
    Measurement m;
    m.valid = result.valid;
    m.expectedBpm = 60.0 / expectedPeriod;
    m.actualBpm = result.bpm;
    m.bpmError = result.valid ? std::abs(result.bpm - m.expectedBpm) : 1.0e9;
    m.phaseError = result.valid
        ? circularError(result.gridOffsetSec, c.firstDownbeat, beatsPerBar * expectedPeriod)
        : 1.0e9;
    m.confidence = result.confidence;
    m.pass = result.valid && m.bpmError <= 1.0 && m.phaseError <= 0.12;
    return m;
}

void printResult(const Case& c, const char* family, bool gating, int& failures)
{
    const auto m = evaluate(c);
    if (gating && !m.pass) ++failures;
    std::cout << "{\"family\":\"" << family << "\",\"case\":\"" << c.id
              << "\",\"valid\":" << (m.valid ? "true" : "false")
              << ",\"expected_bpm\":" << m.expectedBpm
              << ",\"actual_bpm\":" << m.actualBpm
              << ",\"bpm_error\":" << m.bpmError
              << ",\"expected_downbeat_sec\":" << c.firstDownbeat
              << ",\"downbeat_phase_error_sec\":" << m.phaseError
              << ",\"confidence_score\":" << m.confidence
              << ",\"pass\":" << (m.pass ? "true" : "false")
              << ",\"ci_gate\":" << (gating ? "true" : "false") << "}\n";
}
}

int main()
{
    const std::vector<Case> baseline = {
        {"tempo_85_sr44100", 85.0, 85.0, 44100.0, 0.73, 0.025},
        {"tempo_100_sr48000", 100.0, 100.0, 48000.0, 1.17, 0.018},
        {"tempo_120_sr44100", 120.0, 120.0, 44100.0, 0.41, 0.030},
        {"tempo_137_sr48000", 137.0, 137.0, 48000.0, 0.89, 0.022},
        {"tempo_160_sr32000", 160.0, 160.0, 32000.0, 1.31, 0.015},
        {"tempo_174_sr44100", 174.0, 174.0, 44100.0, 0.57, 0.028}
    };
    const std::vector<Case> adversarial = {
        {"strong_bass_on_beat_two", 120.0, 120.0, 44100.0, 0.83, 0.020, true},
        {"missing_downbeat_kick", 100.0, 100.0, 48000.0, 0.61, 0.018, false, true},
        {"syncopated_offbeat_bass", 95.0, 95.0, 44100.0, 0.47, 0.025, false, false, true},
        {"two_second_silence_padding", 128.0, 128.0, 48000.0, 2.20, 0.020},
        {"gradual_118_to_122_bpm_drift", 118.0, 122.0, 44100.0, 0.93, 0.020}
    };

    int baselineFailures = 0;
    int adversarialFailures = 0;
    std::cout << std::setprecision(8);
    for (const auto& c : baseline) printResult(c, "baseline", true, baselineFailures);
    for (const auto& c : adversarial) printResult(c, "adversarial", false, adversarialFailures);

    std::cout << "{\"summary\":{\"baseline_cases\":" << baseline.size()
              << ",\"baseline_failures\":" << baselineFailures
              << ",\"adversarial_cases\":" << adversarial.size()
              << ",\"adversarial_failures\":" << adversarialFailures
              << ",\"status\":\"" << (baselineFailures == 0 ? "BASELINE_PASS" : "BASELINE_FAIL")
              << "\"}}\n";
    return baselineFailures == 0 ? 0 : 1;
}
