#pragma once
#include "../engine/Common.h"
#include "../engine/TrackData.h"

namespace choom
{
struct BpmResult { bool valid = false; double bpm = 0.0, gridOffsetSec = 0.0, confidence = 0.0; };

/** Tempo, beat-grid phase and downbeat estimation.
    Onset envelope (log-magnitude spectral flux) -> autocorrelation comb with a tempo prior -> fine fit of
    (bpm, phase) against the envelope -> time-domain refinement of the phase against waveform onsets
    -> downbeat chosen from low-frequency accent over a 4-beat cycle. */
class BpmAnalyzer
{
public:
    // Shared resident/paged analysis path used by both deck loading and Library re-analysis.
    static bool analyseTrack (const TrackData& track, juce::AudioFormatManager& formats, Analysis& result,
                              std::function<bool()> shouldExit = {});
    static BpmResult analyse (const float* monoL, const float* monoR, juce::int64 numFrames, double sampleRate,
                              std::function<bool()> shouldExit = {});
};

class KeyAnalyzer
{
public:
    /** Returns 0..11 for major keys C..B, 12..23 for minor keys, or -1 */
    static int analyse (const float* monoL, const float* monoR, juce::int64 numFrames, double sampleRate);
    static juce::String name (int key);
    static juce::String camelot (int key);
};
}
