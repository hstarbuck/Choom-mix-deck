#pragma once
#include "Common.h"
#include <juce_graphics/juce_graphics.h>

namespace choom
{
struct WavePeak { float mn = 0, mx = 0; uint8_t low = 0, mid = 0, high = 0; };

struct Analysis
{
    bool   valid = false;
    double bpm = 0.0;
    double gridOffsetSec = 0.0;   // time of the earliest downbeat
    double confidence = 0.0;
    int    key = -1;              // 0..11 major C..B, 12..23 minor C..B, -1 unknown
    int    beatsPerBar = 4;
};

struct TrackTags { juce::String title, artist, album; juce::Image artwork; };

class TrackData
{
public:
    juce::AudioBuffer<float> audio;      // always 2 channels, source sample rate
    double sampleRate = 44100.0;
    juce::int64 numFrames = 0;
    juce::String path, title, artist, album;
    juce::Image artwork;
    Analysis analysis;
    std::vector<WavePeak> peaks;
    static constexpr int kPeakStride = 128;

    double durationSec() const noexcept { return sampleRate > 0 ? (double) numFrames / sampleRate : 0.0; }
    void buildPeaks();

    /** Decode a whole file to memory. Returns nullptr and sets error on failure. Runs on a background thread. */
    static std::shared_ptr<TrackData> decode (const juce::File& f, juce::AudioFormatManager& fm,
                                              juce::String& error, std::function<bool()> shouldAbort = {});
    static TrackTags readTags (const juce::File& f, juce::AudioFormatManager& fm);
    static constexpr double kMaxBytes = 1.0e9;
};
}
