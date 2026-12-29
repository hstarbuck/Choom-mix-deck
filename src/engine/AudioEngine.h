#pragma once
#include "Common.h"
#include "DeckEngine.h"
#include "Eq3.h"
#include "Effects.h"
#include "Limiter.h"
#include "SurroundRouting.h"

namespace choom
{
class AudioEngine
{
public:
    AudioEngine();
    ~AudioEngine();

    void prepare (double sampleRate, int maxBlockSize);
    /** Audio-thread entry. Writes master (and headphone) audio to the supplied output channels. */
    void processBlock (float* const* outputs, int numOutputs, int numSamples);
    /** Test helper: render without a device. */
    void renderOffline (juce::AudioBuffer<float>& out);

    DeckEngine& deck (int i) { return *decks[(size_t) i]; }
    bool post (Cmd c, int deckIdx, int i = 0, double d = 0.0) { return decks[(size_t) deckIdx]->post (c, i, d); }

    ParamStore params;
    struct FxUnit { Param *type, *on, *mix, *p1, *p2, *div, *sync, *aA, *aB, *aM; } fx[2];

    // meters (UI reads with exchange(0) and applies its own ballistics)
    std::atomic<float> chPeak[kNumDecks], masterPeakL { 0 }, masterPeakR { 0 }, hpPeak { 0 };
    float limiterMinGain() { return limiter.minGain.exchange (1.0f); }

    // routing
    std::atomic<int> hpRouting { 1 };       // 0 off, 1 separate pair, 2 split on the master pair (L = cue, R = master)
    std::atomic<int> masterPair { 0 }, hpPair { 1 };     // output channel pair indices (0 -> ch 1/2, 1 -> ch 3/4 ...)
    std::atomic<MasterOutputLayout> masterOutputLayout { MasterOutputLayout::Stereo };
    std::atomic<int> cpuLoadPermille { 0 };
    std::atomic<bool> limiterEnabled { true };

    // recording
    bool startRecording (const juce::File& f, int bitsPerSample = 24, int writerBufferFrames = 0);
    void stopRecording();
    bool isRecording() const { return recording.load(); }
    juce::int64 recordingDropoutCount() const { return recordingDropouts.load(); }
    bool takeRecordingRateChange() { return recordingRateChanged.exchange (false); }
    double recordedSeconds() const { const auto sr = recordingSampleRate.load(); return sr > 0 ? (double) recordedFrames.load() / sr : 0.0; }
    juce::File recordingFile;

    double getSampleRate() const { return sampleRate; }
    int autoMixScheduleLeadSamples() const noexcept { return maxAudioBlockSize.load (std::memory_order_acquire); }

    // AutoMix envelope scheduling is lock-free from the UI and evaluated per sample
    // by the audio thread. Deck playback remains owned by DeckEngine.
    void armAutoMixMuted (int deckIndex) noexcept;
    bool scheduleAutoMixFade (int deckIndex, bool fadeIn, std::uint64_t delaySamples,
                              std::uint64_t durationSamples) noexcept;
    bool scheduleAutoMixTransition (int outgoingDeck, int incomingDeck, std::uint64_t delaySamples,
                                    std::uint64_t outgoingDuration, std::uint64_t incomingDuration) noexcept;
    void setAutoMixHeld (bool held) noexcept { autoMixHeld.store (held, std::memory_order_release); }
    void clearAutoMixAutomation() noexcept;
    void primeManualGainForAutoMixRelease (int deckIndex, float gain) noexcept;
    /** Transfer AutoMix's current envelope balance back to the manual mixer without changing deck assignments. */
    void releaseAutoMixToManual (const juce::String& changedParam = {}) noexcept;
    bool autoMixAutomationEnabled() const noexcept { return autoMixEnabled.load (std::memory_order_acquire); }
    bool autoMixFadeFinished (int deckIndex) const noexcept;
    double autoMixCurrentGain (int deckIndex) const noexcept;
    double autoMixCrossfadePosition (int outgoingDeck, int incomingDeck) const noexcept;

private:
    void processChunk (float* const* outs, int numOuts, int n);
    void alignBeat (int d);
    FxSnapshot snapshot (int unit, int bitIndex, double bpm) const;
    static void crossGains (float p, int curve, float slope, bool reverse, float& gA, float& gB) noexcept;

    struct DeckParams { Param *trim, *eqHigh, *eqMid, *eqLow, *killHigh, *killMid, *killLow, *filter, *fader, *cue, *xassign, *pitch, *range; } dp[kNumDecks];
    Param *pXfPos, *pXfCurve, *pXfSlope, *pXfRev, *pMasterGain, *pHpVol, *pHpMix, *pEqLoHz, *pEqHiHz, *pFilterRes;
    std::array<std::unique_ptr<DeckEngine>, kNumDecks> decks;
    struct Strip
    {
        Eq3 eq; DjFilter filt; EffectProcessor fxp[2];
        juce::SmoothedValue<float> trim, gain;
        float lastLoHz = 0, lastHiHz = 0;
    } strips[kNumDecks];
    EffectProcessor masterFx[2];
    juce::SmoothedValue<float> masterGain, hpGain;
    PeakLimiter limiter;

    juce::AudioBuffer<float> buf[kNumDecks], cueBus, masterBus, hpBus;
    double sampleRate = 44100.0;
    std::atomic<int> maxAudioBlockSize { 512 };

    struct AutoMixEnvelope
    {
        std::atomic<std::uint64_t> startSample { 0 }, durationSamples { 0 };
        // Upper bits identify the schedule generation; low two bits are phase (0 idle, 1 running, 2 completed).
        std::atomic<std::uint64_t> state { 0 };
        std::atomic<bool> fadeIn { false };
    } autoMixEnvelope[kNumDecks];
    std::atomic<std::uint64_t> autoMixSampleClock { 0 }, autoMixScheduleSequence { 0 };
    std::atomic<bool> autoMixEnabled { false }, autoMixHeld { false };
    std::atomic<float> autoMixManualGain[kNumDecks] { 1.0f, 1.0f };
    std::atomic<bool> autoMixManualGainPending[kNumDecks] { false, false };
    std::atomic<float> manualCrossfadeReference[kNumDecks] { 1.0f, 1.0f };
    std::atomic<int> manualRouteCurve { -1 }, manualRouteReverse { -1 };
    std::atomic<float> manualRouteSlope { -1.0f };
    std::atomic<int> manualRouteAssignment[kNumDecks] { -1, -1 };
    struct AutoMixEnvelopeSnapshot
    {
        std::uint64_t startSample = 0, durationSamples = 0, state = 0;
        bool fadeIn = false;
    } autoMixCached[kNumDecks]; // audio-thread-owned cache
    float autoMixGainAtSample (int deckIndex, std::uint64_t sample) noexcept;
    float surroundLfeState = 0.0f;

    juce::TimeSliceThread writerThread { "CHOOM recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threadedWriter;
    juce::SpinLock writerLock;
    std::atomic<bool> recording { false };
    std::atomic<juce::int64> recordedFrames { 0 }, recordingDropouts { 0 };
    std::atomic<bool> recordingRateChanged { false };
    std::atomic<double> recordingSampleRate { 0.0 };
};
}
