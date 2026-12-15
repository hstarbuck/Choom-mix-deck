#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <cstdint>

namespace choom
{
/** Non-blocking source interface used by the real-time deck renderer.
    Implementations must never allocate, lock, wait, decode, or perform I/O in tryRead4().
    A miss is explicit: implementations zero the output and return false. DeckEngine holds
    the requested position and retains the prior audio window where available until pages arrive. */
class AudioSource
{
public:
    virtual ~AudioSource() = default;
    virtual juce::int64 frameCount() const noexcept = 0;
    virtual double sourceSampleRate() const noexcept = 0;
    virtual bool hasPermanentReadFailure() const noexcept { return false; }
    virtual bool tryRead4 (juce::int64 firstFrame, double frameVelocity, float (&left)[4], float (&right)[4], bool primaryDemand = true) const noexcept = 0;
};

/** Adapter for the existing fully-resident stereo buffer. This is the compatibility
    implementation: it preserves the exact four-point sample window used by DeckEngine
    while making the storage strategy replaceable without rewriting transport logic. */
class ResidentAudioSource final : public AudioSource
{
public:
    ResidentAudioSource (const juce::AudioBuffer<float>& buffer, juce::int64 frames, double sampleRate) noexcept
        : audio (&buffer), frames (frames), sampleRate (sampleRate) {}

    juce::int64 frameCount() const noexcept override { return frames; }
    double sourceSampleRate() const noexcept override { return sampleRate; }

    bool tryRead4 (juce::int64 firstFrame, double, float (&left)[4], float (&right)[4], bool) const noexcept override
    {
        if (audio == nullptr || audio->getNumChannels() < 2 || frames <= 0)
        {
            for (int k = 0; k < 4; ++k) left[k] = right[k] = 0.0f;
            return false;
        }

        const float* l = audio->getReadPointer (0);
        const float* r = audio->getReadPointer (1);
        for (int k = 0; k < 4; ++k)
        {
            const juce::int64 frame = firstFrame + k;
            if (frame >= 0 && frame < frames)
            {
                left[k] = l[(int) frame];
                right[k] = r[(int) frame];
            }
            else
            {
                left[k] = right[k] = 0.0f;
            }
        }
        return true;
    }

private:
    const juce::AudioBuffer<float>* audio = nullptr; // TrackData owns the buffer and this adapter
    juce::int64 frames = 0;
    double sampleRate = 44100.0;
};
}
