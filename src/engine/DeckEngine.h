#pragma once
#include "Common.h"
#include <limits>
#include "TrackData.h"

namespace choom
{
struct DeckSettings
{
    std::atomic<float> inertia      { 0.25f };   // 0..1  platter inertia (motor-tracking smoothness)
    std::atomic<float> startTime    { 0.15f };   // s     spin-up from standstill to full speed (linear)
    std::atomic<float> brakeTime    { 0.60f };   // s     vinyl brake duration
    std::atomic<bool>  vinylBrake   { false };   //       pause = brake, otherwise 20 ms declicked stop
    std::atomic<float> scratchHz    { 70.0f };   // Hz    bandwidth of the hand-following servo while the platter is touched
    std::atomic<bool>  quantize     { false };
    std::atomic<float> jogSensitivity { 1.0f };  //       platter travel per hand revolution (1 = 1.8 s of audio per turn)
    std::atomic<float> jogCurve     { 1.0f };    //       >1 expands fast moves, <1 compresses them
    std::atomic<float> bendGain     { 0.12f };   //       pitch-bend fraction per normal-speed platter rotation
};

/** One DJ deck: AudioSource-backed playback with a physical platter model.
    Threading: every `render`/`drainCommands` call is audio-thread only. All other members that the UI touches are atomics. */
class DeckEngine
{
public:
    explicit DeckEngine (int index);

    // ---- message thread
    void prepare (double deviceSampleRate);
    void loadTrack (std::shared_ptr<TrackData> t, double startFrame = 0.0, double cueFrame = 0.0);
    void unloadTrack();
    void collectGarbage();                         // call periodically from a timer
    std::shared_ptr<TrackData> getTrack() const    { return ownedActive; }
    /** True once the audio thread has activated the newest load/unload. Message thread only. */
    bool loadSettled() const                       { return appliedSerial.load (std::memory_order_acquire) == submittedSerial; }
    bool post (Cmd type, int i = 0, double d = 0.0) { return queue.push ({ type, index, i, d }); }
    void setGrid (double bpm, double offsetSec);   // also usable from the audio-thread-free UI
    void setHotCue (int i, double frame)           { status.hot[i].store (frame); }
    void setCue (double frame)                     { status.cue.store (frame); }

    // ---- audio thread
    void drainCommands();
    void render (float* outL, float* outR, int n, std::uint64_t blockStartSample = 0);
    void scheduleAutoMixRelease (std::uint64_t sample) noexcept
        { autoMixReleaseSample.store (sample, std::memory_order_release); }
    bool takePhraseSyncRequest()
    {
        if (! phraseSyncRequested.load (std::memory_order_acquire)) return false;
        const double direction = reverseHeld ? -1.0 : 1.0;
        const double targetSpeed = direction * (1.0 + (double) pitch.load (std::memory_order_relaxed))
                                   + (double) bendCur;
        if (! motorOn || touched || std::abs (speed - targetSpeed) > 0.001) return false;
        return phraseSyncRequested.exchange (false, std::memory_order_acq_rel);
    }
    bool takeSyncRequest()
    { 
        if (! syncRequested.load (std::memory_order_acquire)) return false;
        // A beat sync requested while the platter is stopped must not be consumed
        // at zero speed. Wait until motor spin-up (and any bend) reaches its target,
        // otherwise the one-shot phase correction is immediately invalidated by
        // the remaining acceleration ramp.
        const double direction = reverseHeld ? -1.0 : 1.0;
        const double targetSpeed = direction * (1.0 + (double) pitch.load (std::memory_order_relaxed))
                                   + (double) bendCur;
        if (! motorOn || touched || std::abs (speed - targetSpeed) > 0.001)
            return false;
        return syncRequested.exchange (false, std::memory_order_acq_rel);
    }
    double beatPhase() const;                      // 0..1 within the current beat (source-time), <0 if no grid
    double beatPosition() const;                   // fractional beat count from the track grid origin, <0 if no grid
    void jumpBy (double frames)                    { jumpTo (pos + frames); }
    double framesPerBeat() const;
    double effectiveBpm() const                    { return status.effBpm.load(); }

