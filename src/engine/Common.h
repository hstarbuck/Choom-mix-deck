#pragma once
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>
#include <array>

namespace choom
{
constexpr int kNumDecks   = 2;
constexpr int kNumHotCues = 8;
constexpr int kMaxBlock   = 4096;

inline float dbToGain (float db) noexcept        { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept         { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
template <typename T> inline T clampv (T v, T lo, T hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

/** Lock-free float parameter with a normalised (0..1) representation and an arbitrary real range. */
struct Param
{
    juce::String id, name;
    juce::NormalisableRange<float> range { 0.0f, 1.0f };
    float def = 0.0f;
    std::atomic<float> norm { 0.0f };

    Param() = default;
    Param (juce::String i, juce::String n, juce::NormalisableRange<float> r, float d)
        : id (std::move (i)), name (std::move (n)), range (r), def (d) { reset(); }

    void reset() noexcept                 { setActual (def); }
    float getNorm() const noexcept        { return norm.load (std::memory_order_relaxed); }
    float get() const noexcept            { return range.convertFrom0to1 (getNorm()); }
    void setNorm (float n) noexcept       { norm.store (clampv (n, 0.0f, 1.0f), std::memory_order_relaxed); }
    void setActual (float v) noexcept     { setNorm (range.convertTo0to1 (clampv (v, range.start, range.end))); }
};

/** Parameter table indexed by string id (for MIDI learn / UI binding). Built once at start-up, never resized afterwards. */
class ParamStore
{
public:
    Param& add (const juce::String& id, const juce::String& name, float lo, float hi, float def, float skewCentre = -1.0f)
    {
        juce::NormalisableRange<float> r (lo, hi);
        if (skewCentre > lo && skewCentre < hi) r.setSkewForCentre (skewCentre);
        params.push_back (std::make_unique<Param> (id, name, r, def));
        return *params.back();
    }
    Param* find (const juce::String& id) const
    {
        for (auto& p : params) if (p->id == id) return p.get();
        return nullptr;
    }
    Param& operator[] (const juce::String& id) const { auto* p = find (id); jassert (p != nullptr); return *p; }
    int size() const { return (int) params.size(); }
    Param& at (int i) const { return *params[(size_t) i]; }
private:
    std::vector<std::unique_ptr<Param>> params;
};

enum class Cmd : uint8_t
{
    Play, Pause, TogglePlay,
    CueDown, CueUp,
    HotCueDown, HotCueUp, HotCueClear,
    JogTouch,            // i = 1 touched / 0 released
    Brake,               // i = 1 hold-brake, 0 release
    ReverseHold,         // i = 1 / 0
    Seek,                // d = absolute source frame
    SeekNormalised,      // d = 0..1
    LoopIn, LoopOut, LoopToggle, AutoLoop /*d = beats*/, LoopHalve, LoopDouble, LoopClear,
    SetCueHere,
    SyncBeat,            // phase-align to the other deck
    AutoMixPrime,        // spin the platter to speed while holding the IN position
    NudgeFrames          // d = frames, instantaneous position nudge (beat-grid alignment by ear)
};

struct Command { Cmd type = Cmd::Play; int deck = 0; int i = 0; double d = 0.0; };

/** Multi-producer (UI, MIDI, key handler) / single-consumer (audio thread) command queue.
    Producers take a spin lock; the audio thread never locks. */
class CommandQueue
{
public:
    CommandQueue() : fifo (capacity) {}
    bool push (const Command& c)
    {
        const juce::SpinLock::ScopedLockType sl (producerLock);
        int s1, n1, s2, n2;
        fifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 + n2 < 1) return false;
        buf[(size_t) (n1 > 0 ? s1 : s2)] = c;
        fifo.finishedWrite (1);
        return true;
    }
    bool pop (Command& c) noexcept
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (1, s1, n1, s2, n2);
        if (n1 + n2 < 1) return false;
        c = buf[(size_t) (n1 > 0 ? s1 : s2)];
        fifo.finishedRead (1);
        return true;
    }
private:
    static constexpr int capacity = 1024;
    juce::AbstractFifo fifo;
    std::array<Command, capacity> buf;
    juce::SpinLock producerLock;
};
}