    // ---- shared state
    struct Status
    {
        std::atomic<double> pos { 0 }, speed { 0 }, loopIn { -1 }, loopOut { -1 }, cue { 0 }, effBpm { 0 };
        std::atomic<double> trackFrames { 0 }, trackSR { 44100 };
        std::atomic<bool> playing { false }, loopActive { false }, touched { false }, loaded { false }, cuePreview { false }, reverse { false }, ended { false };
        std::atomic<float> peakL { 0 }, peakR { 0 };
        std::atomic<double> hot[kNumHotCues];
        std::atomic<int>  loadSerial { 0 };
        std::atomic<std::uint64_t> sourceMisses { 0 };
        std::atomic<bool> sourceFailure { false };
        Status() { for (auto& h : hot) h.store (-1.0); }
    } status;

    DeckSettings settings;
    std::atomic<float> pitch { 0.0f };           // fraction, +0.06 = +6 %
    std::atomic<float> bend { 0.0f };            // transient pitch-bend fraction (jog ring / nudge buttons)
    std::atomic<unsigned> bendSerial { 0 };      // bumped on every write so the audio thread knows the bend is "live"
    std::atomic<double> jogOffsetSec { 0.0 };    // hand displacement (seconds of track time) since the platter was touched
    std::atomic<unsigned> jogSerial { 0 };       // bumped on every hand update; lets the audio thread interpolate between events
    std::atomic<double> gridBpm { 0.0 }, gridOffsetFrames { 0.0 };
    const int index;

    // Test seam, null in the app. Set before the audio thread runs. Stage 0: request taken; 1: activation done.
    void (*loadHook) (void*, int) = nullptr;
    void* loadHookContext = nullptr;

private:
    void applyCommand (const Command& c);
    void jumpTo (double newPos, bool declick = true);
    double nearestBeat (double frame) const;
    bool readFrame (double p, double frameVelocity, bool primaryDemand, float& l, float& r) const noexcept;
    void startMotor()  { motorOn = true; }

    CommandQueue queue;
    double devSR = 44100.0;
    TrackData* track = nullptr;                    // audio-thread view

    // ---- track handoff: one immutable request per load/unload, published through a single-slot mailbox
    struct LoadRequest { std::shared_ptr<TrackData> track; double startFrame, cueFrame; std::uint64_t serial; };
    void submit (std::shared_ptr<TrackData> t, double startFrame, double cueFrame);
    std::atomic<LoadRequest*> mailbox { nullptr };           // newest request not yet taken
    std::atomic<std::uint64_t> appliedSerial { 0 };          // written by audio, read by message thread
    static_assert (std::atomic<LoadRequest*>::is_always_lock_free && std::atomic<std::uint64_t>::is_always_lock_free);
    std::uint64_t submittedSerial = 0;                       // message thread only, as are the three below
    std::shared_ptr<TrackData> ownedActive, ownedPending;
    std::vector<std::unique_ptr<LoadRequest>> graveyard;

    // platter
    double pos = 0.0, speed = 0.0, sv = 0.0, anchor = 0.0;
    double handFrom = 0, handTo = 0, handSmooth = 0; int handRampLen = 1, handRampPos = 1, samplesSinceHand = 0; unsigned lastJogSerial = 0;
    bool motorOn = false, braking = false, touched = false, reverseHeld = false;
    float bendCur = 0.0f, bendTarget = 0.0f; unsigned lastBendSerial = 0; int bendHold = 0;
    // loops / cues
    double loopIn = -1, loopOut = -1; bool loopOn = false;
    bool cuePreview = false; int hotPreview = -1;
    std::atomic<bool> syncRequested { false };
    std::atomic<std::uint64_t> autoMixReleaseSample { std::numeric_limits<std::uint64_t>::max() };
    bool autoMixPositionHeld = false;
    // click-free jumps
    double ghostPos = 0.0, ghostSpeed = 0.0; int ghostLeft = 0, ghostTotal = 192;
};
}
