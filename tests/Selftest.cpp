// CHOOM MIX DECK engine self-test. Run:  ChoomMixDeck --selftest
// Every check drives the real engine classes (the same ones the UI and MIDI layers use) with signals whose correct
// output is known independently of the implementation. Nothing here opens an audio device.
#include "Selftest.h"
#include "engine/AudioEngine.h"
#include "engine/AutoMixCore.h"
#include "engine/PagedAudioSource.h"
#include "ui/LookAndFeel.h"
#include "ui/TrackDrag.h"
#include "engine/JogController.h"
#include "engine/Eq3.h"
#include "app/DeckController.h"
#include "app/ControlSurface.h"
#include "app/PhoneControllerProtocol.h"
#include "app/PhoneControllerServer.h"
#include "app/Shortcuts.h"
#include "midi/MidiSequencer.h"
#include "util/AtomicXmlFile.h"
#include "library/Library.h"
#include "analysis/BpmAnalyzer.h"
#include <cstdlib>
#include <cstdarg>
#include <new>
#include <thread>
#include <chrono>
#include <functional>
#include <array>
#include <cstdint>
#include <cstring>
#include <atomic>
#include <memory>
#include <string>

// ---- optional allocation tracker: proves the audio path performs no heap allocation
static thread_local bool g_trackAllocs = false;
static std::atomic<long> g_allocCount { 0 };
static std::atomic<long> g_freeCount { 0 };
void* operator new (std::size_t n)  { if (g_trackAllocs) ++g_allocCount; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n){ if (g_trackAllocs) ++g_allocCount; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { if (g_trackAllocs && p) ++g_freeCount; std::free (p); }
void operator delete[] (void* p) noexcept { if (g_trackAllocs && p) ++g_freeCount; std::free (p); }
void operator delete (void* p, std::size_t) noexcept { if (g_trackAllocs && p) ++g_freeCount; std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { if (g_trackAllocs && p) ++g_freeCount; std::free (p); }

namespace choom
{
namespace
{
juce::String g_report;
/** printf that also records into the report file (a Windows GUI-subsystem exe has no console to print to). */
void logf (const char* fmt, ...)
{
    char buf[4096]; va_list a; va_start (a, fmt); std::vsnprintf (buf, sizeof (buf), fmt, a); va_end (a);
    std::fputs (buf, stdout); std::fflush (stdout); g_report += juce::String::fromUTF8 (buf);
}
constexpr double SR = 48000.0;
int g_fail = 0, g_pass = 0; bool g_verbose = false;

void check (bool ok, const juce::String& name, const juce::String& detail = {})
{
    ok ? ++g_pass : ++g_fail;
    logf ("[%s] %s%s%s\n", ok ? "PASS" : "FAIL", name.toRawUTF8(), detail.isEmpty() ? "" : "  --  ", detail.toRawUTF8());
}

template <typename F> std::shared_ptr<TrackData> makeTrack (F fn, double seconds, double sr = 44100.0)
{
    auto t = std::make_shared<TrackData>();
    t->sampleRate = sr; t->numFrames = (juce::int64) (seconds * sr); t->title = "synthetic";
    t->audio.setSize (2, (int) t->numFrames);
    for (int i = 0; i < (int) t->numFrames; ++i) { float l, r; fn (i / sr, l, r); t->audio.setSample (0, i, l); t->audio.setSample (1, i, r); }
    t->buildPeaks();
    t->attachResidentSource();
    return t;
}
std::shared_ptr<TrackData> rampTrack (double sec = 60.0, double sr = 44100.0)
{ return makeTrack ([sec] (double t, float& l, float& r) { l = r = (float) (0.8 * t / sec); }, sec, sr); }

struct Rig
{
    DeckEngine d { 0 };
    double trackSR = 44100.0;
    explicit Rig (std::shared_ptr<TrackData> t) { d.prepare (SR); d.loadTrack (t); d.drainCommands(); trackSR = t->sampleRate; }
    float lastL = 0;
    void run (double sec)
    {
        float L[128], R[128];
        for (int n = (int) (sec * SR); n > 0; n -= 128) { const int m = std::min (128, n); d.drainCommands(); d.render (L, R, m); lastL = L[m - 1]; }
    }
    double posSec() const { return d.status.pos.load() / trackSR; }
};

double goertzelDb (const float* x, int n, double f, double sr)
{
    double c = 0, s = 0; const double w = 2 * juce::MathConstants<double>::pi * f / sr;
    for (int i = 0; i < n; ++i) { const double win = 0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / (n - 1)); c += x[i] * win * std::cos (w * i); s += x[i] * win * std::sin (w * i); }
    const double amp = 2.0 * std::sqrt (c * c + s * s) / (0.5 * n);
    return 20.0 * std::log10 (amp + 1e-12);
}

void settle (AudioEngine& e, int d, std::shared_ptr<TrackData> t) { e.deck (d).loadTrack (t); juce::AudioBuffer<float> b (2, 512); e.renderOffline (b); }

// ============================================================================================ AUDIO SOURCE CONTRACT
void testResidentAudioSource()
{
    auto t = makeTrack ([] (double time, float& l, float& r)
    {
        l = (float) std::round (time * 10.0);
        r = -l;
    }, 1.0, 10.0);

    float l[4] {}, r[4] {};
    const bool first = t->source != nullptr && t->source->tryRead4 (-1, 1.0, l, r);
    const bool firstOk = first && l[0] == 0.0f && l[1] == 0.0f && l[2] == 1.0f && l[3] == 2.0f
                              && r[2] == -1.0f && r[3] == -2.0f;
    check (firstOk, "Audio source: resident adapter returns the exact four-sample window at track start");

    const bool last = t->source != nullptr && t->source->tryRead4 (8, 1.0, l, r);
    const bool lastOk = last && l[0] == 8.0f && l[1] == 9.0f && l[2] == 0.0f && l[3] == 0.0f
                             && r[0] == -8.0f && r[1] == -9.0f;
    check (lastOk, "Audio source: resident adapter zero-pads interpolation beyond track end");

    check (t->source && t->source->frameCount() == 10 && std::abs (t->source->sourceSampleRate() - 10.0) < 1e-9,
           "Audio source: 64-bit frame-count and source-rate metadata are exposed");
}

// ============================================================================================ PAGED AUDIO SOURCE
void testPagedAudioSource()
{
    const juce::int64 fiftyMinuteFrames = 50ll * 60ll * 44100ll;
    const juce::int64 tenMinuteFrames = 10ll * 60ll * 44100ll;
    check (TrackData::shouldUsePagedSource (fiftyMinuteFrames),
           "Decode policy: a 50-minute 44.1 kHz stereo mix selects paged storage");
    check (! TrackData::shouldUsePagedSource (tenMinuteFrames),
           "Decode policy: a 10-minute 44.1 kHz stereo mix remains resident");
    check (TrackData::shouldUsePagedSource ((juce::int64) std::numeric_limits<int>::max() + 1),
           "Decode policy: frame counts beyond JUCE's int buffer range select paged storage");
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    auto original = makeTrack ([] (double time, float& l, float& r)
    {
        l = 0.35f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * time);
        r = 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 733.0 * time);
    }, 5.0, 48000.0);

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_paged_source_test");
    dir.deleteRecursively(); dir.createDirectory();
    auto file = dir.getChildFile ("paged.wav");
    juce::WavAudioFormat wav;
    {
        std::unique_ptr<juce::FileOutputStream> os (file.createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> writer (os ? wav.createWriterFor (os.get(), 48000.0, 2, 16, {}, 0) : nullptr);
        if (writer) { os.release(); writer->writeFromAudioSampleBuffer (original->audio, 0, (int) original->numFrames); }
    }

    DecodeOptions options; options.forcePagedForTesting = true;
    juce::String error;
    DecodeReport pagedReport;
    auto paged = TrackData::decode (file, fm, error, {}, &pagedReport, options);
    check (paged != nullptr && paged->source != nullptr && paged->audio.getNumSamples() == 0 && ! paged->peaksReady.load()
           && pagedReport.outcome == DecodeOutcome::CompleteUnverified && pagedReport.primedFrames == 2 * PagedAudioSource::kPageFrames,
           "Paged source: activates from a primed opening window before waveform indexing", paged ? "frames=" + juce::String (paged->numFrames) + " primed=" + juce::String (pagedReport.primedFrames) : error);
    if (paged == nullptr || paged->source == nullptr) { dir.deleteRecursively(); return; }

    float l[4] {}, r[4] {};
    const juce::int64 coldSeekFrame = 8 * PagedAudioSource::kPageFrames + 100;
    bool initialMiss = false;
    {
        struct ColdPageProbeGuard
        {
            ColdPageProbeGuard() { PagedAudioSource::setWorkerPausedForTesting (true); }
            ~ColdPageProbeGuard()
            {
                g_trackAllocs = false;
                PagedAudioSource::setWorkerPausedForTesting (false);
            }
        } guard;
        g_allocCount = 0; g_freeCount = 0; g_trackAllocs = true;
        initialMiss = ! paged->source->tryRead4 (coldSeekFrame, 1.0, l, r);
        g_trackAllocs = false;
    }
    check (initialMiss && g_allocCount.load() == 0 && g_freeCount.load() == 0,
           "Paged source: deterministically cold page request is nonblocking and performs no render-thread allocation");

    bool boundaryReady = paged->source->tryRead4 (PagedAudioSource::kPageFrames - 2, 1.0, l, r);
    bool boundaryMatches = boundaryReady;
    for (int k = 0; k < 4 && boundaryMatches; ++k)
    {
        const int frame = PagedAudioSource::kPageFrames - 2 + k;
        boundaryMatches = std::abs (l[k] - original->audio.getSample (0, frame)) < 0.0001f
                       && std::abs (r[k] - original->audio.getSample (1, frame)) < 0.0001f;
    }
    check (boundaryMatches, "Paged source: four-point reads remain sample-accurate across a page boundary");

    const juce::int64 fastTargetFrame = 4 * PagedAudioSource::kPageFrames + 100;
    const bool velocityReadReady = paged->source->tryRead4 (100, 16.0, l, r);
    bool velocityPrefetchReady = false;
    for (int i = 0; i < 2000 && ! velocityPrefetchReady; ++i)
    {
        velocityPrefetchReady = paged->source->tryRead4 (fastTargetFrame, 1.0, l, r);
        if (! velocityPrefetchReady) juce::Thread::sleep (1);
    }
    check (velocityReadReady && velocityPrefetchReady,
           "Paged source: fast platter velocity prefetches several pages ahead without blocking the reader");

    bool seekReady = false;
    for (int i = 0; i < 2000 && ! seekReady; ++i)
    {
        seekReady = paged->source->tryRead4 (coldSeekFrame, 1.0, l, r);
        if (! seekReady) juce::Thread::sleep (1);
    }
    const bool randomMatches = seekReady
        && std::abs (l[0] - original->audio.getSample (0, (int) coldSeekFrame)) < 0.0001f
        && std::abs (r[0] - original->audio.getSample (1, (int) coldSeekFrame)) < 0.0001f;
    check (randomMatches, "Paged source: a cold random seek is decoded asynchronously and returns the correct samples");

    std::unique_ptr<juce::AudioFormatReader> peakReader (fm.createReaderFor (file));
    const bool peaksBuilt = peakReader != nullptr && paged->buildPeaksFromReader (*peakReader);
    if (peaksBuilt) paged->peaksReady.store (true, std::memory_order_release);
    const bool peakParity = peaksBuilt && paged->peaks.size() == original->peaks.size()
        && std::abs (paged->peaks[0].mn - original->peaks[0].mn) < 0.0001f
        && std::abs (paged->peaks[0].mx - original->peaks[0].mx) < 0.0001f;
    check (peakParity, "Paged source: waveform index is generated by streaming reads without retaining PCM");
    const auto& fineLevel = paged->peakLevelForFramesPerPixel (PagedAudioSource::kPageFrames / 8.0);
    const auto& overviewLevel = paged->peakLevelForFramesPerPixel ((double) paged->numFrames / 100.0);
    const bool pyramidValid = paged->peakPyramid.size() > 0
        && paged->peakStrideForFramesPerPixel (1.0) == TrackData::kPeakStride
        && paged->peakStrideForFramesPerPixel (PagedAudioSource::kPageFrames / 8.0) > TrackData::kPeakStride
        && paged->peakStrideForFramesPerPixel ((double) paged->numFrames / 100.0) >= paged->peakStrideForFramesPerPixel (PagedAudioSource::kPageFrames / 8.0)
        && fineLevel.size() < paged->peaks.size()
        && ! overviewLevel.empty();
    check (pyramidValid, "Paged source: waveform builds coarser peak levels for zoomed-out rendering while retaining the fine base index");

    {
    DeckEngine deck (0); deck.prepare (48000.0);
    deck.settings.inertia = 0.0f; deck.settings.startTime = 0.02f;
    deck.loadTrack (paged); deck.drainCommands(); deck.post (Cmd::Play);
    float outL[128], outR[128];
    for (int n = 0; n < 48000 / 128; ++n) { deck.drainCommands(); deck.render (outL, outR, 128); }
    check (deck.status.pos.load() > 0.8 * 48000.0, "Paged source: the real deck renderer advances during sequential paged playback");

    const double seek = 13.0 * PagedAudioSource::kPageFrames + 100.0;
    deck.post (Cmd::Seek, 0, seek);
    for (int n = 0; n < 48000 / 2 / 128; ++n) { deck.drainCommands(); deck.render (outL, outR, 128); }
    check (deck.status.pos.load() > seek + 0.1 * 48000.0,
           "Paged source: a cold deck seek waits for its page, then resumes transport",
           "position=" + juce::String (deck.status.pos.load(), 0) + " misses=" + juce::String ((juce::int64) deck.status.sourceMisses.load()));
    }

    juce::Random random (0x43484f4f);
    bool randomStressMatches = true;
    for (int i = 0; i < 100 && randomStressMatches; ++i)
    {
        const juce::int64 frame = random.nextInt ((int) paged->numFrames - 4);
        const double velocity = (i & 1) == 0 ? 8.0 : -8.0;
        bool ready = paged->source->tryRead4 (frame, velocity, l, r);
        for (int wait = 0; wait < 2000 && ! ready; ++wait)
        {
            juce::Thread::sleep (1);
            ready = paged->source->tryRead4 (frame, velocity, l, r);
        }
        randomStressMatches = ready
            && std::abs (l[0] - original->audio.getSample (0, (int) frame)) < 0.0001f
            && std::abs (r[0] - original->audio.getSample (1, (int) frame)) < 0.0001f;
    }
    check (randomStressMatches, "Paged source: repeated forward/reverse random seeks preserve source samples");

    bool cacheWarm = true;
    const juce::int64 pageCount = paged->numFrames / PagedAudioSource::kPageFrames
                               + (paged->numFrames % PagedAudioSource::kPageFrames != 0 ? 1 : 0);
    for (juce::int64 page = 0; page < pageCount && cacheWarm; ++page)
    {
        const juce::int64 frame = std::min<juce::int64> (paged->numFrames - 4, page * PagedAudioSource::kPageFrames + 100);
        bool ready = paged->source->tryRead4 (frame, 1.0, l, r);
        for (int wait = 0; wait < 2000 && ! ready; ++wait)
        {
            juce::Thread::sleep (1);
            ready = paged->source->tryRead4 (frame, 1.0, l, r);
        }
        cacheWarm = ready;
    }
    check (cacheWarm, "Paged source: all pages in a short fixture can be prewarmed before transport parity tests");

    {
        Rig pagedScratch (paged);
        pagedScratch.d.settings.inertia = 0.0f; pagedScratch.d.settings.startTime = 0.1f;
        pagedScratch.d.post (Cmd::Play); pagedScratch.run (1.0);
        JogController jog (pagedScratch.d);
        jog.touch (true); pagedScratch.run (0.15);
        const double held = pagedScratch.posSec();
        for (int k = 0; k < 50; ++k)
        {
            jog.scratchDelta (juce::MathConstants<double>::halfPi / 50.0, 0.002);
            pagedScratch.run (0.002);
        }
        pagedScratch.run (0.1);
        const bool forwardScratch = std::abs (pagedScratch.posSec() - (held + 0.45)) < 0.01;
        double minimumSpeed = 0.0;
        for (int k = 0; k < 20; ++k)
        {
            jog.scratchDelta (-0.12, 0.005);
            pagedScratch.run (0.005);
            minimumSpeed = std::min (minimumSpeed, pagedScratch.d.status.speed.load());
        }
        for (int k = 0; k < 20; ++k)
        {
            jog.scratchDelta (0.12, 0.005);
            pagedScratch.run (0.005);
        }
        jog.touch (false); pagedScratch.run (0.2);
        check (forwardScratch && minimumSpeed < -1.0,
               "Paged source: platter scratch preserves hand-following and reverse playback",
               "forward=" + juce::String (forwardScratch ? "yes" : "no") + " minSpeed=" + juce::String (minimumSpeed, 2));
    }

    {
        Rig pagedLoop (paged);
        pagedLoop.d.settings.inertia = 0.0f; pagedLoop.d.settings.startTime = 0.02f;
        pagedLoop.d.setGrid (120.0, 0.0); pagedLoop.d.settings.quantize = true;
        pagedLoop.d.post (Cmd::Seek, 0, 1.07 * 48000.0); pagedLoop.run (0.02);
        pagedLoop.d.post (Cmd::AutoLoop, 0, 4.0); pagedLoop.run (0.01);
        const double loopIn = pagedLoop.d.status.loopIn.load(), loopOut = pagedLoop.d.status.loopOut.load();
        pagedLoop.d.post (Cmd::Play); pagedLoop.run (4.0);
        check (std::abs (loopIn / 48000.0 - 1.0) < 0.002
               && std::abs ((loopOut - loopIn) / 48000.0 - 2.0) < 0.002
               && pagedLoop.d.status.loopActive.load()
               && pagedLoop.d.status.pos.load() >= loopIn - 200
               && pagedLoop.d.status.pos.load() <= loopOut + 400,
               "Paged source: quantised loop boundaries remain stable through repeated wraps");
    }

    {
        Rig pagedCue (paged);
        pagedCue.d.settings.inertia = 0.0f;
        pagedCue.d.post (Cmd::Seek, 0, 1.0 * 48000.0); pagedCue.run (0.02);
        pagedCue.d.post (Cmd::CueDown); pagedCue.run (0.01); pagedCue.d.post (Cmd::CueUp); pagedCue.run (0.01);
        const double cue = pagedCue.d.status.cue.load();
        pagedCue.d.post (Cmd::Play); pagedCue.run (0.5);
        pagedCue.d.post (Cmd::CueDown); pagedCue.run (0.05);
        const bool cueRestored = ! pagedCue.d.status.playing.load()
            && std::abs (pagedCue.d.status.pos.load() - cue) < 1.0;
        pagedCue.d.post (Cmd::Seek, 0, 2.0 * 48000.0); pagedCue.run (0.02);
        pagedCue.d.post (Cmd::HotCueDown, 2); pagedCue.d.post (Cmd::HotCueUp, 2); pagedCue.run (0.02);
        const double hot = pagedCue.d.status.hot[2].load();
        pagedCue.d.post (Cmd::Seek, 0, 4.0 * 48000.0); pagedCue.run (0.02);
        pagedCue.d.post (Cmd::Play); pagedCue.run (0.1);
        pagedCue.d.post (Cmd::HotCueDown, 2); pagedCue.run (0.01);
        check (cueRestored && std::abs (pagedCue.d.status.pos.load() - hot) < 400,
               "Paged source: cue return and hot-cue jumps preserve transport semantics");
    }

    juce::String secondError;
    auto pagedB = TrackData::decode (file, fm, secondError, {}, nullptr, options);
    check (pagedB != nullptr && pagedB->source != nullptr,
           "Paged source: a second deck obtains an independent bounded cache", secondError);
    if (pagedB != nullptr)
    {
        {
            DeckEngine deckA (0), deckB (1);
            deckA.prepare (48000.0); deckB.prepare (48000.0);
            deckA.settings.inertia = deckB.settings.inertia = 0.0f;
            deckA.settings.startTime = deckB.settings.startTime = 0.02f;
            deckA.loadTrack (paged); deckB.loadTrack (pagedB);
            deckA.drainCommands(); deckB.drainCommands();
            deckA.post (Cmd::Play); deckB.post (Cmd::Play);
            float aL[128], aR[128], bL[128], bR[128];
            for (int n = 0; n < 48000 / 128; ++n)
            {
                deckA.drainCommands(); deckB.drainCommands();
                deckA.render (aL, aR, 128); deckB.render (bL, bR, 128);
            }
            check (deckA.status.pos.load() > 0.8 * 48000.0 && deckB.status.pos.load() > 0.8 * 48000.0,
                   "Paged source: both decks advance simultaneously through the shared page manager",
                   "A=" + juce::String (deckA.status.pos.load(), 0) + " B=" + juce::String (deckB.status.pos.load(), 0));
        }
        pagedB.reset();
    }

    {
        // A sparse 50-minute PCM WAV exercises the real admission path and 64-bit random
        // access without allocating or writing half a gigabyte of fixture samples.
        const juce::int64 longFrames = 50ll * 60ll * 44100ll;
        const std::uint32_t dataBytes = (std::uint32_t) (longFrames * 4ll);
        const juce::int64 longFileBytes = 44ll + dataBytes;
        auto longDir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_50m_paged_fixture");
        longDir.deleteRecursively(); longDir.createDirectory();
        auto longFile = longDir.getChildFile ("fifty_minutes.wav");
        std::array<std::uint8_t, 44> header {};
        auto put32 = [&] (int offset, std::uint32_t value)
        {
            for (int i = 0; i < 4; ++i) header[(size_t) offset + (size_t) i] = (std::uint8_t) (value >> (i * 8));
        };
        std::memcpy (header.data(), "RIFF", 4); put32 (4, 36u + dataBytes);
        std::memcpy (header.data() + 8, "WAVEfmt ", 8); put32 (16, 16u);
        header[20] = 1; header[21] = 0; header[22] = 2; header[23] = 0;
        put32 (24, 44100u); put32 (28, 176400u);
        header[32] = 4; header[33] = 0; header[34] = 16; header[35] = 0;
        std::memcpy (header.data() + 36, "data", 4); put32 (40, dataBytes);
        bool sparseWritten = false;
        {
            std::unique_ptr<juce::FileOutputStream> os (longFile.createOutputStream());
            if (os && os->write (header.data(), (int) header.size()))
            {
                os->setPosition (longFileBytes - 1);
                os->writeByte (0);
                os->flush();
                sparseWritten = os->getStatus().wasOk();
            }
        }
        check (sparseWritten && longFile.getSize() == longFileBytes,
               "Paged source: 50-minute sparse WAV fixture is valid", "bytes=" + juce::String (longFile.getSize()));
        if (sparseWritten)
        {
            juce::String longError;
            DecodeReport longReport;
            auto longTrack = TrackData::decode (longFile, fm, longError, {}, &longReport);
            check (longTrack != nullptr && longTrack->source != nullptr
                   && longTrack->audio.getNumSamples() == 0
                   && longTrack->numFrames == longFrames
                   && longReport.primedFrames == 2 * PagedAudioSource::kPageFrames,
                   "Paged source: a real 50-minute WAV activates with a 4 MiB page cache, not a whole-track PCM buffer",
                   longTrack ? "frames=" + juce::String (longTrack->numFrames) + " primed=" + juce::String (longReport.primedFrames) : longError);
            if (longTrack != nullptr && longTrack->source != nullptr)
            {
                juce::String secondLongError;
                auto secondLongTrack = TrackData::decode (longFile, fm, secondLongError);
                check (secondLongTrack != nullptr && secondLongTrack->source != nullptr,
                       "Paged source: a second long-form deck registers with the shared page manager", secondLongError);
                const juce::int64 nearEnd = longFrames - 8;
                float bL[4] {}, bR[4] {};
                bool endReadyA = false, endReadyB = false;
                for (int wait = 0; wait < 5000 && (! endReadyA || ! endReadyB); ++wait)
                {
                    if (! endReadyA) endReadyA = longTrack->source->tryRead4 (nearEnd, 1.0, l, r);
                    if (! endReadyB && secondLongTrack != nullptr && secondLongTrack->source != nullptr)
                        endReadyB = secondLongTrack->source->tryRead4 (nearEnd, 1.0, bL, bR);
                    if (! endReadyA || ! endReadyB) juce::Thread::sleep (1);
                }
                bool silent = endReadyA && endReadyB;
                for (int k = 0; k < 4 && silent; ++k)
                    silent = std::abs (l[k]) < 1.0e-8f && std::abs (r[k]) < 1.0e-8f
                          && std::abs (bL[k]) < 1.0e-8f && std::abs (bR[k]) < 1.0e-8f;
                check (silent, "Paged source: two independent 50-minute cold seeks are serviced concurrently by the shared workers");
                secondLongTrack.reset();
            }
            longTrack.reset();
        }
        longFile.deleteFile(); longDir.deleteRecursively();
    }

    paged.reset(); original.reset(); dir.deleteRecursively();
}

// ============================================================================================ DECK / PLATTER
void testPlayback()
{
    Rig r (rampTrack());
    r.d.settings.startTime = 0.02f; r.d.settings.inertia = 0.0f;
    r.d.post (Cmd::Play); r.run (2.0);
    check (std::abs (r.posSec() - 1.985) < 0.006, "Playback: position advances at real time (44.1k track on 48k device)", "pos=" + juce::String (r.posSec(), 4) + " s, expected ~1.985");
    check (std::abs (r.d.status.speed.load() - 1.0) < 1e-3, "Playback: speed is 1.0 at pitch 0");

    r.d.pitch.store (0.08f); r.run (1.0);
    check (std::abs (r.d.status.speed.load() - 1.08) < 2e-3, "Pitch: +8 % gives speed 1.08", "speed=" + juce::String (r.d.status.speed.load(), 4));
    r.d.pitch.store (0.0f);

    r.d.post (Cmd::ReverseHold, 1); r.run (0.8);
    check (r.d.status.speed.load() < -0.95, "Reverse: playback runs backwards", "speed=" + juce::String (r.d.status.speed.load(), 3));
    const double p0 = r.posSec(); r.run (0.5);
    check (r.posSec() < p0 - 0.4, "Reverse: position decreases");
    r.d.post (Cmd::ReverseHold, 0); r.run (0.8);
    check (r.d.status.speed.load() > 0.95, "Reverse release: forward playback resumes");
}

void testBrakeAndStart()
{
    Rig r (rampTrack());
    r.d.settings.inertia = 0.0f; r.d.settings.startTime = 0.05f;
    r.d.post (Cmd::Play); r.run (0.5);
    r.d.settings.vinylBrake = true; r.d.settings.brakeTime = 0.6f;
    r.d.post (Cmd::Pause);
    float L[128], R[128]; int n = 0; double tStop = -1; double prev = 2;
    bool monotone = true;
    for (; n < (int) (SR * 1.5); n += 128)
    {
        r.d.drainCommands(); r.d.render (L, R, 128);
        const double s = r.d.status.speed.load();
        if (s > prev + 1e-9) monotone = false; prev = s;
        if (tStop < 0 && s <= 1e-6) tStop = n / SR;
    }
    check (std::abs (tStop - 0.6) < 0.05 && monotone, "Vinyl brake: speed falls linearly to zero in the set brake time", "t_stop=" + juce::String (tStop, 3) + " s (set 0.6)");
    r.d.post (Cmd::Play); r.run (0.025);
    const double mid = r.d.status.speed.load();
    r.run (0.2);
    check (mid > 0.1 && mid < 0.9 && r.d.status.speed.load() > 0.98, "Vinyl release: platter accelerates up to speed", "mid-ramp speed=" + juce::String (mid, 2));

    Rig stopped (rampTrack());
    stopped.d.settings.inertia = 0.0f; stopped.d.settings.startTime = 0.05f; stopped.d.settings.brakeTime = 0.2f;
    stopped.d.post (Cmd::Brake, 1); stopped.run (0.1);
    stopped.d.post (Cmd::Brake, 0); stopped.run (0.1);
    check (! stopped.d.status.playing.load() && std::abs (stopped.d.status.speed.load()) < 0.001,
           "Vinyl brake: releasing brake on a stopped deck does not start playback");

    stopped.d.post (Cmd::Play); stopped.run (0.4);
    stopped.d.post (Cmd::Brake, 1); stopped.run (0.1);
    stopped.d.post (Cmd::Brake, 0); stopped.run (0.2);
    check (stopped.d.status.playing.load() && stopped.d.status.speed.load() > 0.95,
           "Vinyl brake: releasing brake restores playback when the motor was running before press");

    stopped.d.post (Cmd::Brake, 1); stopped.run (0.05);
    stopped.d.post (Cmd::Play); stopped.run (0.05);
    stopped.d.post (Cmd::Brake, 0); stopped.run (0.1);
    check (stopped.d.status.playing.load(),
           "Vinyl brake: an explicit Play command during a brake hold is not undone by the later release");
}

void testScratch()
{
    Rig r (rampTrack());
    r.d.settings.inertia = 0.0f; r.d.settings.startTime = 0.1f;
    r.d.post (Cmd::Play); r.run (1.0);
    const double before = r.posSec();
    JogController jog (r.d);
    jog.touch (true); r.run (0.15);
    check (std::abs (r.d.status.speed.load()) < 0.01 && r.d.status.touched.load(), "Touch & hold: audio stops when the platter is held", "speed=" + juce::String (r.d.status.speed.load(), 4));
    check (std::abs (r.lastL) < 0.01f || std::abs (r.d.status.speed.load()) < 0.01, "Touch & hold: output is silent, not DC");
    const double heldPos = r.posSec();

    // quarter turn forwards (0.45 s of audio) delivered as 50 events over 100 ms = 4.5x speed scratch
    for (int k = 0; k < 50; ++k) { jog.scratchDelta (juce::MathConstants<double>::halfPi / 50.0, 0.002); r.run (0.002); }
    r.run (0.1);
    check (std::abs (r.posSec() - (heldPos + 0.45)) < 0.003, "Scratch forward: audio position follows the hand exactly", "moved " + juce::String (r.posSec() - heldPos, 4) + " s, expected 0.450");

    // back-and-forth baby scratch, track the maximum / minimum speeds
    double vmin = 0, vmax = 0; float L[128], R[128];
    for (int rep = 0; rep < 4; ++rep)
        for (int dirn : { -1, 1 })
            for (int k = 0; k < 20; ++k)
            {
                jog.scratchDelta (dirn * 0.12, 0.005);
                for (int b = 0; b < 2; ++b) { r.d.drainCommands(); r.d.render (L, R, 120); const double s = r.d.status.speed.load(); vmin = std::min (vmin, s); vmax = std::max (vmax, s); }
            }
    check (vmin < -1.0 && vmax > 1.0, "Scratch: rapid back-and-forth produces forward AND reverse playback", "speed range " + juce::String (vmin, 2) + " .. " + juce::String (vmax, 2));

    jog.touch (false); r.run (0.5);
    check (r.d.status.playing.load() && std::abs (r.d.status.speed.load() - 1.0) < 0.02, "Release: playback resumes at track speed", "speed=" + juce::String (r.d.status.speed.load(), 3));
    (void) before;
}

void testJogRateFollowsHand()
{
    Rig r (rampTrack());
    r.d.settings.inertia = 0.0f;
    r.d.post (Cmd::Play); r.run (0.5);
    JogController jog (r.d);
    jog.touch (true);
    // rotate at exactly one 33 1/3 rpm revolution per 1.8 s -> audio should play at 1.0x
    const double dt = 0.005; double pStart = 0;
    for (double tt = 0; tt < 1.5; tt += dt) { if (std::abs (tt - 0.5) < dt * 0.5) pStart = r.posSec(); jog.scratchDelta (JogController::kNominalRadPerSec * dt, dt); r.run (dt); }
    const double meanSpeed = (r.posSec() - pStart) / 1.0;
    check (std::abs (meanSpeed - 1.0) < 0.03, "Jog: one 33 1/3 rpm turn per 1.8 s plays at 1.0x", "mean speed=" + juce::String (meanSpeed, 3));
    jog.touch (false);

    // sensitivity doubles the travel
    r.d.settings.jogSensitivity = 2.0f; jog.touch (true);
    const double p0 = r.posSec();
    for (int k = 0; k < 100; ++k) { jog.scratchDelta (juce::MathConstants<double>::twoPi / 100.0, 0.01); r.run (0.01); }
    r.run (0.1);
    check (std::abs ((r.posSec() - p0) - 3.6) < 0.02, "Jog sensitivity 2.0: one revolution moves 3.6 s of audio", "moved " + juce::String (r.posSec() - p0, 3));
    jog.touch (false);
}

void testBend()
{
    Rig r (rampTrack());
    r.d.settings.inertia = 0.0f; r.d.post (Cmd::Play); r.run (0.5);
    JogController jog (r.d);
    for (int k = 0; k < 40; ++k) { jog.bendVelocity (JogController::kNominalRadPerSec * 0.5); r.run (0.01); }
    const double bent = r.d.status.speed.load();
    r.run (0.5);
    check (bent > 1.04 && std::abs (r.d.status.speed.load() - 1.0) < 0.005, "Pitch bend: speeds up while the ring is turned, then returns to track speed", "bent=" + juce::String (bent, 3));
}

void testCues()
{
    Rig r (rampTrack());
    r.d.settings.inertia = 0.0f;
    r.d.post (Cmd::Seek, 0, 5.0 * 44100.0); r.run (0.05);
    r.d.post (Cmd::CueDown); r.run (0.01); r.d.post (Cmd::CueUp); r.run (0.01);
    check (std::abs (r.d.status.cue.load() - 5.0 * 44100.0) < 64, "Cue: set at current position when stopped");
    r.d.post (Cmd::Play); r.run (1.0);
    r.d.post (Cmd::CueDown); r.run (0.05);
    check (! r.d.status.playing.load() && std::abs (r.d.status.pos.load() - 5.0 * 44100.0) < 1.0, "Cue: returns to the saved position and stops", "pos=" + juce::String (r.d.status.pos.load() / 44100.0, 5));
    r.d.post (Cmd::CueDown); r.run (0.3);
    const bool previewing = r.d.status.playing.load() && r.posSec() > 5.1;
    r.d.post (Cmd::CueUp); r.run (0.05);
    check (previewing && ! r.d.status.playing.load() && std::abs (r.d.status.pos.load() - 5.0 * 44100.0) < 1.0, "Cue preview: plays while held, returns on release");

    r.d.post (Cmd::Seek, 0, 12.3456 * 44100.0); r.run (0.02);
    r.d.post (Cmd::HotCueDown, 2); r.d.post (Cmd::HotCueUp, 2); r.run (0.02);
    const double h = r.d.status.hot[2].load();
    check (std::abs (h - 12.3456 * 44100.0) < 64, "Hot cue: stores the exact playback position", "stored " + juce::String (h / 44100.0, 5) + " s");
    r.d.post (Cmd::Seek, 0, 30.0 * 44100.0); r.run (0.02);
    r.d.post (Cmd::Play); r.run (0.1);
    r.d.post (Cmd::HotCueDown, 2); r.run (0.004);
    check (std::abs (r.d.status.pos.load() - h) < 400, "Hot cue: trigger jumps to the stored position while playing");
    r.d.post (Cmd::HotCueUp, 2); r.d.post (Cmd::HotCueClear, 2); r.run (0.01);
    check (r.d.status.hot[2].load() < 0, "Hot cue: can be removed");
}

void testCueQuantised()
{
    Rig r (rampTrack());
    r.d.settings.inertia = 0.0f; r.d.setGrid (120.0, 0.0); r.d.settings.quantize = true;
    r.d.post (Cmd::Seek, 0, 5.2 * 44100.0); r.run (0.02);
    r.d.post (Cmd::CueDown); r.d.post (Cmd::CueUp); r.run (0.02);
    check (std::abs (r.d.status.cue.load() - 5.0 * 44100.0) < 1.0 && std::abs (r.d.status.pos.load() - r.d.status.cue.load()) < 1.0,
           "Cue + quantise: playhead lands on the snapped cue point");
    r.d.post (Cmd::CueDown); r.run (0.3);
    const bool previewing = r.d.status.playing.load();
    r.d.post (Cmd::CueUp); r.run (0.02);
    check (previewing && ! r.d.status.playing.load(), "Cue + quantise: second press previews");
}

// ============================================================================================ TRACK HANDOFF
// The load hook runs inside drainCommands(), so "a new request arrives mid-activation" is forced, not hoped for.
struct Interleave
{
    DeckEngine* d = nullptr; int stage = -1; std::function<void()> act;
    static void hook (void* c, int st)
    {
        auto* self = static_cast<Interleave*> (c);
        if (st == self->stage && self->act) { auto f = std::move (self->act); self->act = nullptr; f(); }
    }
    void arm (int st, std::function<void()> f) { stage = st; act = std::move (f); d->loadHook = hook; d->loadHookContext = this; }
};

bool activeIs (DeckEngine& d, double frames, double start, double cue)
{
    float L[64], R[64]; d.render (L, R, 64);
    return d.status.trackFrames.load() == frames && d.status.pos.load() == start && d.status.cue.load() == cue;
}

void testHandoffDeterministic()
{
    for (int stage = 0; stage < 2; ++stage)
    {
        DeckEngine d (0); d.prepare (SR); Interleave il; il.d = &d;
        auto a = rampTrack (1.0), b = rampTrack (2.0);
        const double fa = (double) a->numFrames, fb = (double) b->numFrames;
        std::weak_ptr<TrackData> wa = a;
        d.loadTrack (a, 100, 200); a.reset();
        il.arm (stage, [&] { d.loadTrack (b, 300, 400); d.collectGarbage(); });
        d.drainCommands();
        const auto where = juce::String (stage == 0 ? " (before parameters are read)" : " (after activation is published)");
        const bool isA = activeIs (d, fa, 100, 200);
        check (isA, "Handoff: A keeps A's start/cue when B arrives mid-activation" + where,
               "pos=" + juce::String (d.status.pos.load()) + " cue=" + juce::String (d.status.cue.load()));
        d.collectGarbage();
        check (! wa.expired(), "Handoff: the playing track survives collection while another is pending" + where);
        d.drainCommands();
        check (activeIs (d, fb, 300, 400), "Handoff: B then activates with B's start/cue" + where);
        d.collectGarbage();
        check (wa.expired() && d.getTrack() == b, "Handoff: A is reclaimed once B is acknowledged" + where);
    }
    {   // a request the audio thread never saw is released immediately (bounded memory with no audio device)
        DeckEngine d (0); d.prepare (SR);
        auto a = rampTrack (0.1); std::weak_ptr<TrackData> wa = a;
        d.loadTrack (a); a.reset(); d.loadTrack (rampTrack (0.2));
        check (wa.expired(), "Handoff: a superseded, never-activated load is released");
    }
    {   // unload / load / unload: only the newest request may win
        DeckEngine d (0); d.prepare (SR); Interleave il; il.d = &d;
        auto a = rampTrack (1.0), b = rampTrack (2.0);
        d.loadTrack (a, 1, 2); d.drainCommands(); d.collectGarbage();
        d.unloadTrack(); d.loadTrack (b, 3, 4); d.unloadTrack(); d.drainCommands(); d.collectGarbage();
        check (! d.status.loaded.load() && d.getTrack() == nullptr, "Handoff: unload-load-unload ends unloaded");
        d.drainCommands();
        check (! d.status.loaded.load(), "Handoff: nothing stale reappears on a later block");
        d.loadTrack (a, 1, 2);
        il.arm (0, [&] { d.unloadTrack(); d.loadTrack (b, 3, 4); d.unloadTrack(); d.collectGarbage(); });
        d.drainCommands(); d.drainCommands(); d.collectGarbage(); d.drainCommands();
        check (! d.status.loaded.load() && d.getTrack() == nullptr, "Handoff: unload-load-unload during an activation ends unloaded");
    }
    {   // consuming a load on the audio thread neither allocates nor frees
        DeckEngine d (0); d.prepare (SR);
        d.loadTrack (rampTrack (0.1)); d.drainCommands(); d.loadTrack (rampTrack (0.2));
        g_allocCount = 0; g_freeCount = 0; g_trackAllocs = true; d.drainCommands(); g_trackAllocs = false;
        check (g_allocCount.load() == 0 && g_freeCount.load() == 0, "Handoff: activation does no heap alloc/free on the audio thread");
    }
}

void testHandoffStress()
{
    DeckEngine d (0); d.prepare (SR);
    std::atomic<bool> stop { false }; std::atomic<int> mismatches { 0 }, activations { 0 };
    std::thread audio ([&]
    {
        float L[64], R[64];
        while (! stop.load())
        {
            d.drainCommands(); d.render (L, R, 64);
            const double n = d.status.trackFrames.load();       // every track has a unique length; cue = half of it
            if (d.status.cue.load() != std::floor (n / 2)) ++mismatches;
            if (n > 0) ++activations;
        }
    });
    juce::Random rng (1234);
    std::shared_ptr<TrackData> last; std::vector<std::weak_ptr<TrackData>> all;
    for (int i = 0; i < 6000; ++i)
    {
        const int what = rng.nextInt (4);
        if (what == 0) { d.unloadTrack(); last.reset(); }
        else
        {
            last = makeTrack ([] (double, float& l, float& r) { l = r = 0.1f; }, (400 + i) / 44100.0);
            const auto n = last->numFrames;
            d.loadTrack (last, (double) (n / 4), (double) (n / 2)); all.push_back (last);
        }
        if (what != 3) d.collectGarbage();
        if (i % 3 == 0) std::this_thread::yield();
    }
    stop = true; audio.join();
    d.drainCommands(); d.collectGarbage();
    check (mismatches.load() == 0, "Handoff stress: no block saw a track with another request's cue", "mismatches=" + juce::String (mismatches.load()) + " blocks=" + juce::String (activations.load()));
    check (d.getTrack() == last, "Handoff stress: final state is the last request");
    int alive = 0; for (auto& w : all) if (! w.expired()) ++alive;
    check (alive == (last ? 1 : 0), "Handoff stress: every replaced track is reclaimed", "alive=" + juce::String (alive));
}

void testDeckLoadShutdown()
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_deck_shutdown_test");
    dir.deleteRecursively(); dir.createDirectory();
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    auto source = rampTrack (2.0);
    const auto file = dir.getChildFile ("queued.wav");
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::FileOutputStream> os (file.createOutputStream());
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (os.get(), source->sampleRate, 2, 16, {}, 0));
    bool fixtureWritten = writer != nullptr;
    if (writer) { os.release(); fixtureWritten = writer->writeFromAudioSampleBuffer (source->audio, 0, (int) source->numFrames); }
    writer.reset(); source.reset();

    AudioEngine engine; engine.prepare (SR, 512);
    juce::ThreadPool pool (1);
    juce::WaitableEvent releaseWorker;
    std::atomic<bool> blockerEntered { false };
    pool.addJob ([&] { blockerEntered.store (true, std::memory_order_release); releaseWorker.wait(); });
    for (int i = 0; i < 500 && ! blockerEntered.load (std::memory_order_acquire); ++i) juce::Thread::sleep (1);
    bool callbackAfterDestruction = false;
    {
        Library library (dir);
        DeckController deck (0, engine, library, fm, pool);
        deck.onTrackChanged = [&] { callbackAfterDestruction = true; };
        deck.loadFile (file); // queued behind the blocker, so destruction precedes worker execution
    }
    releaseWorker.signal();
    pool.removeAllJobs (true, -1); // deterministically wait for the cancelled worker to exit
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    check (fixtureWritten && blockerEntered.load() && pool.getNumJobs() == 0 && ! callbackAfterDestruction,
           "Deck loading: queued work is cancelled safely when its controller is destroyed");
    dir.deleteRecursively();
}

void testCueRestore()
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_cue_test"); dir.deleteRecursively(); dir.createDirectory();
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    auto write = [&] (const char* name)
    {
        auto t = rampTrack (20.0); juce::WavAudioFormat wav; auto f = dir.getChildFile (name);
        std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream()); std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), 44100.0, 2, 16, {}, 0)); os.release(); w->writeFromAudioSampleBuffer (t->audio, 0, (int) t->numFrames);
        return f;
    };
    const auto fa = write ("a.wav"), fb = write ("b.wav");
    AudioEngine eng; eng.prepare (SR, 512);
    juce::ThreadPool pool (1);
    Library lib (dir);
    lib.addOrUpdate (fa, fm).cue = 5.0; lib.addOrUpdate (fb, fm).cue = 7.0;
    DeckController dc (0, eng, lib, fm, pool);
    auto waitFor = [&] (const juce::File& f) { for (int i = 0; i < 1000 && ! (dc.track() && dc.track()->path == f.getFullPathName()); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (10); };
    dc.loadFile (fa); waitFor (fa);
    eng.deck (0).drainCommands();
    check (eng.deck (0).status.cue.load() == 5.0 * 44100.0, "Saved cue is restored in frames, not seconds", "cue frame=" + juce::String (eng.deck (0).status.cue.load()));
    dc.tick();
    dc.loadFile (fb); waitFor (fb);
    dc.tick();                                   // audio has NOT run since B was submitted
    check (std::abs (lib.find (fb.getFullPathName())->cue - 7.0) < 1.0e-6, "Previous track's cue is not saved onto a pending track", "b.cue=" + juce::String (lib.find (fb.getFullPathName())->cue));
    dir.deleteRecursively();
}

void testLibrarySaveIntegrity()
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_library_save_test");
    dir.deleteRecursively(); dir.createDirectory();
    const auto libraryFile = dir.getChildFile ("library.xml");

    // A failed replacement must leave the previous complete library in place,
    // and the dirty state must allow a later retry.
    {
        Library lib (dir);
        lib.markDirty();
        const bool initialSave = lib.save();
        const auto original = libraryFile.loadFileAsString();
        lib.noteLoaded ("retry-after-failed-save.wav");
        libraryFile.setReadOnly (true);
        const bool failedSave = ! lib.save();
        const bool originalPreserved = libraryFile.loadFileAsString() == original;
        libraryFile.setReadOnly (false);
        const bool retrySucceeded = lib.saveIfDirty() && juce::XmlDocument::parse (libraryFile) != nullptr;
        check (initialSave && failedSave && originalPreserved && retrySucceeded,
               "Library save: failed replacement preserves the previous XML and remains retryable",
               "initial=" + juce::String (initialSave ? "true" : "false") + " failed=" + juce::String (failedSave ? "true" : "false")
                   + " preserved=" + juce::String (originalPreserved ? "true" : "false") + " retry=" + juce::String (retrySucceeded ? "true" : "false"));
    }

    // A malformed library is backed up before the empty replacement is allowed.
    {
        auto recoveryDir = dir.getChildFile ("recovery");
        recoveryDir.createDirectory();
        const auto damaged = recoveryDir.getChildFile ("library.xml");
        const juce::String damagedText = "<ChoomLibrary><Track";
        damaged.replaceWithText (damagedText);
        Library lib (recoveryDir);
        lib.load();
        juce::Array<juce::File> backups;
        recoveryDir.findChildFiles (backups, juce::File::findFiles, false, "library.xml.corrupt-*");
        const bool backupPreserved = backups.size() == 1 && backups[0].loadFileAsString() == damagedText;
        const bool recoveredSave = lib.saveIfDirty() && juce::XmlDocument::parse (damaged) != nullptr;
        check (backupPreserved && recoveredSave,
               "Library recovery: malformed XML is preserved before a valid replacement is saved",
               "backups=" + juce::String (backups.size()) + " recovered=" + juce::String (recoveredSave ? "true" : "false"));
    }
    dir.deleteRecursively();
}

void testLibraryAnalysisFailurePreservesManualBpm()
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_library_analysis_failure_test");
    dir.deleteRecursively(); dir.createDirectory();
    const auto file = dir.getChildFile ("manual-bpm.wav");
    file.replaceWithText ("test fixture");

    Library lib (dir);
    PreparedTrackInfo prepared; prepared.path = file.getFullPathName(); prepared.title = "Manual BPM";
    prepared.size = file.getSize(); prepared.mtime = file.getLastModificationTime().toMilliseconds();
    lib.importPrepared ({ prepared });
    auto* info = lib.find (prepared.path);
    if (info != nullptr)
    {
        info->bpm = 127.5;
        info->gridOffset = 0.321;
        info->key = 4;
        info->analysed = false;
    }

    Analysis failed;
    lib.storeAnalysis (prepared.path, failed, file);
    const bool manualTempoPreserved = info != nullptr
        && std::abs (info->bpm - 127.5) < 1.0e-9
        && std::abs (info->gridOffset - 0.321) < 1.0e-9
        && ! info->analysed;

    failed.key = 9;
    lib.storeAnalysis (prepared.path, failed, file);
    const bool independentKeyStored = info != nullptr && info->key == 9
        && std::abs (info->bpm - 127.5) < 1.0e-9
        && std::abs (info->gridOffset - 0.321) < 1.0e-9
        && ! info->analysed;

    check (manualTempoPreserved && independentKeyStored,
           "Library analysis: invalid BPM preserves manual tempo/grid while a valid key can update independently");
    dir.deleteRecursively();
}

void testLibraryBulkRemove()
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_library_bulk_remove_test");
    dir.deleteRecursively(); dir.createDirectory();
    const auto first = dir.getChildFile ("first.wav");
    const auto second = dir.getChildFile ("second.wav");
    first.replaceWithText ("audio-one"); second.replaceWithText ("audio-two");

    Library lib (dir);
    PreparedTrackInfo a; a.path = first.getFullPathName(); a.title = "First";
    a.size = first.getSize(); a.mtime = first.getLastModificationTime().toMilliseconds();
    PreparedTrackInfo b; b.path = second.getFullPathName(); b.title = "Second";
    b.size = second.getSize(); b.mtime = second.getLastModificationTime().toMilliseconds();
    lib.importPrepared ({ a, b });
    Crate crate; crate.name = "Test crate"; crate.paths.add (a.path); crate.paths.add (b.path);
    lib.crates.push_back (crate);
    lib.noteLoaded (a.path); lib.noteLoaded (b.path);
    lib.remove (a.path); lib.remove (b.path);

    const bool libraryEmpty = lib.tracks().empty();
    const bool crateClean = lib.crates[0].paths.isEmpty();
    const bool recentClean = lib.recent.isEmpty();
    const bool sourceFilesPreserved = first.existsAsFile() && second.existsAsFile();
    check (libraryEmpty && crateClean && recentClean && sourceFilesPreserved,
           "Library remove: bulk removals clear track, crate and recent references without deleting source audio");
    lib.saveIfDirty();
    Library reloaded (dir); reloaded.load();
    check (reloaded.tracks().empty() && reloaded.crates.size() == 1
               && reloaded.crates[0].paths.isEmpty() && reloaded.recent.isEmpty(),
           "Library remove: bulk-removal state persists cleanly after reload");
    dir.deleteRecursively();
}

void testLibraryPreparedImport()
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_library_import_test");
    dir.deleteRecursively(); dir.createDirectory();
    const auto audioFile = dir.getChildFile ("prepared.wav");
    audioFile.replaceWithData ("fixture", 7);
    Library lib (dir);
    PreparedTrackInfo item;
    item.path = audioFile.getFullPathName(); item.title = "Prepared title"; item.artist = "Prepared artist";
    item.album = "Prepared album"; item.duration = 123.5; item.sampleRate = 48000.0;
    item.size = audioFile.getSize(); item.mtime = audioFile.getLastModificationTime().toMilliseconds();
    lib.importPrepared ({ item });
    auto* track = lib.find (item.path);
    const bool inserted = track != nullptr && track->title == item.title && track->artist == item.artist
                       && std::abs (track->duration - item.duration) < 1.0e-9 && track->sampleRate == item.sampleRate;
    if (track != nullptr) { track->analysed = true; track->bpm = 128.0; }
    auto unchanged = item; unchanged.title = "Should not overwrite unchanged metadata";
    lib.importPrepared ({ unchanged });
    const bool preserved = track != nullptr && track->title == item.title && track->analysed && track->bpm == 128.0;
    auto changed = item; ++changed.size; changed.title = "Updated title";
    lib.importPrepared ({ changed });
    const bool invalidated = track != nullptr && track->title == "Updated title" && ! track->analysed && track->bpm == 0.0;
    check (inserted && preserved && invalidated,
           "Library import: prepared metadata commits on message thread and preserves/invalidates analysis by file identity");
    dir.deleteRecursively();
}

void testLoops()
{
    Rig r (rampTrack());
    r.d.settings.inertia = 0.0f; r.d.settings.startTime = 0.02f;
    r.d.setGrid (120.0, 0.0);
    r.d.settings.quantize = true;
    r.d.post (Cmd::Seek, 0, 4.07 * 44100.0); r.run (0.02);
    r.d.post (Cmd::AutoLoop, 0, 4.0); r.run (0.01);
    check (std::abs (r.d.status.loopIn.load() / 44100.0 - 4.0) < 0.0005 && std::abs ((r.d.status.loopOut.load() - r.d.status.loopIn.load()) / 44100.0 - 2.0) < 0.0005,
           "Loop: 4-beat auto loop is quantised to the grid and exactly 2.0 s at 120 BPM", "in=" + juce::String (r.d.status.loopIn.load() / 44100.0, 4) + " len=" + juce::String ((r.d.status.loopOut.load() - r.d.status.loopIn.load()) / 44100.0, 4));
    r.d.post (Cmd::Play); r.run (0.05);
    double minP = 1e9, maxP = 0; int wraps = 0; double prev = r.d.status.pos.load(); float L[128], R[128]; double firstWrapT = -1; double t = 0;
    for (int n = 0; n < (int) (SR * 7.0); n += 128, t += 128 / SR)
    {
        r.d.drainCommands(); r.d.render (L, R, 128);
        const double p = r.d.status.pos.load(); minP = std::min (minP, p); maxP = std::max (maxP, p);
        if (p < prev - 1000) { ++wraps; if (firstWrapT < 0) firstWrapT = t; } prev = p;
    }
    check (minP >= 4.0 * 44100.0 - 200 && maxP <= 6.0 * 44100.0 + 400 && wraps >= 2, "Loop: playback stays inside the loop and wraps repeatedly", "range " + juce::String (minP / 44100, 3) + ".." + juce::String (maxP / 44100, 3) + " s, wraps=" + juce::String (wraps));
    r.d.post (Cmd::LoopHalve); r.run (0.01);
    check (std::abs ((r.d.status.loopOut.load() - r.d.status.loopIn.load()) / 44100.0 - 1.0) < 0.001, "Loop: halve -> 2 beats (1.0 s)");
    r.d.post (Cmd::LoopDouble); r.d.post (Cmd::LoopDouble); r.run (0.01);
    check (std::abs ((r.d.status.loopOut.load() - r.d.status.loopIn.load()) / 44100.0 - 4.0) < 0.001, "Loop: double x2 -> 8 beats (4.0 s)");
    r.d.post (Cmd::LoopToggle); r.run (0.01);
    check (! r.d.status.loopActive.load(), "Loop: deactivate");
    r.d.post (Cmd::LoopToggle); r.run (0.01);
    check (r.d.status.loopActive.load(), "Loop: reloop reactivates the stored loop");
    // manual in/out
    r.d.post (Cmd::LoopClear); r.d.settings.quantize = false;
    r.d.post (Cmd::Seek, 0, 10.0 * 44100.0); r.run (0.01); r.d.post (Cmd::LoopIn); r.run (0.01);
    r.d.post (Cmd::Seek, 0, 11.234 * 44100.0); r.run (0.01); r.d.post (Cmd::LoopOut); r.run (0.01);
    check (r.d.status.loopActive.load() && std::abs ((r.d.status.loopOut.load() - r.d.status.loopIn.load()) / 44100.0 - 1.234) < 0.002, "Loop: manual in/out");

    r.d.post (Cmd::Pause); r.run (0.1);
    r.d.post (Cmd::Seek, 0, 30.0 * 44100.0); r.run (0.01);
    check (! r.d.status.loopActive.load() && std::abs (r.d.status.pos.load() - 30.0 * 44100.0) < 2.0,
           "Loop: seek outside loop exits immediately at requested position");
    r.d.post (Cmd::HotCueDown, 3); r.d.post (Cmd::HotCueUp, 3); r.run (0.01);
    r.d.post (Cmd::Seek, 0, 10.5 * 44100.0); r.run (0.01);
    r.d.post (Cmd::LoopToggle); r.run (0.01);
    r.d.post (Cmd::HotCueDown, 3); r.d.post (Cmd::HotCueUp, 3); r.run (0.01);
    check (! r.d.status.loopActive.load() && std::abs (r.d.status.pos.load() - 30.0 * 44100.0) < 2.0,
           "Loop: hot cue outside active loop exits loop and preserves hot-cue destination");
}

// ============================================================================================ MIXER
void testMixerFlat()
{
    AudioEngine e; e.prepare (SR, 512);
    auto tone = makeTrack ([] (double t, float& l, float& r) { l = r = 0.15f * (float) (std::sin (2 * juce::MathConstants<double>::pi * 100 * t) + std::sin (2 * juce::MathConstants<double>::pi * 1000 * t) + std::sin (2 * juce::MathConstants<double>::pi * 8000 * t)); }, 20.0);
    settle (e, 0, tone);
    e.params["master.gain"].setActual (0.0f);
    e.post (Cmd::Play, 0);
    juce::AudioBuffer<float> out (2, (int) (SR * 3)); e.renderOffline (out);
    const int off = (int) SR, n = (int) (SR * 1.5);
    const float* x = out.getReadPointer (0) + off;
    // the track plays at 44.1k on a 48k device, so frequencies scale by 44.1/48
    const double k = 1.0;
    const double l = goertzelDb (x, n, 100 * k, SR), m = goertzelDb (x, n, 1000 * k, SR), h = goertzelDb (x, n, 8000 * k, SR);
    const double ref = 20 * std::log10 (0.15);
    if (g_verbose) logf ("   [dbg] out peak=%.5f rms=%.5f  masterGain=%.2f dB\n", out.getMagnitude (0, (int) SR, (int) SR), out.getRMSLevel (0, (int) SR, (int) SR), e.params["master.gain"].get());
    check (std::abs (l - ref) < 0.7 && std::abs (m - ref) < 0.7 && std::abs (h - ref) < 0.7, "Mixer: flat EQ + unity path is transparent (100 Hz / 1 kHz / 8 kHz)",
           juce::String (l - ref, 2) + " / " + juce::String (m - ref, 2) + " / " + juce::String (h - ref, 2) + " dB");
    // stopped deck: silence, no DC
    e.post (Cmd::Pause, 0); juce::AudioBuffer<float> o2 (2, (int) SR); e.renderOffline (o2);
    check (o2.getMagnitude (1, (int) (SR * 0.7), (int) (SR * 0.3)) < 1e-4f, "Transport: paused deck outputs silence");
}

void testEqKillAndFilter()
{
    for (int band = 0; band < 3; ++band)
    {
        AudioEngine e; e.prepare (SR, 512);
        auto tone = makeTrack ([] (double t, float& l, float& r) { l = r = 0.15f * (float) (std::sin (2 * juce::MathConstants<double>::pi * 100 * t) + std::sin (2 * juce::MathConstants<double>::pi * 1000 * t) + std::sin (2 * juce::MathConstants<double>::pi * 8000 * t)); }, 20.0);
        settle (e, 0, tone); e.params["master.gain"].setActual (0.0f);
        const char* ids[3] = { "deck1.killLow", "deck1.killMid", "deck1.killHigh" };
        e.params[ids[band]].setActual (1.0f);
        e.post (Cmd::Play, 0);
        juce::AudioBuffer<float> out (2, (int) (SR * 3)); e.renderOffline (out);
        const float* x = out.getReadPointer (0) + (int) SR; const int n = (int) (SR * 1.5); const double k = 1.0;
        double lv[3] = { goertzelDb (x, n, 100 * k, SR), goertzelDb (x, n, 1000 * k, SR), goertzelDb (x, n, 8000 * k, SR) };
        const double ref = 20 * std::log10 (0.15);
        bool ok = lv[band] - ref < -30.0;
        for (int b = 0; b < 3; ++b) if (b != band) ok = ok && std::abs (lv[b] - ref) < 1.5;
        const char* nm[3] = { "Low", "Mid", "High" };
        check (ok, juce::String ("EQ: ") + nm[band] + " kill removes that band only", "killed band " + juce::String (lv[band] - ref, 1) + " dB; others " + juce::String (lv[(band + 1) % 3] - ref, 1) + "/" + juce::String (lv[(band + 2) % 3] - ref, 1) + " dB");
    }
    {   // EQ range
        AudioEngine e; e.prepare (SR, 512);
        auto tone = makeTrack ([] (double t, float& l, float& r) { l = r = 0.1f * (float) std::sin (2 * juce::MathConstants<double>::pi * 100 * t); }, 20.0);
        settle (e, 0, tone); e.params["master.gain"].setActual (0.0f);
        e.params["deck1.eqLow"].setNorm (1.0f); e.post (Cmd::Play, 0);
        juce::AudioBuffer<float> out (2, (int) (SR * 3)); e.renderOffline (out);
        const double g = goertzelDb (out.getReadPointer (0) + (int) SR, (int) (SR * 1.5), 100 * 1.0, SR) - 20 * std::log10 (0.1);
        check (std::abs (g - 6.0) < 0.8, "EQ: full boost gives +6 dB", juce::String (g, 2) + " dB");
    }
    {   // filter
        AudioEngine e; e.prepare (SR, 512);
        auto tone = makeTrack ([] (double t, float& l, float& r) { l = r = 0.15f * (float) (std::sin (2 * juce::MathConstants<double>::pi * 100 * t) + std::sin (2 * juce::MathConstants<double>::pi * 8000 * t)); }, 20.0);
        settle (e, 0, tone); e.params["master.gain"].setActual (0.0f); e.params["deck1.filter"].setNorm (0.1f); e.post (Cmd::Play, 0);
        juce::AudioBuffer<float> out (2, (int) (SR * 3)); e.renderOffline (out);
        const float* x = out.getReadPointer (0) + (int) SR; const int n = (int) (SR * 1.5); const double k = 1.0; const double ref = 20 * std::log10 (0.15);
        const double lo = goertzelDb (x, n, 100 * k, SR) - ref, hi = goertzelDb (x, n, 8000 * k, SR) - ref;
        check (hi < -30.0 && lo > -3.0, "Filter: low-pass sweep removes 8 kHz, keeps 100 Hz", juce::String (lo, 1) + " / " + juce::String (hi, 1) + " dB");
    }
}

void testCrossfader()
{
    auto run = [] (float pos, int curve, float slope, double& a, double& b)
    {
        AudioEngine e; e.prepare (SR, 512);
        auto ta = makeTrack ([] (double t, float& l, float& r) { l = r = 0.2f * (float) std::sin (2 * juce::MathConstants<double>::pi * 1000 * t); }, 20.0);
        auto tb = makeTrack ([] (double t, float& l, float& r) { l = r = 0.2f * (float) std::sin (2 * juce::MathConstants<double>::pi * 2000 * t); }, 20.0);
        settle (e, 0, ta); settle (e, 1, tb); e.params["master.gain"].setActual (0.0f);
        e.params["xf.pos"].setActual (pos); e.params["xf.curve"].setActual ((float) curve); e.params["xf.slope"].setActual (slope);
        e.post (Cmd::Play, 0); e.post (Cmd::Play, 1);
        juce::AudioBuffer<float> out (2, (int) (SR * 2)); e.renderOffline (out);
        const float* x = out.getReadPointer (0) + (int) (SR * 0.8); const int n = (int) (SR * 1.0); const double k = 1.0;
        a = goertzelDb (x, n, 1000 * k, SR) - 20 * std::log10 (0.2); b = goertzelDb (x, n, 2000 * k, SR) - 20 * std::log10 (0.2);
    };
    double a, b;
    run (0.0f, 0, 0.5f, a, b); check (std::abs (a) < 0.5 && b < -60, "Crossfader: full A -> deck B inaudible", juce::String (a, 1) + " / " + juce::String (b, 1) + " dB");
    run (1.0f, 0, 0.5f, a, b); check (a < -60 && std::abs (b) < 0.5, "Crossfader: full B -> deck A inaudible", juce::String (a, 1) + " / " + juce::String (b, 1) + " dB");
    run (0.5f, 0, 0.5f, a, b); check (std::abs (a + 3.0) < 0.6 && std::abs (b + 3.0) < 0.6, "Crossfader: equal-power centre is -3 dB on both", juce::String (a, 1) + " / " + juce::String (b, 1) + " dB");
    run (0.5f, 2, 1.0f, a, b); check (a > -1.0 && b > -1.0, "Crossfader: scratch/cut curve keeps both channels at full level in the centre", juce::String (a, 1) + " / " + juce::String (b, 1) + " dB");
    run (0.3f, 0, 0.5f, a, b); const double a30 = a, b30 = b; run (0.7f, 0, 0.5f, a, b);
    check (a30 > b30 && b > a, "Crossfader: continuous - relative levels move monotonically", "0.3: " + juce::String (a30 - b30, 1) + " dB, 0.7: " + juce::String (a - b, 1) + " dB");
    {   // channel fader
        AudioEngine e; e.prepare (SR, 512);
        auto ta = makeTrack ([] (double t, float& l, float& r) { l = r = 0.2f * (float) std::sin (2 * juce::MathConstants<double>::pi * 1000 * t); }, 20.0);
        settle (e, 0, ta); e.params["master.gain"].setActual (0.0f); e.params["deck1.fader"].setActual (0.5f); e.post (Cmd::Play, 0);
        juce::AudioBuffer<float> out (2, (int) (SR * 2)); e.renderOffline (out);
        const double g = goertzelDb (out.getReadPointer (0) + (int) (SR * 0.8), (int) SR, 1000 * 1.0, SR) - 20 * std::log10 (0.2);
        check (std::abs (g + 12.0) < 0.8, "Channel fader at 0.5 -> -12 dB (audio taper)", juce::String (g, 1) + " dB");
    }
}

void testFx()
{
    // echo timing: impulses in, delayed copies out at beat-synchronous spacing
    {
        AudioEngine e; e.prepare (SR, 512);
        auto imp = makeTrack ([] (double t, float& l, float& r) { l = r = (std::abs (t - 1.0) < 0.0003) ? 0.8f : 0.0f; }, 10.0, SR);
        settle (e, 0, imp); e.deck (0).setGrid (120.0, 0.0); e.params["master.gain"].setActual (0.0f);
        e.fx[0].type->setActual ((float) FxType::Delay); e.fx[0].on->setActual (1); e.fx[0].mix->setActual (1.0f); e.fx[0].p1->setActual (0.0f);
        e.fx[0].div->setActual (2.0f); e.fx[0].sync->setActual (1); e.fx[0].aA->setActual (1); e.fx[1].on->setActual (0);
        e.deck (0).pitch.store (0.0f);
        e.post (Cmd::Play, 0);
        juce::AudioBuffer<float> out (2, (int) (SR * 3)); e.renderOffline (out);
        // find the two largest peaks
        const float* x = out.getReadPointer (0); int i1 = 0, i2 = 0; float m1 = 0, m2 = 0;
        for (int i = 0; i < out.getNumSamples(); ++i) { const float a = std::abs (x[i]); if (a > m1) { if (std::abs (i - i1) > 2000) { m2 = m1; i2 = i1; } m1 = a; i1 = i; } else if (a > m2 && std::abs (i - i1) > 2000) { m2 = a; i2 = i; } }
        const double dt = std::abs (i2 - i1) / SR;
        check (std::abs (dt - 0.25) < 0.004 && m2 > 0.4f, "FX Delay: beat-synced 1/2-beat echo at 120 BPM = 0.250 s", "spacing " + juce::String (dt, 4) + " s, echo level " + juce::String (m2 / m1, 2));
    }
    // every effect: audible effect on the signal, finite output, correct bypass
    const char* names[] = { "", "HPF", "LPF", "Echo", "Delay", "Reverb", "Flanger", "Phaser", "Chorus", "Beat repeat", "Noise" };
    for (int t = 1; t < (int) FxType::Count; ++t)
    {
        auto render = [&] (bool fxOn, juce::AudioBuffer<float>& out)
        {
            AudioEngine e; e.prepare (SR, 512);
            auto sig = makeTrack ([] (double tt, float& l, float& r)
            { const double beat = std::fmod (tt, 0.5); const double env = std::exp (-beat * 12.0); l = r = (float) (0.5 * env * std::sin (2 * juce::MathConstants<double>::pi * (60 + 200 * env) * beat) + 0.1 * std::sin (2 * juce::MathConstants<double>::pi * 3000 * tt)); }, 20.0);
            settle (e, 0, sig); e.deck (0).setGrid (120.0, 0.0); e.params["master.gain"].setActual (0.0f);
            e.fx[0].type->setActual ((float) t); e.fx[0].on->setActual (fxOn ? 1.0f : 0.0f); e.fx[0].mix->setActual (0.8f); e.fx[0].p1->setActual (0.6f); e.fx[0].p2->setActual (0.5f); e.fx[0].aA->setActual (1);
            e.post (Cmd::Play, 0); e.renderOffline (out);
        };
        juce::AudioBuffer<float> a (2, (int) (SR * 4)), b (2, (int) (SR * 4));
        render (false, a); render (true, b);
        double diff = 0; bool finite = true; float pk = 0;
        for (int i = (int) SR; i < a.getNumSamples(); ++i) { const float d = b.getSample (0, i) - a.getSample (0, i); diff += d * d; if (! std::isfinite (b.getSample (0, i))) finite = false; pk = std::max (pk, std::abs (b.getSample (0, i))); }
        diff = std::sqrt (diff / (a.getNumSamples() - SR));
        check (finite && diff > 0.01 && pk <= 1.0f, juce::String ("FX ") + names[t] + ": processes audio (difference from bypass RMS " + juce::String (diff, 3) + ")");
    }
    // beat repeat: captured slice repeats with the beat-division period
    {
        AudioEngine e; e.prepare (SR, 512);
        auto saw = makeTrack ([] (double t, float& l, float& r) { l = r = (float) (0.5 * std::sin (2 * juce::MathConstants<double>::pi * 220 * t * (1.0 + 0.3 * t))); }, 20.0, SR);
        settle (e, 0, saw); e.deck (0).setGrid (120.0, 0.0); e.params["master.gain"].setActual (0.0f);
        e.fx[0].type->setActual ((float) FxType::BeatRepeat); e.fx[0].mix->setActual (1.0f); e.fx[0].div->setActual (2.0f); e.fx[0].aA->setActual (1); e.fx[0].on->setActual (0);
        e.post (Cmd::Play, 0);
        juce::AudioBuffer<float> pre (2, (int) (SR * 2)); e.renderOffline (pre);
        e.fx[0].on->setActual (1);
        juce::AudioBuffer<float> out (2, (int) (SR * 2)); e.renderOffline (out);
        const int per = (int) (0.25 * SR);
        double err = 0, ref = 0; for (int i = (int) (0.3 * SR); i < (int) (1.5 * SR); ++i) { err += std::pow (out.getSample (0, i) - out.getSample (0, i - per), 2); ref += std::pow (out.getSample (0, i), 2); }
        check (err / ref < 0.05, "FX Beat repeat: output is periodic at the 1/2-beat division (0.25 s)", "relative error " + juce::String (err / ref, 4));
    }
}

void testReverbWetDry()
{
    auto render = [] (float mix)
    {
        EffectProcessor fx;
        fx.prepare (SR);
        FxSnapshot s;
        s.type = FxType::Reverb; s.on = true; s.mix = mix; s.p1 = 0.55f; s.p2 = 0.35f;
        const int total = (int) (SR * 2);
        juce::AudioBuffer<float> out (2, total);
        float L[512], R[512];
        for (int base = 0; base < total; base += 512)
        {
            const int n = std::min (512, total - base);
            for (int i = 0; i < n; ++i)
            {
                const float v = 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * (base + i) / SR);
                L[i] = R[i] = v;
            }
            fx.process (L, R, n, s);
            for (int i = 0; i < n; ++i) { out.setSample (0, base + i, L[i]); out.setSample (1, base + i, R[i]); }
        }
        return out;
    };

    auto dry = render (0.0f), wet = render (1.0f), half = render (0.5f);
    double dryError = 0.0, crossfadeError = 0.0, wetEnergy = 0.0;
    for (int i = SR / 2; i < dry.getNumSamples(); ++i)
    {
        const float source = 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / SR);
        dryError = std::max (dryError, (double) std::abs (dry.getSample (0, i) - source));
        const float expected = 0.5f * (dry.getSample (0, i) + wet.getSample (0, i));
        crossfadeError = std::max (crossfadeError, (double) std::abs (half.getSample (0, i) - expected));
        wetEnergy += (double) wet.getSample (0, i) * wet.getSample (0, i);
    }
    check (dryError < 1.0e-5, "FX Reverb: 0% wet is an unchanged dry signal", juce::String (dryError, 8));
    check (crossfadeError < 1.0e-5, "FX Reverb: 50% mix is a per-sample linear crossfade of dry and wet", juce::String (crossfadeError, 8));
    check (wetEnergy > 1.0, "FX Reverb: 100% wet produces a wet-only signal");

    // Switching away from and back to reverb must discard its previous tail.
    EffectProcessor resetFx;
    resetFx.prepare (SR);
    FxSnapshot resetState;
    resetState.type = FxType::Reverb; resetState.on = true; resetState.mix = 1.0f;
    float L[512], R[512];
    for (int block = 0; block < 100; ++block)
    {
        for (int i = 0; i < 512; ++i)
        {
            const float v = 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * (block * 512 + i) / SR);
            L[i] = R[i] = v;
        }
        resetFx.process (L, R, 512, resetState);
    }
    resetState.type = FxType::HPF;
    std::fill (L, L + 512, 0.0f); std::fill (R, R + 512, 0.0f);
    resetFx.process (L, R, 512, resetState);
    resetState.type = FxType::Reverb;
    std::fill (L, L + 512, 0.0f); std::fill (R, R + 512, 0.0f);
    resetFx.process (L, R, 512, resetState);
    float residual = 0.0f;
    for (int i = 0; i < 512; ++i) residual = std::max (residual, std::max (std::abs (L[i]), std::abs (R[i])));
    check (residual < 1.0e-7f, "FX Reverb: switching effect types clears the previous reverb tail", juce::String (residual, 9));
}

void testJogThreadSafety()
{
    DeckEngine deck (0);
    JogController jog (deck);
    std::atomic<bool> go { false };
    std::thread mouse ([&]
    {
        while (! go.load (std::memory_order_acquire)) std::this_thread::yield();
        for (int i = 0; i < 20000; ++i)
        {
            jog.touch (true);
            jog.scratchDelta (0.002, 0.004);
            jog.touch (false);
        }
    });
    std::thread midi ([&]
    {
        while (! go.load (std::memory_order_acquire)) std::this_thread::yield();
        for (int i = 0; i < 20000; ++i)
        {
            jog.touchMidi (true);
            jog.scratchDelta (-0.001, 0.003);
            if ((i & 1) == 0) jog.touchMidi (false);
            (void) jog.isTouched();
        }
        jog.touchMidi (false);
    });
    go.store (true, std::memory_order_release);
    mouse.join(); midi.join();

    jog.touchAuto (true);
    jog.touch (true);
    jog.touchAuto (false);
    const bool mouseSurvivesAutoRelease = jog.isTouched();
    jog.touch (false);
    jog.touchMidi (true);
    jog.touchAuto (true);
    jog.touchMidi (false);
    const bool autoSurvivesMidiRelease = jog.isTouched();
    jog.touchAuto (false);
    check (mouseSurvivesAutoRelease && autoSurvivesMidiRelease && ! jog.isTouched(),
           "Jog input: concurrent mouse/MIDI state is synchronised and one source cannot cancel another source's touch");
}

void testAtomicStateSave()
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_atomic_state_test");
    dir.deleteRecursively(); dir.createDirectory();
    const auto target = dir.getChildFile ("state.xml");
    juce::XmlElement first ("ChoomState"); first.setAttribute ("generation", 1);
    const bool firstSaved = writeXmlAtomically (first, target);
    juce::XmlElement second ("ChoomState"); second.setAttribute ("generation", 2);
    const bool secondSaved = writeXmlAtomically (second, target);
    auto loaded = juce::XmlDocument::parse (target);
    const bool latest = loaded != nullptr && loaded->getIntAttribute ("generation") == 2;

    const auto occupied = dir.getChildFile ("occupied");
    occupied.createDirectory();
    const auto sentinel = occupied.getChildFile ("keep.txt");
    sentinel.replaceWithText ("preserve");
    const bool failedSafely = ! writeXmlAtomically (second, occupied)
                           && occupied.isDirectory() && sentinel.loadFileAsString() == "preserve";
    check (firstSaved && secondSaved && latest, "Application state: atomic XML save replaces a complete prior state");
    check (failedSafely, "Application state: failed replacement preserves the existing destination");
    dir.deleteRecursively();
}

void testMidiSequencerPlaceholder()
{
    MidiSequencer sequencer;
    const bool unavailable = sequencer.start() == MidiSequencer::StartResult::NotImplemented;
    sequencer.stop();
    check (unavailable && ! sequencer.isRunning(),
           "MIDI sequencer: reserved extension point remains explicitly inert until its implementation is tested");
}

void testFxReset()
{
    EffectProcessor fx;
    fx.prepare (SR);
    FxSnapshot s;
    s.type = FxType::Delay; s.on = true; s.sync = false; s.mix = 1.0f; s.p1 = 0.7f; s.p2 = 0.5f;
    float L[512] = {}, R[512] = {};
    L[0] = R[0] = 0.8f;
    fx.process (L, R, 512, s); // seed the delay ring
    for (int i = 0; i < 8; ++i) { std::fill (L, L + 512, 0.0f); std::fill (R, R + 512, 0.0f); fx.process (L, R, 512, s); }

    s.type = FxType::HPF;
    std::fill (L, L + 512, 0.0f); std::fill (R, R + 512, 0.0f);
    fx.process (L, R, 512, s);
    s.type = FxType::Delay;
    bool silent = true;
    for (int block = 0; block < 100; ++block)
    {
        std::fill (L, L + 512, 0.0f); std::fill (R, R + 512, 0.0f);
        fx.process (L, R, 512, s);
        for (int i = 0; i < 512; ++i) if (std::abs (L[i]) > 1.0e-7f || std::abs (R[i]) > 1.0e-7f) silent = false;
    }
    check (silent, "FX reset: switching effect types cannot leak samples from the previous delay ring");

    // A beat-repeat ring must not replay audio captured before a type change.
    s.type = FxType::BeatRepeat; s.on = false; s.div = 0; s.beatSec = 0.5;
    for (int block = 0; block < 8; ++block)
    {
        std::fill (L, L + 512, 0.8f); std::fill (R, R + 512, 0.8f);
        fx.process (L, R, 512, s);
    }
    s.type = FxType::HPF;
    std::fill (L, L + 512, 0.0f); std::fill (R, R + 512, 0.0f);
    fx.process (L, R, 512, s);
    s.type = FxType::BeatRepeat; s.on = true;
    std::fill (L, L + 512, 0.0f); std::fill (R, R + 512, 0.0f);
    fx.process (L, R, 512, s);
    bool repeatSilent = true;
    for (int i = 0; i < 512; ++i) if (std::abs (L[i]) > 1.0e-7f || std::abs (R[i]) > 1.0e-7f) repeatSilent = false;
    check (repeatSilent, "FX reset: beat repeat cannot replay pre-switch capture-buffer contents");
}

void testRecording()
{
    AudioEngine e; e.prepare (SR, 512);
    auto tone = makeTrack ([] (double t, float& l, float& r) { l = r = 0.3f * (float) std::sin (2 * juce::MathConstants<double>::pi * 440 * t); }, 10.0, SR);
    settle (e, 0, tone); e.params["master.gain"].setActual (-3.0f);
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_selftest_rec.wav");
    const bool started = e.startRecording (f, 24);
    e.post (Cmd::Play, 0);
    juce::AudioBuffer<float> out (2, (int) (SR * 2)); e.renderOffline (out);
    juce::Thread::sleep (200);
    e.stopRecording();
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
    bool ok = started && rd != nullptr && std::abs ((double) rd->lengthInSamples - SR * 2) < 1024;
    double err = 0;
    if (ok)
    {
        juce::AudioBuffer<float> back (2, (int) rd->lengthInSamples); rd->read (&back, 0, (int) rd->lengthInSamples, 0, true, true);
        for (int i = 4800; i < 90000; ++i) err = std::max (err, (double) std::abs (back.getSample (0, i) - out.getSample (0, i)));
    }
    check (ok && err < 1e-4, "Recording: master written to a 24-bit WAV matching the audio output", rd ? "length " + juce::String ((double) rd->lengthInSamples / SR, 3) + " s, max diff " + juce::String (err, 7) : "failed to open");
    f.deleteFile();
}

void testRecordingIntegrity()
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_recording_integrity_test");
    dir.deleteRecursively(); dir.createDirectory();
    juce::AudioFormatManager fm; fm.registerBasicFormats();

    // Changing device rate ends the current WAV cleanly and its elapsed time
    // remains based on the sample rate recorded in that file's header.
    {
        AudioEngine e; e.prepare (SR, 512);
        const auto f = dir.getChildFile ("rate-change.wav");
        const bool started = e.startRecording (f, 24);
        juce::AudioBuffer<float> out (2, (int) (SR * 0.25));
        e.renderOffline (out);
        e.prepare (SR * 2.0, 512);
        const bool stopped = ! e.isRecording();
        const bool warned = e.takeRecordingRateChange();
        const double seconds = e.recordedSeconds();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
        const bool headerPreserved = reader != nullptr && std::abs (reader->sampleRate - SR) < 0.5;
        check (started && stopped && warned && headerPreserved && std::abs (seconds - 0.25) < 0.01,
               "Recording: sample-rate change stops the file and duration uses its original rate",
               "stopped=" + juce::String (stopped ? "true" : "false") + " warned=" + juce::String (warned ? "true" : "false")
                   + " fileRate=" + juce::String (reader ? reader->sampleRate : 0.0)
                   + " seconds=" + juce::String (seconds, 4));
    }

    // A deliberately tiny writer queue forces rejected buffers so the dropout
    // counter and accepted-frame duration are exercised deterministically.
    {
        AudioEngine e; e.prepare (SR, 512);
        const auto f = dir.getChildFile ("dropouts.wav");
        const bool started = e.startRecording (f, 24, 64);
        juce::AudioBuffer<float> out (2, 512 * 32);
        e.renderOffline (out);
        const auto dropouts = e.recordingDropoutCount();
        const auto seconds = e.recordedSeconds();
        e.stopRecording();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
        const bool durationMatchesAcceptedFrames = reader != nullptr
            && std::abs ((double) reader->lengthInSamples / SR - seconds) < 0.01;
        check (started && dropouts > 0 && seconds <= (double) out.getNumSamples() / SR
                   && durationMatchesAcceptedFrames,
               "Recording: rejected writer buffers count as dropouts, not recorded duration",
               "dropouts=" + juce::String ((juce::int64) dropouts) + " seconds=" + juce::String (seconds, 4)
                   + " durationMatches=" + juce::String (durationMatchesAcceptedFrames ? "true" : "false"));
    }
    dir.deleteRecursively();
}

void testRealtimeSafety()
{
    AudioEngine e; e.prepare (SR, 512);
    auto t = makeTrack ([] (double tt, float& l, float& r) { l = r = 0.3f * (float) std::sin (2 * juce::MathConstants<double>::pi * 440 * tt); }, 20.0, 44100.0);
    settle (e, 0, t); settle (e, 1, t);
    e.deck (0).setGrid (120, 0); e.deck (1).setGrid (120, 0);
    for (int u = 0; u < 2; ++u) { e.fx[u].on->setActual (1); e.fx[u].aA->setActual (1); e.fx[u].aB->setActual (1); e.fx[u].aM->setActual (1); }
    e.post (Cmd::Play, 0); e.post (Cmd::Play, 1);
    juce::AudioBuffer<float> out (4, 512); out.clear();
    float* p[4] = { out.getWritePointer (0), out.getWritePointer (1), out.getWritePointer (2), out.getWritePointer (3) };
    for (int i = 0; i < 20; ++i) e.processBlock (p, 4, 512);          // warm up
    Param* xfp = &e.params["xf.pos"]; Param* fxt = e.fx[0].type;
    JogController j (e.deck (0)); j.touch (true);
    g_allocCount = 0; g_trackAllocs = true;
    for (int i = 0; i < 400; ++i)
    {
        j.scratchDelta (0.05 * std::sin (i * 0.1), 0.005);
        xfp->setActual ((float) (0.5 + 0.5 * std::sin (i * 0.05)));
        if (i % 40 == 0) { e.post (Cmd::AutoLoop, 0, 4); e.post (Cmd::HotCueDown, 1, 3); fxt->setActual ((float) (1 + (i / 40) % 10)); }
        e.processBlock (p, 4, 512);
    }
    g_trackAllocs = false;
    check (g_allocCount.load() == 0, "Real-time safety: zero heap allocations in 400 audio blocks under scratch/FX/loop/crossfader activity", "allocations=" + juce::String ((int) g_allocCount.load()));
}

void testFontFactory()
{
    const auto plain = choom::mkFont (choom::FO (17.5f));
    const auto named = choom::mkFont (choom::FO (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::bold));
    check (std::abs (plain.getHeight() - 17.5f) < 0.1f && plain.getStyleFlags() == juce::Font::plain,
           "Font factory: unnamed font preserves height and plain style");
    check (std::abs (named.getHeight() - 13.0f) < 0.1f && (named.getStyleFlags() & juce::Font::bold) != 0
           && named.getTypefacePtr() != nullptr,
           "Font factory: named font preserves family, height and bold style");
    bool repeated = true;
    for (int i = 0; i < 1000; ++i)
    {
        const auto f = choom::mkFont (choom::FO (i % 2 == 0 ? 11.0f : 12.0f, juce::Font::italic));
        if (std::abs (f.getHeight() - (i % 2 == 0 ? 11.0f : 12.0f)) > 0.1f
            || (f.getStyleFlags() & juce::Font::italic) == 0) { repeated = false; break; }
    }
    check (repeated, "Font factory: 1000 repeated constructions complete with italic style");
}

void testLimiter()
{
    PeakLimiter lim; lim.prepare (SR, -1.0f, 120.0f);
    const int N = (int) SR * 2; std::vector<float> L ((size_t) N), R ((size_t) N);
    for (int i = 0; i < N; ++i) { const float a = (i < N / 2) ? 0.5f : 1.8f; L[(size_t) i] = R[(size_t) i] = a * (float) std::sin (2 * juce::MathConstants<double>::pi * 440 * i / SR); }
    for (int i = 0; i < N; i += 512) lim.process (L.data() + i, R.data() + i, std::min (512, N - i));
    float pkLow = 0, pkHigh = 0;
    for (int i = (int) (0.2 * SR); i < N / 2 - 200; ++i) pkLow = std::max (pkLow, std::abs (L[(size_t) i]));
    for (int i = N / 2; i < N; ++i) pkHigh = std::max (pkHigh, std::abs (L[(size_t) i]));
    check (std::abs (pkLow - 0.5f) < 0.002f, "Limiter: transparent below the ceiling (unity gain)", "peak " + juce::String (pkLow, 4) + " for 0.5 in");
    check (pkHigh <= dbToGain (-1.0f) + 1e-4f && pkHigh > 0.8f, "Limiter: +5 dB over-range input is held at the -1 dBFS ceiling with no overshoot", "peak " + juce::String (pkHigh, 4) + ", ceiling " + juce::String (dbToGain (-1.0f), 4));
}

std::shared_ptr<TrackData> clickTrack (double bpm, double offset, double seconds, double sr = 44100.0);

void pumpUi (AudioEngine& e, int ms)
{
    juce::AudioBuffer<float> b (2, 512);
    for (int t = 0; t < ms; t += 20) { juce::MessageManager::getInstance()->runDispatchLoopUntil (10); e.renderOffline (b); }
}

void testSurroundOutput()
{
    float frame[8] {};
    float lfe = 0.0f;
    encodeStereoSpeakerFill (0.4f, -0.2f, MasterOutputLayout::Surround71, lfe, 1.0f, frame);
    const bool mappingOk = std::abs (frame[0] - 0.4f) < 1.0e-6f
        && std::abs (frame[1] + 0.2f) < 1.0e-6f
        && std::abs (frame[2] - 0.1f * 0.70710678f) < 1.0e-6f
        && std::abs (frame[3] - 0.05f) < 1.0e-6f
        && std::abs (frame[4] - 0.14f) < 1.0e-6f
        && std::abs (frame[5] + 0.07f) < 1.0e-6f
        && std::abs (frame[6] - 0.14f) < 1.0e-6f
        && std::abs (frame[7] + 0.07f) < 1.0e-6f;
    check (mappingOk, "Surround routing: 7.1 speaker-fill maps front, centre, LFE, back and side channels");

    lfe = 0.0f;
    encodeStereoSpeakerFill (0.4f, -0.2f, MasterOutputLayout::Surround51, lfe, 1.0f, frame);
    check (std::abs (frame[0] - 0.4f) < 1.0e-6f && std::abs (frame[1] + 0.2f) < 1.0e-6f
           && std::abs (frame[6] - 0.14f) < 1.0e-6f && std::abs (frame[7] + 0.07f) < 1.0e-6f,
           "Surround routing: 5.1 fills six channels and leaves the 7.1 side pair unchanged");

    AudioEngine engine;
    engine.prepare (SR, 512);
    engine.masterOutputLayout.store (MasterOutputLayout::Surround71, std::memory_order_release);
    auto track = makeTrack ([] (double time, float& left, float& right)
    {
        left = 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * time);
        right = 0.18f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 330.0 * time);
    }, 8.0, SR);
    engine.deck (0).loadTrack (track);
    float samples[8][512] {};
    float* outputs[8] = { samples[0], samples[1], samples[2], samples[3],
                          samples[4], samples[5], samples[6], samples[7] };
    engine.processBlock (outputs, 8, 512);
    engine.deck (0).post (Cmd::Play);
    bool heard[8] {};
    for (int block = 0; block < 180; ++block)
    {
        for (auto& channel : samples) std::fill (std::begin (channel), std::end (channel), 0.0f);
        engine.processBlock (outputs, 8, 512);
        for (int ch = 0; ch < 8; ++ch)
            for (float sample : samples[ch])
                if (std::abs (sample) > 1.0e-6f) { heard[ch] = true; break; }
    }
    bool allChannels = true;
    for (bool channelHeard : heard) allChannels = allChannels && channelHeard;
    check (allChannels, "Surround routing: engine sends programme audio to all eight 7.1 outputs");

    float* sparseOutputs[8] = { samples[0], samples[1], samples[2], samples[3],
                                nullptr, samples[5], samples[6], samples[7] };
    for (auto& channel : samples) std::fill (std::begin (channel), std::end (channel), 0.0f);
    engine.processBlock (sparseOutputs, 8, 512);
    const bool safeFallback = std::any_of (std::begin (samples[0]), std::end (samples[0]),
                                           [] (float value) { return std::abs (value) > 1.0e-6f; })
        && std::any_of (std::begin (samples[1]), std::end (samples[1]),
                        [] (float value) { return std::abs (value) > 1.0e-6f; });
    check (safeFallback, "Surround routing: a missing device channel safely falls back to the stereo master pair");
}

void testMonoOutput()
{
    AudioEngine engine;
    engine.prepare (SR, 512);
    engine.masterOutputLayout.store (MasterOutputLayout::Surround71, std::memory_order_release);
    auto track = clickTrack (120.0, 0.04, 8.0);
    engine.deck (0).loadTrack (track);
    float mono[512] {};
    float* outputs[1] = { mono };
    engine.processBlock (outputs, 1, 512);
    engine.deck (0).post (Cmd::Play);
    bool audible = false;
    for (int block = 0; block < 160; ++block)
    {
        std::fill (std::begin (mono), std::end (mono), 0.0f);
        engine.processBlock (outputs, 1, 512);
        for (float sample : mono) if (std::abs (sample) > 1.0e-5f) { audible = true; break; }
    }
    check (audible, "Audio output: mono-only device receives a downmixed master programme");
}

void testSurface()
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_surface_test"); dir.deleteRecursively(); dir.createDirectory();
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    // a 40 s 124 BPM track on disk
    { auto t = clickTrack (124.0, 0.3, 40.0); juce::WavAudioFormat wav; auto f = dir.getChildFile ("t124.wav");
      std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream()); std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), 44100.0, 2, 16, {}, 0)); os.release(); w->writeFromAudioSampleBuffer (t->audio, 0, (int) t->numFrames); }
    AudioEngine eng; eng.prepare (SR, 512);
    DecodeOptions forcePaged; forcePaged.forcePagedForTesting = true;
    juce::String pagedError;
    auto pagedTrack = TrackData::decode (dir.getChildFile ("t124.wav"), fm, pagedError, {}, nullptr, forcePaged);
    Analysis pagedAnalysis;
    const bool pagedAnalysisOk = pagedTrack != nullptr && pagedTrack->audio.getNumSamples() == 0
        && BpmAnalyzer::analyseTrack (*pagedTrack, fm, pagedAnalysis)
        && pagedAnalysis.valid && std::abs (pagedAnalysis.bpm - 124.0) < 0.06;
    check (pagedAnalysisOk, "Paged Library analysis: forced-paged 124 BPM WAV is analysed from its backing reader",
           pagedAnalysisOk ? juce::String (pagedAnalysis.bpm, 2) + " BPM" : pagedError);
    pagedTrack.reset();

    juce::ThreadPool pool (1);
    auto lib = std::make_unique<Library> (dir);
    DeckController d0 (0, eng, *lib, fm, pool), d1 (1, eng, *lib, fm, pool);
    ActionRegistry reg; SurfaceHooks hooks; MidiMapper midi (reg); hooks.jogTicksPerRev = &midi.jogTicksPerRev;
    ControlSurface surface (reg, eng, &d0, &d1, hooks); ShortcutMap keys (reg);

    // ---- library + analysis pipeline through the real loader
    d0.loadFile (dir.getChildFile ("t124.wav"));
    for (int i = 0; i < 300 && ! eng.deck (0).status.loaded.load(); ++i) { pumpUi (eng, 100); }
    const bool loaded = eng.deck (0).status.loaded.load();
    check (loaded && std::abs (eng.deck (0).gridBpm.load() - 124.0) < 0.06, "App pipeline: file -> decode -> BPM/grid analysis -> deck loaded", "grid " + juce::String (eng.deck (0).gridBpm.load(), 2) + " BPM");

    eng.deck (0).setGrid (124.0, 0.3);
    eng.deck (1).status.effBpm.store (128.0);
    const auto* tempoOnly = reg.find ("deck1.sync.tempo");
    const auto* fullSync = reg.find ("deck1.sync");
    const bool tempoMatchValid = d0.syncTempoOnly();
    check (tempoOnly != nullptr && fullSync != nullptr && (bool) fullSync->fn && tempoMatchValid,
           "Control surface: tempo-only sync action and full sync action are available; tempo match is valid",
           "tempo action=" + juce::String (tempoOnly != nullptr ? "found" : "missing")
               + ", full action=" + juce::String (fullSync != nullptr && (bool) fullSync->fn ? "found" : "missing")
               + ", tempo match valid=" + juce::String (tempoMatchValid ? "yes" : "no")
               + ", grid=" + juce::String (eng.deck (0).gridBpm.load(), 2)
               + ", other BPM=" + juce::String (eng.deck (1).effectiveBpm(), 2));
    eng.params["deck1.pitch"].setActual (0.0f);
    eng.params["deck1.range"].setActual (0.0f);
    auto* info = lib->find (dir.getChildFile ("t124.wav").getFullPathName());
    check (info != nullptr && info->analysed && info->cacheValid() && std::abs (info->bpm - 124.0) < 0.06, "Library: analysis cached against file size + mtime (no re-analysis needed)");

    // ---- MIDI: note -> play
    { MidiBinding b; b.type = 0; b.channel = 0; b.number = 36; b.action = "deck1.play"; b.mode = MidiMode::Button; MidiBinding c; c.type = 1; c.channel = 0; c.number = 7; c.action = "param:master.gain"; c.mode = MidiMode::Absolute;
      MidiBinding j; j.type = 1; j.channel = 0; j.number = 16; j.action = "deck1.jog.wheel"; j.mode = MidiMode::RelativeTwosComp; MidiBinding jt; jt.type = 0; jt.channel = 0; jt.number = 40; jt.action = "deck1.jog.touch"; jt.mode = MidiMode::Button;
      MidiBinding h; h.type = 0; h.channel = 0; h.number = 50; h.action = "deck1.hotcue1"; h.mode = MidiMode::Button;
      midi.setBindings ({ b, c, j, jt, h }); }
    midi.dispatch (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 127)); midi.dispatch (juce::MidiMessage::noteOff (1, 36)); pumpUi (eng, 600);
    check (eng.deck (0).status.playing.load() && eng.deck (0).status.pos.load() > 0.05 * 44100, "MIDI: note-on bound to 'Deck 1 Play' starts the deck (note-off ignored)");
    midi.dispatch (juce::MidiMessage::controllerEvent (1, 7, 127)); 
    check (std::abs (eng.params["master.gain"].get() - 6.0f) < 0.01f, "MIDI: CC bound to master level sets the parameter (127 -> +6 dB)");
    midi.dispatch (juce::MidiMessage::controllerEvent (1, 7, 0));
    check (eng.params["master.gain"].get() < -59.0f, "MIDI: CC value 0 -> minimum");

    // ---- MIDI jog: touch + relative ticks must scratch the audio
    midi.jogTicksPerRev = 1200.0f;
    midi.dispatch (juce::MidiMessage::noteOn (1, 40, (juce::uint8) 127)); pumpUi (eng, 200);
    const double p0 = eng.deck (0).status.pos.load() / 44100.0;
    check (eng.deck (0).status.touched.load() && std::abs (eng.deck (0).status.speed.load()) < 0.05, "MIDI jog touch: platter held, audio stops");
    juce::AudioBuffer<float> blk (2, 480);
    for (int i = 0; i < 100; ++i) { midi.dispatch (juce::MidiMessage::controllerEvent (1, 16, 10)); eng.renderOffline (blk); }   // 100 x 10 ticks = 1000 ticks of 1200 = 0.833 turn
    pumpUi (eng, 300);
    const double moved = eng.deck (0).status.pos.load() / 44100.0 - p0;
    check (std::abs (moved - 1.5) < 0.06, "MIDI jog: 1000 relative ticks (of 1200/rev) scratch the audio 1.5 s forward", "moved " + juce::String (moved, 3) + " s");
    for (int i = 0; i < 40; ++i) { midi.dispatch (juce::MidiMessage::controllerEvent (1, 16, 126)); eng.renderOffline (blk); }   // -2 ticks x 40
    pumpUi (eng, 300);
    const double back = eng.deck (0).status.pos.load() / 44100.0 - p0 - moved;
    check (std::abs (back + 0.12) < 0.04, "MIDI jog: negative ticks (two's complement) play backwards", "moved " + juce::String (back, 3) + " s (expected -0.120)");
    midi.dispatch (juce::MidiMessage::noteOff (1, 40)); pumpUi (eng, 800);
    check (! eng.deck (0).status.touched.load() && std::abs (eng.deck (0).status.speed.load() - 1.0) < 0.03, "MIDI jog release: playback resumes");

    // ---- hot cue via MIDI pad, persisted to the library
    pumpUi (eng, 200);
    midi.dispatch (juce::MidiMessage::noteOn (1, 50, (juce::uint8) 100)); midi.dispatch (juce::MidiMessage::noteOff (1, 50)); pumpUi (eng, 100);
    const double hot = eng.deck (0).status.hot[0].load();
    d0.tick();
    check (hot > 0 && info->hot[0] > 0 && std::abs (info->hot[0] - hot) < 1.0, "MIDI pad sets hot cue 1; DeckController copies it into the library record", "hot cue at " + juce::String (hot / 44100.0, 3) + " s");
    d0.setHotCueLabel (0, "DROP"); lib->save();
    { Library again (dir); again.load(); auto* t = again.find (info->path);
      check (t != nullptr && std::abs (t->hot[0] - hot) < 1.0 && t->hotLabel[0] == "DROP" && t->bpm > 123.9 && t->analysed, "Library reload: hot cue position, label, BPM and analysis restored from disk"); }

    // ---- MIDI learn
    bool learnedCb = false; midi.startLearn ("deck2.play", [&] { learnedCb = true; });
    midi.dispatch (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127)); pumpUi (eng, 50);
    bool found = false; for (auto& b : midi.getBindings()) if (b.action == "deck2.play" && b.number == 60) found = true;
    check (found && learnedCb, "MIDI learn: next message is bound to the selected action");
    auto prof = dir.getChildFile ("profile.json"); const size_t nb = midi.getBindings().size();
    midi.saveProfile (prof); midi.setBindings ({}); const bool loadedProfile = midi.loadProfile (prof);
    check (loadedProfile && midi.getBindings().size() == nb, "MIDI profile: save + load round-trips all bindings", juce::String ((int) nb) + " bindings");

    // ---- keyboard shortcuts
    const bool wasPlaying = eng.deck (0).status.playing.load();
    const bool consumed = keys.keyPressed (juce::KeyPress ('q')); pumpUi (eng, 100);
    check (consumed && eng.deck (0).status.playing.load() != wasPlaying, "Keyboard: 'Q' toggles Deck 1 play/pause");
    const auto sc = dir.getChildFile ("keys.json"); keys.set ("deck1.sync", juce::KeyPress ('9')); keys.save (sc);
    ShortcutMap k2 (reg); k2.load (sc);
    check (k2.describe ("deck1.sync") == "9" && ! k2.describe ("deck1.play").isEmpty(), "Keyboard: rebinding persists to JSON and reloads");
    dir.deleteRecursively();
}

void testGainDebug()
{
    auto tone = makeTrack ([] (double t, float& l, float& r) { l = r = 0.15f * (float) (std::sin (2 * juce::MathConstants<double>::pi * 100 * t) + std::sin (2 * juce::MathConstants<double>::pi * 1000 * t) + std::sin (2 * juce::MathConstants<double>::pi * 8000 * t)); }, 20.0);
    { Rig r (tone); r.d.post (Cmd::Play); r.run (1.0); juce::AudioBuffer<float> b (2, (int) SR); float* p[2] = { b.getWritePointer (0), b.getWritePointer (1) };
      for (int i = 0; i < (int) SR; i += 128) { float* q[2] = { p[0] + i, p[1] + i }; r.d.drainCommands (); r.d.render (q[0], q[1], std::min (128, (int) SR - i)); }
      logf ("   [dbg] deck alone: rms=%.4f (expect 0.1837)  1k tone %.2f dB (expect %.2f)\n", b.getRMSLevel (0, 0, (int) SR), goertzelDb (p[0], (int) SR, 1000, SR), 20 * std::log10 (0.15)); }
    for (double f : { 100.0, 250.0, 1000.0, 2500.0, 8000.0 })
    {
        Eq3 eq; eq.prepare (SR); eq.setGains (1, 1, 1);
        juce::AudioBuffer<float> b (2, (int) SR * 2); for (int i = 0; i < b.getNumSamples(); ++i) { const float v = 0.2f * (float) std::sin (2 * juce::MathConstants<double>::pi * f * i / SR); b.setSample (0, i, v); b.setSample (1, i, v); }
        for (int i = 0; i < b.getNumSamples(); i += 256) eq.process (b.getWritePointer (0) + i, b.getWritePointer (1) + i, 256);
        logf ("   [dbg] Eq3 alone flat at %.0f Hz: %.2f dB\n", f, goertzelDb (b.getReadPointer (0) + (int) SR, (int) SR, f, SR) - 20 * std::log10 (0.2));
    }
    for (int stage = 0; stage < 2; ++stage)
    {
        AudioEngine e; e.prepare (SR, 512); settle (e, 0, tone); e.params["master.gain"].setActual (0.0f);
        if (stage == 1) e.limiterEnabled = false;
        e.post (Cmd::Play, 0);
        juce::AudioBuffer<float> out (2, (int) (SR * 3)); e.renderOffline (out);
        logf ("   [dbg] engine, stage %d: 1k tone %.2f dB (expect %.2f)\n", stage, goertzelDb (out.getReadPointer (0) + (int) SR, (int) SR, 1000, SR), 20 * std::log10 (0.15));
    }
}

// ============================================================================================ ANALYSIS
std::shared_ptr<TrackData> clickTrack (double bpm, double offset, double seconds, double sr)
{
    const double P = 60.0 / bpm; juce::Random rng (7); float nPrev = 0;
    auto hpNoise = [&] { const float n = rng.nextFloat() * 2 - 1; const float o = n - nPrev; nPrev = n; return o * 0.5f; };   // high-passed noise: realistic hats / snare, no sub-bass content
    return makeTrack ([&] (double t, float& l, float& r)
    {
        double v = 0.0;
        if (t >= offset)
        {
            const double u = t - offset; const long bi = (long) std::floor (u / P); const double ph = u - bi * P;
            const double acc = (bi % 4 == 0) ? 1.0 : 0.75;
            v += acc * std::exp (-ph * 22.0) * std::sin (2 * juce::MathConstants<double>::pi * (45.0 * ph + 55.0 * (1 - std::exp (-ph * 40.0)) / 40.0 + 0.0) * 1.0 + 0.0) * 0.8;
            v += acc * std::exp (-ph * 22.0) * std::sin (2 * juce::MathConstants<double>::pi * (50.0 * ph + 90.0 * (1 - std::exp (-ph * 60.0)) / 60.0)) * 0.7;
            const double ho = std::fmod (u + P * 0.5, P);                           // off-beat hat
            if (ho < 0.03) v += hpNoise() * 0.5 * std::exp (-ho * 120.0);
            if (bi % 2 == 1 && ph < 0.12) v += hpNoise() * 0.6 * std::exp (-ph * 40.0);   // snare noise on 2 and 4
        }
        v += 0.04 * std::sin (2 * juce::MathConstants<double>::pi * 220.0 * t);
        l = r = (float) (v * 0.8);
    }, seconds, sr);
}

void testBpm()
{
    struct Case { double bpm, off; };
    for (auto c : { Case { 120, 0.0 }, Case { 128, 0.37 }, Case { 140, 1.1 }, Case { 174, 0.05 }, Case { 90, 0.5 }, Case { 125.5, 0.21 }, Case { 100, 0.33 }, Case { 170, 0.12 } })
    {
        auto t = clickTrack (c.bpm, c.off, 60.0);
        auto res = BpmAnalyzer::analyse (t->audio.getReadPointer (0), t->audio.getReadPointer (1), t->numFrames, t->sampleRate);
        const double P = 60.0 / c.bpm;
        double d = std::fmod (res.gridOffsetSec - c.off, 4 * P); if (d > 2 * P) d -= 4 * P; if (d < -2 * P) d += 4 * P;
        const bool bpmOk = res.valid && std::abs (res.bpm - c.bpm) < 0.06;
        const bool gridOk = std::abs (d) < 0.012;
        check (bpmOk && gridOk, "BPM analysis: " + juce::String (c.bpm, 1) + " BPM, first downbeat at " + juce::String (c.off, 2) + " s",
               "detected " + juce::String (res.bpm, 2) + " BPM, downbeat error " + juce::String (d * 1000, 1) + " ms (beat-grid error mod bar)");
    }
}

void testKey()
{
    auto chord = [] (double t, std::initializer_list<int> midis, float& l, float& r)
    {
        double v = 0; for (int m : midis) { const double f = 440.0 * std::pow (2.0, (m - 69) / 12.0); for (int h = 1; h <= 4; ++h) v += std::sin (2 * juce::MathConstants<double>::pi * f * h * t) / (h * 1.5); }
        l = r = (float) (v * 0.08);
    };
    auto cmaj = makeTrack ([&] (double t, float& l, float& r) { const int bar = (int) (t / 2.0) % 4; if (bar == 0 || bar == 3) chord (t, { 48, 52, 55, 60 }, l, r); else if (bar == 1) chord (t, { 53, 57, 60 }, l, r); else chord (t, { 55, 59, 62 }, l, r); }, 40.0);
    auto amin = makeTrack ([&] (double t, float& l, float& r) { const int bar = (int) (t / 2.0) % 4; if (bar == 0 || bar == 3) chord (t, { 45, 48, 52, 57 }, l, r); else if (bar == 1) chord (t, { 50, 53, 57 }, l, r); else chord (t, { 52, 56, 59 }, l, r); }, 40.0);
    const int k1 = KeyAnalyzer::analyse (cmaj->audio.getReadPointer (0), cmaj->audio.getReadPointer (1), cmaj->numFrames, 44100.0);
    const int k2 = KeyAnalyzer::analyse (amin->audio.getReadPointer (0), amin->audio.getReadPointer (1), amin->numFrames, 44100.0);
    check (k1 == 0, "Key analysis: C-F-G-C progression -> C major (8B)", "detected " + KeyAnalyzer::name (k1) + " (" + KeyAnalyzer::camelot (k1) + ")");
    check (k2 == 21, "Key analysis: Am-Dm-E-Am progression -> A minor (8A)", "detected " + KeyAnalyzer::name (k2) + " (" + KeyAnalyzer::camelot (k2) + ")");
}

void testDecode()
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    auto src = makeTrack ([] (double t, float& l, float& r) { l = 0.4f * (float) std::sin (2 * juce::MathConstants<double>::pi * 440 * t); r = 0.4f * (float) std::sin (2 * juce::MathConstants<double>::pi * 660 * t); }, 3.0);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_fmt"); dir.createDirectory();
    struct Fmt { const char* ext; std::unique_ptr<juce::AudioFormat> f; int bits; };
    std::vector<Fmt> fmts; fmts.push_back ({ "wav", std::make_unique<juce::WavAudioFormat>(), 16 }); fmts.push_back ({ "aiff", std::make_unique<juce::AiffAudioFormat>(), 16 });
    fmts.push_back ({ "flac", std::make_unique<juce::FlacAudioFormat>(), 16 }); fmts.push_back ({ "ogg", std::make_unique<juce::OggVorbisAudioFormat>(), 0 });
    for (auto& f : fmts)
    {
        auto file = dir.getChildFile (juce::String ("t.") + f.ext);
        {
            std::unique_ptr<juce::FileOutputStream> os (file.createOutputStream());
            const int bits = f.bits ? f.bits : 16;
            std::unique_ptr<juce::AudioFormatWriter> w (os ? f.f->createWriterFor (os.get(), 44100.0, 2, bits, {}, f.bits ? 0 : 8) : nullptr);
            if (w) { os.release(); w->writeFromAudioSampleBuffer (src->audio, 0, (int) src->numFrames); }
        }
        juce::String err; auto t = TrackData::decode (file, fm, err);
        double e2 = 1e9; bool lenOk = false;
        if (t) { lenOk = std::abs (t->numFrames - src->numFrames) < 4096; double s = 0; int n = 0; for (int i = 8000; i < 100000; ++i) { s += std::abs (t->audio.getSample (0, i) - src->audio.getSample (0, i)) + std::abs (t->audio.getSample (1, i) - src->audio.getSample (1, i)); ++n; } e2 = s / n; }
        check (t != nullptr && lenOk && e2 < (f.bits ? 0.002 : 0.03), juce::String ("Decode ") + f.ext, t ? "frames " + juce::String (t->numFrames) + ", mean abs error " + juce::String (e2, 5) : err);
    }
    // MP3 via the lame encoder, if installed
    {
        auto wavF = dir.getChildFile ("t.wav"), mp3 = dir.getChildFile ("t.mp3");
        juce::ChildProcess p;
        bool mp3Created = p.start (juce::StringArray { "lame", "--silent", "-b", "256", wavF.getFullPathName(), mp3.getFullPathName() })
                       && p.waitForProcessToFinish (20000) && p.getExitCode() == 0 && mp3.existsAsFile();
        if (! mp3Created)
        {
            juce::ChildProcess ffmpegEncoder;
            mp3Created = ffmpegEncoder.start (juce::StringArray { "ffmpeg", "-hide_banner", "-loglevel", "error", "-nostdin", "-y",
                                                                  "-i", wavF.getFullPathName(), "-vn", "-c:a", "libmp3lame", "-b:a", "256k",
                                                                  mp3.getFullPathName() })
                      && ffmpegEncoder.waitForProcessToFinish (20000) && ffmpegEncoder.getExitCode() == 0 && mp3.existsAsFile();
        }
        if (mp3Created)
        {
            juce::String err; auto t = TrackData::decode (mp3, fm, err);
            double e2 = 1e9; if (t) { double s = 0; int n = 0; for (int i = 20000; i < 100000; ++i) { s += std::abs (t->audio.getSample (0, i) - src->audio.getSample (0, i)); ++n; } e2 = s / n; }
            check (t != nullptr && e2 < 0.08, "Decode mp3 (built-in decoder, lame-encoded)", t ? "frames " + juce::String (t->numFrames) + ", mean abs error " + juce::String (e2, 4) : err);

            // Exercise the production FFmpeg fallback and verify that its WAV stays reopenable
            // for paged waveform indexing and is deleted only after the TrackData/source is released.
            auto appDir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
           #if JUCE_WINDOWS
            auto bundledFfmpeg = appDir.getChildFile ("ffmpeg.exe");
           #else
            auto bundledFfmpeg = appDir.getChildFile ("ffmpeg");
           #endif
            juce::ChildProcess ffmpegProbe;
            const bool ffmpegAvailable = bundledFfmpeg.existsAsFile()
                || (ffmpegProbe.start (juce::StringArray { "ffmpeg", "-hide_banner", "-version" }) && ffmpegProbe.waitForProcessToFinish (10000) && ffmpegProbe.getExitCode() == 0);
            if (ffmpegAvailable)
            {
                DecodeOptions fallbackOptions; fallbackOptions.forcePagedForTesting = true; fallbackOptions.forceMp3FallbackForTesting = true;
                DecodeReport fallbackReport; juce::String fallbackError;
                auto fallbackTrack = TrackData::decode (mp3, fm, fallbackError, {}, &fallbackReport, fallbackOptions);
                const juce::File retainedWav = fallbackTrack != nullptr ? fallbackTrack->decodedAudioFile() : juce::File();
                std::unique_ptr<juce::AudioFormatReader> fallbackReader (retainedWav.existsAsFile() ? fm.createReaderFor (retainedWav) : nullptr);
                const bool fallbackWaveformBuilt = fallbackTrack != nullptr && fallbackTrack->source != nullptr
                    && fallbackReport.backend == "FFmpeg" && fallbackTrack->temporaryBackingFile != nullptr && fallbackReader != nullptr
                    && fallbackTrack->buildPeaksFromReader (*fallbackReader)
                    && ! fallbackTrack->peaks.empty() && ! fallbackTrack->peakPyramid.empty();
                check (fallbackWaveformBuilt, "MP3 FFmpeg fallback: retained WAV reopens and builds paged waveform index",
                       fallbackWaveformBuilt ? "frames " + juce::String (fallbackTrack->numFrames) : fallbackError);
                fallbackReader.reset(); fallbackTrack.reset();
                check (! retainedWav.existsAsFile(), "MP3 FFmpeg fallback: temporary WAV is removed after TrackData/source consumers release it");

                // Production-scale regression: the reported failure occurs on a 50-minute mix.
                // Generate a low-complexity 44.1 kHz stereo MP3 so the test exercises the same
                // compressed-file duration without checking in a huge media fixture.
                auto longMp3 = dir.getChildFile ("long_50min.mp3");
                juce::ChildProcess longEncoder;
                const bool longCreated = longEncoder.start (juce::StringArray {
                    "ffmpeg", "-hide_banner", "-loglevel", "error", "-nostdin", "-y",
                    "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=44100",
                    "-t", "3000", "-ac", "2", "-c:a", "libmp3lame", "-b:a", "192k",
                    "-write_xing", "1", longMp3.getFullPathName()
                }) && longEncoder.waitForProcessToFinish (300000)
                   && longEncoder.getExitCode() == 0 && longMp3.existsAsFile();
                if (longCreated)
                {
                    // Deliberately corrupt only the Xing/Info frame-count hint, leaving the
                    // MPEG audio frames untouched. Some readers trust this duration and report
                    // a file longer than its real decodable content.
                    bool xingCountPatched = false;
                    {
                        juce::MemoryBlock encoded;
                        if (longMp3.loadFileAsData (encoded))
                        {
                            auto* bytes = static_cast<uint8_t*> (encoded.getData());
                            for (size_t i = 0; i + 12 < encoded.getSize(); ++i)
                            {
                                if (std::memcmp (bytes + i, "Xing", 4) != 0 && std::memcmp (bytes + i, "Info", 4) != 0) continue;
                                const uint32_t flags = ((uint32_t) bytes[i + 4] << 24) | ((uint32_t) bytes[i + 5] << 16)
                                                     | ((uint32_t) bytes[i + 6] << 8) | bytes[i + 7];
                                if ((flags & 1u) == 0) continue;
                                const uint32_t frames = ((uint32_t) bytes[i + 8] << 24) | ((uint32_t) bytes[i + 9] << 16)
                                                      | ((uint32_t) bytes[i + 10] << 8) | bytes[i + 11];
                                const uint32_t overstated = frames * 2u;
                                bytes[i + 8] = (uint8_t) (overstated >> 24); bytes[i + 9] = (uint8_t) (overstated >> 16);
                                bytes[i + 10] = (uint8_t) (overstated >> 8); bytes[i + 11] = (uint8_t) overstated;
                                xingCountPatched = longMp3.replaceWithData (encoded.getData(), encoded.getSize());
                                break;
                            }
                        }
                    }
                    check (xingCountPatched, "50-minute MP3 fixture: deliberately overstate Xing frame count");
                    DecodeOptions longOptions; longOptions.forcePagedForTesting = true;
                    DecodeReport longReport; juce::String longError;
                    auto longTrack = TrackData::decode (longMp3, fm, longError, {}, &longReport, longOptions);
                    std::unique_ptr<juce::AudioFormatReader> longReader (
                        longTrack != nullptr ? fm.createReaderFor (longTrack->decodedAudioFile()) : nullptr);
                    juce::int64 failedFrame = -1;
                    const bool recoveredDuration = ! xingCountPatched
                        || (longTrack != nullptr && longReport.backend == "FFmpeg" && longTrack->temporaryBackingFile != nullptr);
                    const bool longWaveformBuilt = longTrack != nullptr && longTrack->source != nullptr
                        && longReader != nullptr && longTrack->numFrames >= (juce::int64) (2990.0 * 44100.0)
                        && recoveredDuration && longTrack->buildPeaksFromReader (*longReader, {}, &failedFrame)
                        && ! longTrack->peaks.empty() && ! longTrack->peakPyramid.empty();
                    check (longWaveformBuilt, "50-minute MP3: paged playback decode and complete independent waveform scan",
                           longWaveformBuilt ? "frames=" + juce::String (longTrack->numFrames)
                                             : "frames=" + juce::String (longTrack != nullptr ? longTrack->numFrames : 0)
                                               + " failedAt=" + juce::String (failedFrame) + " recoveredDuration=" + juce::String (recoveredDuration ? "yes" : "no")
                                               + " decode=" + longReport.toString() + " error=" + longError);
                    longReader.reset(); longTrack.reset();
                }
                else logf ("[SKIP] 50-minute MP3 waveform regression: FFmpeg fixture encoding failed\\n");

            }
            else logf ("[SKIP] MP3 FFmpeg fallback lifecycle: FFmpeg executable unavailable\n");
            // Silent fake child reproduces the blocking-pipe case on both platforms,
            // without a real decoder or waiting for the production ten-minute deadline.
            DecodeOptions fakeOptions;
            fakeOptions.forceMp3FallbackForTesting = true;
            // Leave enough time for PowerShell startup on Windows; cancellation is tested
            // after the fake child's version probe, during its deliberately silent decode.
            fakeOptions.ffmpegTimeoutMsForTesting = 5000;
           #if JUCE_WINDOWS
            auto fakeFfmpeg = dir.getChildFile ("fake-ffmpeg.ps1");
            fakeFfmpeg.replaceWithText ("if ($args -contains '-version') { Write-Output 'ffmpeg version fake'; exit 0 }\nStart-Sleep -Seconds 8\nexit 0\n");
            fakeOptions.ffmpegExecutableForTesting = "powershell.exe";
            for (const auto* a : { "-NoProfile", "-ExecutionPolicy", "Bypass", "-File" }) fakeOptions.ffmpegArgumentsPrefixForTesting.add (a);
            fakeOptions.ffmpegArgumentsPrefixForTesting.add (fakeFfmpeg.getFullPathName());
           #else
            auto fakeFfmpeg = dir.getChildFile ("fake-ffmpeg.sh");
            fakeFfmpeg.replaceWithText ("#!/bin/sh\nif [ \"$2\" = \"-version\" ]; then echo 'ffmpeg version fake'; exit 0; fi\nexec sleep 8\n");
            fakeFfmpeg.setExecutePermission (true);
            fakeOptions.ffmpegExecutableForTesting = fakeFfmpeg.getFullPathName();
           #endif
            DecodeReport cancelReport;
            juce::String fakeError;
            const auto cancelStart = std::chrono::steady_clock::now();
            auto cancelledFallback = TrackData::decode (mp3, fm, fakeError,
                [cancelStart] { return std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now() - cancelStart).count() >= 2500; },
                &cancelReport, fakeOptions);
            const auto cancelMs = std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now() - cancelStart).count();
            check (cancelledFallback == nullptr && cancelReport.outcome == DecodeOutcome::Cancelled && cancelMs < 6000,
                   "FFmpeg fallback: silent child cancellation is serviced independently of blocked pipe reads",
                   "elapsed=" + juce::String ((juce::int64) cancelMs) + " ms; " + fakeError);
            // Keep the independent timeout case short; this must expire before the fake child exits.
            fakeOptions.ffmpegTimeoutMsForTesting = 750;
            DecodeReport timeoutReport;
            const auto timeoutStart = std::chrono::steady_clock::now();
            auto timedOutFallback = TrackData::decode (mp3, fm, fakeError, {}, &timeoutReport, fakeOptions);
            const auto timeoutMs = std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now() - timeoutStart).count();
            check (timedOutFallback == nullptr && timeoutReport.outcome == DecodeOutcome::Failed
                   && timeoutReport.message.containsIgnoreCase ("timed out") && timeoutMs < 4000,
                   "FFmpeg fallback: silent child timeout kills process without waiting for pipe buffer fill",
                   "elapsed=" + juce::String ((juce::int64) timeoutMs) + " ms; " + fakeError);
        }
        else logf ("[SKIP] Decode mp3: neither lame nor an FFmpeg libmp3lame encoder is available\n");
    }
    dir.deleteRecursively();
}


void testAutoMixStartupReconciliation()
{
    const int adjacentIndices[2] = { 0, 1 };
    const bool bothLoaded[2] = { true, true };
    const bool onlyAPlaying[2] = { true, false };
    const auto adjacent = chooseAutoMixStartupPlan (adjacentIndices, bothLoaded, onlyAPlaying, 4);
    check (adjacent.valid && adjacent.activeDeck == 0 && adjacent.activeIndex == 0
               && adjacent.incomingDeck == 1 && adjacent.incomingIndex == 1
               && adjacent.incomingAlreadyLoaded,
           "AutoMix sequence: adopts the already-loaded next crate item instead of overwriting it");

    const bool onlyBPlaying[2] = { false, true };
    const auto next = chooseAutoMixStartupPlan (adjacentIndices, bothLoaded, onlyBPlaying, 4);
    check (next.valid && next.activeDeck == 1 && next.activeIndex == 1
               && next.incomingDeck == 0 && next.incomingIndex == 2
               && ! next.incomingAlreadyLoaded,
           "AutoMix sequence: alternates decks while advancing one shared crate index");

    // Exercise the exact handoff planner called by autoMixPrimeNext for a
    // full crate. Each completed transition changes the programme deck and
    // advances exactly one entry; the terminal plan must not wrap.
    int activeDeck = 0;
    int currentIndex = 0;
    bool allHandoffsCorrect = true;
    for (int handoffNumber = 0; handoffNumber < 49; ++handoffNumber)
    {
        const auto plan = makeAutoMixHandoffPlan (activeDeck, currentIndex, 50);
        allHandoffsCorrect = allHandoffsCorrect && plan.valid && plan.hasNext
            && plan.outgoingDeck == activeDeck && plan.incomingDeck == 1 - activeDeck
            && plan.nextIndex == handoffNumber + 1;
        activeDeck = plan.incomingDeck;
        currentIndex = plan.nextIndex;
    }
    const auto endPlan = makeAutoMixHandoffPlan (activeDeck, currentIndex, 50);
    check (allHandoffsCorrect && endPlan.valid && ! endPlan.hasNext
               && endPlan.nextIndex == 50 && endPlan.outgoingDeck == activeDeck
               && endPlan.incomingDeck == 1 - activeDeck,
           "AutoMix sequence: 50-entry crate advances through 49 alternating-deck handoffs and stops without wrapping");

    // A common real startup is a currently playing intro track that is
    // not in the selected crate. The first crate item must be primed on
    // the opposite deck rather than faulting on currentIndex == -1.
    const auto intro = makeAutoMixHandoffPlan (1, -1, 4);
    check (intro.valid && intro.hasNext && intro.outgoingDeck == 1
               && intro.incomingDeck == 0 && intro.nextIndex == 0,
           "AutoMix sequence: a playing non-crate intro automatically primes crate item one");

    const auto invalidBeforeStart = makeAutoMixHandoffPlan (1, -2, 4);
    check (! invalidBeforeStart.valid,
           "AutoMix sequence: indices before the intro sentinel are rejected");

    // The same policy protects Priming, Ready, and Mixing from treating a
    // not-yet-consumed Play command as a manual pause.
    const bool queuedPlayWaits = ! autoMixStoppedDeckIsManualPause (true, false, false, false)
        && autoMixStoppedDeckIsManualPause (true, false, false, true)
        && ! autoMixStoppedDeckIsManualPause (true, false, true, true)
        && ! autoMixStoppedDeckIsManualPause (false, false, false, true);
    check (queuedPlayWaits,
           "AutoMix startup: queued Play is not mistaken for an immediate manual pause");

    const int reversedIndices[2] = { 2, 1 };
    const bool bothPlaying[2] = { true, true };
    const auto ordered = chooseAutoMixStartupPlan (reversedIndices, bothLoaded, bothPlaying, 4);
    check (ordered.valid && ordered.activeDeck == 1 && ordered.activeIndex == 1,
           "AutoMix sequence: simultaneous decks resolve to the earlier crate item");
}

void testAutoMixCore()
{
    AutoMixStateMachine state;
    const bool startsOff = state.state() == AutoMixState::Off;
    const bool cannotPrimeEarly = ! state.apply (AutoMixEvent::BeginPriming);
    const bool armed = state.apply (AutoMixEvent::Arm) && state.state() == AutoMixState::Armed;
    const bool priming = state.apply (AutoMixEvent::BeginPriming) && state.state() == AutoMixState::Priming;
    const bool ready = state.apply (AutoMixEvent::IncomingReady) && state.state() == AutoMixState::Ready;
    const bool mixing = state.apply (AutoMixEvent::BeginMix) && state.state() == AutoMixState::Mixing;
    check (startsOff && cannotPrimeEarly && armed && priming && ready && mixing,
           "AutoMix: explicit arm and load-ready state progression is enforced");

    const bool held = state.apply (AutoMixEvent::Hold) && state.state() == AutoMixState::Held;
    const bool heldCannotAdvance = ! state.apply (AutoMixEvent::CompleteHandoff);
    const bool resumed = state.apply (AutoMixEvent::Resume) && state.state() == AutoMixState::Mixing;
    const bool takeover = state.apply (AutoMixEvent::TakeOver) && state.state() == AutoMixState::ManualTakeover;
    const bool takeoverTerminal = ! state.apply (AutoMixEvent::BeginPriming)
                               && ! state.apply (AutoMixEvent::Fail);
    const bool reset = state.apply (AutoMixEvent::Reset) && state.state() == AutoMixState::Off;
    check (held && heldCannotAdvance && resumed && takeover && takeoverTerminal && reset,
           "AutoMix: hold freezes state, manual takeover is terminal until explicit reset");

    AutoMixTransitionDefinition definition;
    definition.outgoingBars = 32;
    definition.incomingBars = 8;
    const auto timing = calculateAutoMixTiming (definition, 120.0, 128.0);
    const bool separateWindows = timing.valid
        && std::abs (timing.outgoingSeconds - 64.0) < 1.0e-9
        && std::abs (timing.incomingSeconds - 15.0) < 1.0e-9
        && std::abs (timing.overlapSeconds - 15.0) < 1.0e-9;
    check (separateWindows, "AutoMix: OUT and IN use their own BPM and bar definitions",
           "OUT=" + juce::String (timing.outgoingSeconds, 2) + "s IN=" + juce::String (timing.incomingSeconds, 2) + "s");

    const double nextBar = autoMixSecondsToNextBar (6.5, 120.0, 4);
    const double onBar = autoMixSecondsToNextBar (8.0, 120.0, 4);
    const double beforeGrid = autoMixSecondsToNextBar (-0.5, 120.0, 4);
    check (std::abs (nextBar - 0.75) < 1.0e-9 && onBar == 0.0
           && std::abs (beforeGrid - 0.25) < 1.0e-9,
           "AutoMix phrase timing: transition start resolves to the next 4/4 bar downbeat");

    const double audioLead = 512.0 / 44100.0;
    const double atBarEffective = autoMixEffectiveScheduleDelay (0.0, audioLead);
    const double insideLeadEffective = autoMixEffectiveScheduleDelay (audioLead * 0.5, audioLead);
    const double outsideLeadEffective = autoMixEffectiveScheduleDelay (0.05, audioLead);
    check (std::abs (atBarEffective - audioLead) < 1.0e-9
           && std::abs (insideLeadEffective - audioLead) < 1.0e-9
           && std::abs (outsideLeadEffective - 0.05) < 1.0e-9
           && atBarEffective < 0.02,
           "AutoMix phrase timing: a bar inside the audio safety lead schedules at the next safe block, not one full bar late",
           "lead=" + juce::String (audioLead * 1000.0, 3) + " ms effective=" +
           juce::String (atBarEffective * 1000.0, 3) + " ms");

    const bool triggerBeforeBoundary = autoMixTransitionWindowReached (17.90, 16.0, 2.0);
    const bool triggerAtGuard = autoMixTransitionWindowReached (18.14, 16.0, 2.0);
    const bool doNotTriggerTooEarly = autoMixTransitionWindowReached (18.16, 16.0, 2.0);
    const bool shortLookaheadWindowAllowed = autoMixOutWindowCanBeScheduled (17.90, 16.0, 2.0);
    const bool excessiveShorteningRejected = ! autoMixOutWindowCanBeScheduled (17.80, 16.0, 2.0);
    const bool unusableWindowRejected = ! autoMixOutWindowCanBeScheduled (2.04, 16.0, 2.0);
    check (triggerBeforeBoundary && triggerAtGuard && ! doNotTriggerTooEarly
           && shortLookaheadWindowAllowed && excessiveShorteningRejected && unusableWindowRejected,
           "AutoMix controller: timer lookahead and OUT-window tolerance agree; only bounded shortening is allowed");

    const double justAfterDownbeat = autoMixSecondsToNextOrJustCrossedBar (0.20, 120.0, 4, 0.15);
    const double outsideLateWindow = autoMixSecondsToNextOrJustCrossedBar (0.40, 120.0, 4, 0.15);
    const double justBeforeDownbeat = autoMixSecondsToNextOrJustCrossedBar (3.98, 120.0, 4, 0.15);
    const bool rolloverStillSchedulable = autoMixOutWindowCanBeScheduled (16.10, 16.0, justAfterDownbeat);
    check (std::abs (justAfterDownbeat) < 1.0e-9
           && std::abs (outsideLateWindow - 1.8) < 1.0e-9
           && std::abs (justBeforeDownbeat - 0.01) < 1.0e-9
           && rolloverStillSchedulable,
           "AutoMix controller: timer tick just after downbeat keeps the crossed boundary instead of skipping a bar");

    const auto justAfterDecision = evaluateAutoMixTransitionWindow (
        16.10, 0.20, 120.0, 4, audioLead, 16.0);
    const auto missedBoundaryDecision = evaluateAutoMixTransitionWindow (
        16.10, 0.40, 120.0, 4, audioLead, 16.0);
    check (justAfterDecision.shouldBegin && justAfterDecision.canSchedule
           && std::abs (justAfterDecision.delaySeconds - audioLead) < 1.0e-9
           && std::abs (justAfterDecision.scheduledOutSeconds - 16.0) < 1.0e-9
           && missedBoundaryDecision.shouldBegin && ! missedBoundaryDecision.canSchedule,
           "AutoMix controller: shared trigger/commit decision accepts a just-crossed bar and rejects a genuinely missed phrase");

    const auto normalSchedule = makeAutoMixSchedulePlan (justAfterDecision, 16.0, 16.10);
    const auto lateRecovery = makeAutoMixSchedulePlan (missedBoundaryDecision, 16.0, 16.10);
    check (normalSchedule.valid && ! normalSchedule.recoveredLateWindow
           && std::abs (normalSchedule.delaySeconds - audioLead) < 1.0e-9
           && std::abs (normalSchedule.outgoingSeconds - 16.0) < 1.0e-9
           && lateRecovery.valid && lateRecovery.recoveredLateWindow
           && std::abs (lateRecovery.delaySeconds) < 1.0e-9
           && std::abs (lateRecovery.outgoingSeconds - 16.0) < 1.0e-9,
           "AutoMix controller: a missed phrase recovers immediately without cancelling the incoming deck or shortening the configured OUT fade");

    const auto pitchMatch = calculateAutoMixTempoMatch (120.0, 126.0);
    const auto pitchRejected = calculateAutoMixTempoMatch (150.0, 100.0);
    const auto halfTimeMatch = calculateAutoMixTempoMatch (120.0, 60.0);
    const auto doubleTimeMatch = calculateAutoMixTempoMatch (70.0, 140.0);
    const auto nearLimitMatch = calculateAutoMixTempoMatch (116.0, 100.0);
    const auto beyondLimitRejected = calculateAutoMixTempoMatch (116.1, 100.0);
    check (pitchMatch.valid && std::abs (pitchMatch.effectiveBpm - 120.0) < 1.0e-8
           && std::abs (pitchMatch.pitch) <= 1.0
           && halfTimeMatch.valid && std::abs (halfTimeMatch.pitch) < 1.0e-9
           && std::abs (halfTimeMatch.effectiveBpm - 120.0) < 1.0e-8
           && doubleTimeMatch.valid && std::abs (doubleTimeMatch.pitch) < 1.0e-9
           && std::abs (doubleTimeMatch.effectiveBpm - 70.0) < 1.0e-8
           && nearLimitMatch.valid && ! beyondLimitRejected.valid && ! pitchRejected.valid,
           "AutoMix tempo: folds half/double-time grids, preserves +/-16% residual limit, and rejects unsafe matches");

    // A short incoming file must never outlive either fade envelope. Keep
    // the selected 8-bar timing unchanged when it fits; compress both fades
    // only when the incoming deck has less source runway than requested.
    AutoMixTransitionDefinition shortDefinition;
    shortDefinition.outgoingBars = 8;
    shortDefinition.incomingBars = 8;
    const auto requestedShortTiming = calculateAutoMixTiming (shortDefinition, 90.0, 90.0);
    const auto fittedShortTiming = fitAutoMixTimingToIncomingRunway (requestedShortTiming, 18.0);
    const auto normalLengthTiming = fitAutoMixTimingToIncomingRunway (
        calculateAutoMixTiming (shortDefinition, 120.0, 120.0), 18.0);
    const auto impossibleShortTiming = fitAutoMixTimingToIncomingRunway (requestedShortTiming, 0.20);
    check (requestedShortTiming.valid && requestedShortTiming.outgoingSeconds > 18.0
           && fittedShortTiming.valid
           && fittedShortTiming.outgoingSeconds < requestedShortTiming.outgoingSeconds
           && fittedShortTiming.incomingSeconds < requestedShortTiming.incomingSeconds
           && fittedShortTiming.outgoingSeconds <= 17.75 + 1.0e-9
           && fittedShortTiming.incomingSeconds <= 17.75 + 1.0e-9
           && normalLengthTiming.valid
           && std::abs (normalLengthTiming.outgoingSeconds - 16.0) < 1.0e-9
           && std::abs (normalLengthTiming.incomingSeconds - 16.0) < 1.0e-9
           && ! impossibleShortTiming.valid,
           "AutoMix short-track safety: 18-second incoming tracks complete both fades before source end; normal 8-bar fades stay untouched",
           "short OUT=" + juce::String (fittedShortTiming.outgoingSeconds, 3)
               + "s IN=" + juce::String (fittedShortTiming.incomingSeconds, 3) + "s");

    const bool invalidGrid = ! calculateAutoMixTiming (definition, 0.0, 128.0).valid
                          && ! calculateAutoMixTiming (definition, 120.0, std::numeric_limits<double>::quiet_NaN()).valid;
    check (invalidGrid, "AutoMix: invalid or unavailable BPM refuses automatic transition timing");

    const double out0 = autoMixOutgoingGain (0.0), outHalf = autoMixOutgoingGain (0.5), out1 = autoMixOutgoingGain (1.0);
    const double in0 = autoMixIncomingGain (0.0), inHalf = autoMixIncomingGain (0.5), in1 = autoMixIncomingGain (1.0);
    const bool envelopes = std::abs (out0 - 1.0) < 1.0e-9 && std::abs (out1) < 1.0e-9
        && std::abs (in0) < 1.0e-9 && std::abs (in1 - 1.0) < 1.0e-9
        && outHalf > 0.0 && inHalf > 0.0
        && std::abs (outHalf * outHalf + inHalf * inHalf - 1.0) < 1.0e-9
        && autoMixEnvelopeProgress (-1.0, 10.0) == 0.0
        && autoMixEnvelopeProgress (11.0, 10.0) == 1.0;
    check (envelopes, "AutoMix: independent equal-power envelopes are bounded and reach exact endpoints");
}


void testAutoMixAudioAutomation()
{
    AudioEngine engine;
    engine.prepare (SR, 512);
    juce::AudioBuffer<float> output (2, 512);

    engine.armAutoMixMuted (1);
    const bool mutedBeforeStart = engine.autoMixCurrentGain (1) == 0.0;
    const bool accepted = engine.scheduleAutoMixTransition (0, 1, 0, 1024, 2048);
    const int blocksToHalfProgress = (engine.autoMixScheduleLeadSamples() + 512 + 511) / 512;
    for (int block = 0; block < blocksToHalfProgress; ++block)
        engine.renderOffline (output);
    const double outHalf = engine.autoMixCurrentGain (0);
    const double inQuarter = engine.autoMixCurrentGain (1);
    const bool independentProgress = accepted
        && std::abs (outHalf - std::cos (0.5 * juce::MathConstants<double>::halfPi)) < 0.002
        && std::abs (inQuarter - std::sin (0.25 * juce::MathConstants<double>::halfPi)) < 0.002;
    check (mutedBeforeStart && independentProgress, "AutoMix audio: incoming deck stays muted during preroll and paired envelopes use independent durations",
           "OUT=" + juce::String (outHalf, 3) + " IN=" + juce::String (inQuarter, 3));

    engine.setAutoMixHeld (true);
    engine.renderOffline (output);
    const double heldOut = engine.autoMixCurrentGain (0);
    const double heldIn = engine.autoMixCurrentGain (1);
    const bool held = std::abs (heldOut - outHalf) < 1.0e-9 && std::abs (heldIn - inQuarter) < 1.0e-9;
    engine.setAutoMixHeld (false);
    engine.renderOffline (output);
    engine.renderOffline (output);
    engine.renderOffline (output);
    engine.renderOffline (output);
    const bool completed = engine.autoMixFadeFinished (0) && engine.autoMixFadeFinished (1)
        && std::abs (engine.autoMixCurrentGain (0)) < 1.0e-9
        && std::abs (engine.autoMixCurrentGain (1) - 1.0) < 1.0e-9;
    check (held && completed, "AutoMix audio: HOLD freezes automation while playback clock resumes to exact endpoints");

    // Re-arm the real AudioEngine envelope scheduler for every one of the
    // 49 handoffs in a 50-track crate. This catches stale completed-envelope
    // state or a deck-role swap that only works for the first transition.
    int sequenceDeck = 0;
    int sequenceIndex = 0;
    bool allAudioHandoffsCompleted = true;
    for (int handoff = 0; handoff < 49; ++handoff)
    {
        const auto plan = makeAutoMixHandoffPlan (sequenceDeck, sequenceIndex, 50);
        const bool scheduled = plan.valid && plan.hasNext
            && engine.scheduleAutoMixTransition (plan.outgoingDeck, plan.incomingDeck, 0, 256, 256);
        engine.renderOffline (output);
        engine.renderOffline (output); // one block reaches the safe start; the next runs the complete envelope
        allAudioHandoffsCompleted = allAudioHandoffsCompleted && scheduled
            && engine.autoMixFadeFinished (plan.outgoingDeck)
            && engine.autoMixFadeFinished (plan.incomingDeck)
            && std::abs (engine.autoMixCurrentGain (plan.outgoingDeck)) < 1.0e-9
            && std::abs (engine.autoMixCurrentGain (plan.incomingDeck) - 1.0) < 1.0e-9;
        sequenceDeck = plan.incomingDeck;
        sequenceIndex = plan.nextIndex;
    }
    const auto finalPlan = makeAutoMixHandoffPlan (sequenceDeck, sequenceIndex, 50);
    check (allAudioHandoffsCompleted && finalPlan.valid && ! finalPlan.hasNext,
           "AutoMix audio: real envelope scheduler completes 49 consecutive alternating handoffs without stale state");

    // The physical crossfader belongs to the performer and must not jump to
    // an endpoint when the incoming deck becomes the programme deck.
    const double releaseGainA = engine.autoMixCurrentGain (0);
    const double releaseGainB = engine.autoMixCurrentGain (1);
    engine.params["xf.pos"].setActual (0.37f);
    engine.releaseAutoMixToManual();
    const bool released = ! engine.autoMixAutomationEnabled()
        && std::abs (engine.params["deck1.xassign"].get() - 0.0f) < 1.0e-6f
        && std::abs (engine.params["deck2.xassign"].get() - 2.0f) < 1.0e-6f
        && std::abs (engine.params["xf.pos"].get() - 0.37f) < 1.0e-6f
        && releaseGainA < 1.0e-5 && releaseGainB > 0.99999;
    check (released && ! engine.scheduleAutoMixTransition (0, 0, 0, 100, 100)
                   && ! engine.scheduleAutoMixTransition (0, 1, 0, 0, 100),
            "AutoMix audio: manual handoff preserves the performer's crossfader position, A/B assignments and rejects invalid schedules");

    // A reversed A/B assignment must map the same programme balance in the
    // opposite physical direction, without rewriting either assignment.
    AudioEngine reversed;
    reversed.prepare (SR, 512);
    reversed.params["deck1.xassign"].setActual (2.0f);
    reversed.params["deck2.xassign"].setActual (0.0f);
    reversed.armAutoMixMuted (0);
    const bool reverseScheduled = reversed.scheduleAutoMixTransition (1, 0, 0, 4096, 4096);
    juce::AudioBuffer<float> reverseOutput (2, 512);
    for (int block = 0; block < 4; ++block) reversed.renderOffline (reverseOutput);
    const float reversePosition = reversed.params["xf.pos"].get();
    reversed.releaseAutoMixToManual();
    const bool reversedAssignmentsPreserved = reverseScheduled
        && std::abs (reversed.params["deck1.xassign"].get() - 2.0f) < 1.0e-6f
        && std::abs (reversed.params["deck2.xassign"].get() - 0.0f) < 1.0e-6f
        && std::abs (reversed.params["xf.pos"].get() - reversePosition) < 1.0e-6f;
    check (reversedAssignmentsPreserved,
           "AutoMix audio: reversed deck assignments preserve the physical crossfader without rewiring");

    // A non-equal-power curve must also retain a live crossfader. The faders
    // compensate for that curve's gain law rather than bypassing its routing.
    AudioEngine linearCurve;
    linearCurve.prepare (SR, 512);
    linearCurve.params["xf.curve"].setActual (1.0f);
    linearCurve.armAutoMixMuted (1);
    const bool linearScheduled = linearCurve.scheduleAutoMixTransition (0, 1, 0, 4096, 4096);
    linearCurve.renderOffline (reverseOutput);
    linearCurve.renderOffline (reverseOutput);
    linearCurve.renderOffline (reverseOutput);
    const double linearGainA = linearCurve.autoMixCurrentGain (0);
    const double linearGainB = linearCurve.autoMixCurrentGain (1);
    linearCurve.params["xf.pos"].setActual (0.5f);
    linearCurve.releaseAutoMixToManual();
    check (linearScheduled && linearGainA > 0.0 && linearGainB > 0.0
               && linearCurve.params["xf.pos"].get() > 0.0f
               && linearCurve.params["xf.pos"].get() < 1.0f
               && std::abs (linearCurve.params["deck1.xassign"].get() - 0.0f) < 1.0e-6f
               && std::abs (linearCurve.params["deck2.xassign"].get() - 2.0f) < 1.0e-6f,
           "AutoMix audio: linear crossfader curve keeps opposing assignments connected at the handoff balance");

    // If the crossfader itself is the takeover gesture, its requested position
    // belongs to the user and must not be overwritten by the release handoff.
    AudioEngine manualGesture;
    manualGesture.prepare (SR, 512);
    manualGesture.armAutoMixMuted (1);
    manualGesture.scheduleAutoMixTransition (0, 1, 0, 4096, 4096);
    manualGesture.renderOffline (reverseOutput);
    manualGesture.params["xf.pos"].setActual (0.37f);
    const double gestureGainA = manualGesture.autoMixCurrentGain (0);
    const double gestureGainB = manualGesture.autoMixCurrentGain (1);
    const float gestureCrossA = std::cos (0.37f * juce::MathConstants<float>::halfPi);
    const float gestureCrossB = std::sin (0.37f * juce::MathConstants<float>::halfPi);
    manualGesture.releaseAutoMixToManual ("xf.pos");
    const float expectedGestureFaderA = gestureCrossA > 1.0e-7f
        ? (float) std::sqrt (gestureGainA / gestureCrossA) : 1.0f;
    const float expectedGestureFaderB = gestureCrossB > 1.0e-7f
        ? (float) std::sqrt (gestureGainB / gestureCrossB) : 1.0f;
    check (std::abs (manualGesture.params["xf.pos"].get() - 0.37f) < 1.0e-6f
               && std::abs (manualGesture.params["deck1.xassign"].get() - 0.0f) < 1.0e-6f
               && std::abs (manualGesture.params["deck2.xassign"].get() - 2.0f) < 1.0e-6f
               && std::abs (manualGesture.params["deck1.fader"].get() - juce::jlimit (0.0f, 1.0f, expectedGestureFaderA)) < 1.0e-5f
               && std::abs (manualGesture.params["deck2.fader"].get() - juce::jlimit (0.0f, 1.0f, expectedGestureFaderB)) < 1.0e-5f,
           "AutoMix audio: crossfader takeover preserves the user's position, routing and compensated strip gains");    
    // Keep the physical slider stationary without losing programme level when
    // the incoming deck is handed back to the manual crossfader.
    AudioEngine levelHandoff;
    levelHandoff.prepare (SR, 512);
    auto constantA = clickTrack (120.0, 0.0, 10.0);
    auto constantB = clickTrack (120.0, 0.0, 10.0);
    for (auto* track : { constantA.get(), constantB.get() })
        for (int ch = 0; ch < track->audio.getNumChannels(); ++ch)
            for (int sample = 0; sample < track->audio.getNumSamples(); ++sample)
                track->audio.setSample (ch, sample,
                    0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * sample / SR));
    levelHandoff.deck (0).loadTrack (constantA);
    levelHandoff.deck (1).loadTrack (constantB);
    juce::AudioBuffer<float> levelBlock (2, 512);
    for (int i = 0; i < 4; ++i) levelHandoff.renderOffline (levelBlock);
    levelHandoff.post (Cmd::Play, 0);
    levelHandoff.post (Cmd::Play, 1);
    for (int i = 0; i < 4; ++i) levelHandoff.renderOffline (levelBlock);
    levelHandoff.params["xf.pos"].setActual (0.37f);
    const bool levelScheduled = levelHandoff.scheduleAutoMixTransition (0, 1, 0, 4096, 4096);
    for (int i = 0; i < 16; ++i) levelHandoff.renderOffline (levelBlock);
    juce::AudioBuffer<float> beforeRelease (2, 512), afterRelease (2, 512);
    levelHandoff.renderOffline (beforeRelease);
    levelHandoff.releaseAutoMixToManual();
    levelHandoff.renderOffline (afterRelease);
    auto rms = [] (const juce::AudioBuffer<float>& buffer)
    {
        double sum = 0.0;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                sum += (double) buffer.getSample (ch, i) * buffer.getSample (ch, i);
        return std::sqrt (sum / (double) (buffer.getNumChannels() * buffer.getNumSamples()));
    };
    const double beforeRms = rms (beforeRelease), afterRms = rms (afterRelease);
    check (levelScheduled && std::abs (levelHandoff.params["xf.pos"].get() - 0.37f) < 1.0e-6f
               && beforeRms > 1.0e-4 && std::abs (afterRms - beforeRms) < beforeRms * 0.04,
           "AutoMix audio: crossfader stays at the performer's position with no programme-level jump at manual release");

}

void testAutoMixShortTrackHandoff()
{
    AudioEngine engine;
    engine.prepare (SR, 512);
    juce::AudioBuffer<float> output (2, 512);

    auto outgoingTrack = clickTrack (60.0, 0.04, 40.0);
    auto incomingTrack = clickTrack (90.0, 0.04, 18.0);
    auto& outgoing = engine.deck (0);
    auto& incoming = engine.deck (1);
    outgoing.loadTrack (outgoingTrack);
    incoming.loadTrack (incomingTrack);
    engine.renderOffline (output);
    outgoing.collectGarbage();
    incoming.collectGarbage();
    outgoing.gridBpm.store (60.0);
    outgoing.gridOffsetFrames.store (0.04 * SR);
    incoming.gridBpm.store (90.0);
    incoming.gridOffsetFrames.store (0.04 * SR);
    outgoing.post (Cmd::Play);
    engine.renderOffline (output);

    engine.armAutoMixMuted (1);
    incoming.post (Cmd::Seek, 0, 0.04 * SR);
    incoming.post (Cmd::AutoMixPrime);
    for (int block = 0; block < 48; ++block) engine.renderOffline (output);

    AutoMixTransitionDefinition definition;
    definition.outgoingBars = 8;
    definition.incomingBars = 8;
    const auto requested = calculateAutoMixTiming (definition, 60.0, 90.0);
    const double runway = (incoming.status.trackFrames.load() - 0.04 * SR) / SR;
    const auto fitted = fitAutoMixTimingToIncomingRunway (requested, runway);
    const auto outSamples = (std::uint64_t) std::llround (fitted.outgoingSeconds * SR);
    const auto inSamples = (std::uint64_t) std::llround (fitted.incomingSeconds * SR);
    const bool scheduled = fitted.valid
        && fitted.outgoingSeconds < requested.outgoingSeconds
        && fitted.incomingSeconds < requested.incomingSeconds
        && engine.scheduleAutoMixTransition (0, 1, 0, outSamples, inSamples);

    const int blocksToComplete = (int) ((std::max (outSamples, inSamples) + 511) / 512) + 4;
    for (int block = 0; block < blocksToComplete; ++block) engine.renderOffline (output);

    const bool incomingProvedPlayback = incoming.status.loaded.load()
        && incoming.status.playing.load() && ! incoming.status.ended.load()
        && incoming.status.autoMixReleaseConsumed.load()
        && ! incoming.status.autoMixPositionHeld.load()
        && incoming.status.autoMixAdvancedFrames.load() >= SR * 0.05;
    const bool bothFadesCompleted = engine.autoMixFadeFinished (0)
        && engine.autoMixFadeFinished (1)
        && std::abs (engine.autoMixCurrentGain (0)) < 1.0e-9
        && std::abs (engine.autoMixCurrentGain (1) - 1.0) < 1.0e-9;
    check (scheduled && incomingProvedPlayback && bothFadesCompleted,
           "AutoMix short-track integration: an 18-second incoming track completes a safe 8-bar handoff without ending before proof",
           "runway=" + juce::String (runway, 3) + "s fitted OUT="
               + juce::String (fitted.outgoingSeconds, 3) + "s IN="
               + juce::String (fitted.incomingSeconds, 3) + "s advanced="
               + juce::String (incoming.status.autoMixAdvancedFrames.load() * 1000.0 / SR, 1) + "ms");
    engine.clearAutoMixAutomation();
}

void testAutoMixDeckHandoffSequence()
{
    AudioEngine engine;
    engine.prepare (SR, 512);
    juce::AudioBuffer<float> output (2, 512);

    // This drives the same two DeckEngine instances, load mailbox, command
    // queues, beat alignment and AudioEngine envelope scheduler used by CHOOM.
    // It deliberately avoids pretending to cover DeckController's asynchronous
    // file decoder or MainComponent's message-thread state machine.
    std::array<std::shared_ptr<TrackData>, 50> tracks;
    for (int i = 0; i < (int) tracks.size(); ++i)
    {
        const double offset = 0.04 + (double) (i % 5) * 0.005;
        // Match the 5 s async fixtures: 1.5 s can end while the next-bar
        // scheduler waits through preroll, testing end-of-track rather than phase.
        tracks[(size_t) i] = clickTrack (120.0, offset, 5.0);
        tracks[(size_t) i]->title = "automix_sequence_" + juce::String (i + 1);
    }

    int activeDeck = 0;
    auto& first = engine.deck (activeDeck);
    first.loadTrack (tracks[0]);
    first.gridBpm.store (120.0);
    first.gridOffsetFrames.store (0.04 * tracks[0]->sampleRate);
    engine.renderOffline (output); // activate the first real deck load
    first.post (Cmd::Play);
    engine.renderOffline (output);

    bool everyDeckLoadActivated = first.status.loaded.load() && first.status.playing.load();
    bool everyIncomingDeckStarted = everyDeckLoadActivated;
    bool everyTrackWasCorrect = true;
    bool everyBeatWasAligned = true;
    double worstPhaseErrorMs = 0.0;
    int worstPhaseHandoff = -1;
    double worstOutgoingBeat = 0.0, worstIncomingBeat = 0.0;
    double worstOutgoingSpeed = 0.0, worstIncomingSpeed = 0.0;
    bool everyEnvelopeCompleted = true;
    bool holdLifecyclePreserved = true;
    int observedHandoffs = 0;

    for (int index = 1; index < (int) tracks.size(); ++index)
    {
        const int incomingDeck = 1 - activeDeck;
        auto& outgoing = engine.deck (activeDeck);
        auto& incoming = engine.deck (incomingDeck);
        const auto& track = tracks[(size_t) index];
        const double gridOffset = (0.04 + (double) (index % 5) * 0.005) * track->sampleRate;

        incoming.loadTrack (track);
        incoming.gridBpm.store (120.0);
        incoming.gridOffsetFrames.store (gridOffset);
        engine.renderOffline (output); // the load mailbox is consumed by the audio thread
        incoming.collectGarbage();

        everyDeckLoadActivated = everyDeckLoadActivated && incoming.loadSettled()
            && incoming.status.loaded.load() && incoming.getTrack() == track;
        everyTrackWasCorrect = everyTrackWasCorrect && incoming.getTrack() == track;

        // Match production: arm a zero-gain envelope, seek to IN, then spin the
        // platter without advancing the playhead. Release is scheduled at OUT's
        // next bar boundary, on the exact same sample as the paired fades.
        engine.armAutoMixMuted (incomingDeck);
        incoming.post (Cmd::Seek, 0, gridOffset);
        incoming.post (Cmd::AutoMixPrime);
        for (int settleBlock = 0; settleBlock < 48; ++settleBlock)
            engine.renderOffline (output);
        const bool prerollMuted = engine.autoMixCurrentGain (incomingDeck) == 0.0;
        const bool prerollAtINPoint = std::abs (incoming.status.pos.load() - gridOffset) <= 1.0
            && incoming.status.autoMixPositionHeld.load();
        const bool prerollSourceReady = incoming.status.autoMixSourceReady.load();
        const double scheduleLead = (double) engine.autoMixScheduleLeadSamples() / SR;
        const double barDelay = autoMixEffectiveScheduleDelay (
            autoMixSecondsToNextOrJustCrossedBar (outgoing.beatPosition(), 120.0, 4),
            scheduleLead);
        const auto desiredStartSamples = (std::uint64_t) std::llround (barDelay * SR);
        const auto leadSamples = (std::uint64_t) engine.autoMixScheduleLeadSamples();
        const auto delaySamples = desiredStartSamples > leadSamples
            ? desiredStartSamples - leadSamples : 0;
        const bool scheduled = engine.scheduleAutoMixTransition (activeDeck, incomingDeck, delaySamples, 512, 512);
        // Deliberately invalidate one scheduled release. AudioEngine must reassert
        // the authoritative sample from its envelope snapshot after deck commands drain.
        if (index == 1)
            incoming.scheduleAutoMixRelease (std::numeric_limits<std::uint64_t>::max());
        const int blocksToStart = (int) (desiredStartSamples / 512);
        // Render beyond the short test fade so the lifecycle assertion proves at least
        // 50 ms of source-backed playhead movement, not merely release acknowledgement.
        const int blocksToComplete = (int) ((desiredStartSamples + 511) / 512) + 8;
        for (int block = 0; block < blocksToStart; ++block) engine.renderOffline (output);
        if (index == 2)
        {
            // HOLD freezes the AutoMix sample clock and must not let the platter's
            // per-block sample offset consume a pending release. The programme deck
            // continues playing while the incoming platter remains parked at IN.
            const double outgoingBeforeHold = outgoing.status.pos.load();
            engine.setAutoMixHeld (true);
            engine.renderOffline (output);
            const bool outgoingContinued = outgoing.status.pos.load() > outgoingBeforeHold;
            const bool incomingStayedHeld = incoming.status.autoMixPositionHeld.load()
                && incoming.status.autoMixAdvancedFrames.load() == 0.0;
            engine.setAutoMixHeld (false);
            holdLifecyclePreserved = holdLifecyclePreserved && outgoingContinued && incomingStayedHeld;
        }
        const bool heldThroughDelay = std::abs (incoming.status.pos.load() - gridOffset) <= 1.0;
        for (int block = blocksToStart; block < blocksToComplete; ++block)
            engine.renderOffline (output);

        const double outgoingBeat = outgoing.beatPosition();
        const double incomingBeat = incoming.beatPosition();
        double phaseError = outgoingBeat - incomingBeat;
        phaseError -= std::round (phaseError / 4.0) * 4.0;

        const bool releasedAtTransition = ! incoming.status.autoMixPositionHeld.load();
        const bool releaseAcknowledged = incoming.status.autoMixReleaseConsumed.load();
        const bool sourceBackedMovement = incoming.status.autoMixAdvancedFrames.load() >= SR * 0.05;
        everyIncomingDeckStarted = everyIncomingDeckStarted
            && incoming.status.playing.load() && incoming.status.loaded.load()
            && releaseAcknowledged && sourceBackedMovement;
        everyIncomingDeckStarted = everyIncomingDeckStarted && prerollMuted && prerollAtINPoint
            && prerollSourceReady && heldThroughDelay && releasedAtTransition;
        const double phaseErrorMs = std::abs (phaseError * 60.0 / 120.0) * 1000.0;
        if (phaseErrorMs > worstPhaseErrorMs)
        {
            worstPhaseErrorMs = phaseErrorMs;
            worstPhaseHandoff = index;
            worstOutgoingBeat = outgoingBeat;
            worstIncomingBeat = incomingBeat;
            worstOutgoingSpeed = outgoing.status.speed.load();
            worstIncomingSpeed = incoming.status.speed.load();
        }
        everyBeatWasAligned = everyBeatWasAligned && ! outgoing.status.ended.load()
            && outgoingBeat >= 0.0 && incomingBeat >= 0.0 && phaseErrorMs < 12.0
            && std::abs (incoming.status.speed.load() - 1.0) < 0.001;
        everyEnvelopeCompleted = everyEnvelopeCompleted && scheduled
            && engine.autoMixFadeFinished (activeDeck) && engine.autoMixFadeFinished (incomingDeck)
            && std::abs (engine.autoMixCurrentGain (activeDeck)) < 1.0e-9
            && std::abs (engine.autoMixCurrentGain (incomingDeck) - 1.0) < 1.0e-9;

        outgoing.post (Cmd::Pause);
        engine.renderOffline (output);
        activeDeck = incomingDeck;
        ++observedHandoffs;
    }

    const auto& finalTrack = tracks.back();
    engine.deck (activeDeck).collectGarbage();
    everyTrackWasCorrect = everyTrackWasCorrect
        && engine.deck (activeDeck).getTrack() == finalTrack
        && engine.deck (activeDeck).status.playing.load();

    check (observedHandoffs == 49 && everyDeckLoadActivated && everyTrackWasCorrect,
           "AutoMix deck integration: 50 distinct tracks activate through 49 real alternating deck loads",
           "handoffs=" + juce::String (observedHandoffs));
    check (everyIncomingDeckStarted,
           "AutoMix deck integration: every incoming deck consumes its release and proves 50 ms of source-backed playhead movement");
    check (holdLifecyclePreserved,
           "AutoMix deck integration: HOLD freezes a pending platter release while outgoing programme playback continues");
    check (everyBeatWasAligned,
           "AutoMix deck integration: each incoming track is phase-aligned to the outgoing programme",
           "phase tolerance=12 ms; worst=" + juce::String (worstPhaseErrorMs, 3)
                + " ms at handoff " + juce::String (worstPhaseHandoff + 1)
                + "; beats=" + juce::String (worstOutgoingBeat, 6) + "/" + juce::String (worstIncomingBeat, 6)
                + "; speeds=" + juce::String (worstOutgoingSpeed, 6) + "/" + juce::String (worstIncomingSpeed, 6));
    check (everyEnvelopeCompleted,
           "AutoMix deck integration: each deck handoff completes both real AudioEngine envelopes at the correct endpoints");
    engine.clearAutoMixAutomation();
}

void testAutoMixAsyncDeckLoadingSequence()
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_automix_async_sequence");
    dir.deleteRecursively();
    dir.createDirectory();

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    juce::WavAudioFormat wav;
    std::array<juce::File, 50> files;
    std::array<double, 50> offsets {};
    std::array<double, 50> bpms {};

    bool fixturesWritten = true;
    for (int i = 0; i < (int) files.size(); ++i)
    {
        offsets[(size_t) i] = 0.035 + (double) (i % 5) * 0.004;
        bpms[(size_t) i] = 118.0 + (double) (i % 5) * 1.5; // small real tempo changes across the crate
        // Keep the active programme comfortably longer than the simulated handoff window.
        auto track = clickTrack (bpms[(size_t) i], offsets[(size_t) i], 5.0);
        files[(size_t) i] = dir.getChildFile ("sequence_" + juce::String (i + 1) + ".wav");
        std::unique_ptr<juce::FileOutputStream> stream (files[(size_t) i].createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> writer (stream ? wav.createWriterFor (stream.get(), 44100.0, 2, 16, {}, 0) : nullptr);
        if (writer == nullptr) { fixturesWritten = false; break; }
        stream.release();
        if (! writer->writeFromAudioSampleBuffer (track->audio, 0, (int) track->numFrames))
        { fixturesWritten = false; break; }
    }

    AudioEngine engine;
    engine.prepare (SR, 512);
    juce::ThreadPool pool (2);
    Library library (dir);
    for (int i = 0; i < (int) files.size() && fixturesWritten; ++i)
    {
        auto& info = library.addOrUpdate (files[(size_t) i], formats);
        info.analysed = true;
        info.bpm = bpms[(size_t) i];
        info.gridOffset = offsets[(size_t) i];
    }

    auto deckA = std::make_unique<DeckController> (0, engine, library, formats, pool);
    auto deckB = std::make_unique<DeckController> (1, engine, library, formats, pool);
    DeckController* controllers[2] = { deckA.get(), deckB.get() };
    juce::AudioBuffer<float> output (2, 512);
    auto waitForLoadedFile = [&] (DeckController& controller, int deck, const juce::File& file)
    {
        for (int attempt = 0; attempt < 5000; ++attempt)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
            engine.renderOffline (output);
            controller.tick();
            const auto track = controller.track();
            if (track != nullptr && track->path == file.getFullPathName()
                && engine.deck (deck).loadSettled() && engine.deck (deck).status.loaded.load())
                return true;
            juce::Thread::sleep (1);
        }
        return false;
    };

    bool allFilesLoaded = fixturesWritten;
    bool everyIncomingTrackPlayed = fixturesWritten;
    bool everyIncomingPhaseAligned = fixturesWritten;
    double worstAsyncPhaseErrorMs = 0.0;
    int worstAsyncHandoff = -1;
    double worstOutgoingPhase = -1.0, worstIncomingPhase = -1.0;
    double worstOutgoingSpeed = 0.0, worstIncomingSpeed = 0.0;
    double worstOutgoingBpm = 0.0, worstIncomingBpm = 0.0;
    bool everyHandoffCompleted = fixturesWritten;
    bool sequenceOrderPreserved = fixturesWritten;
    int observedHandoffs = 0;
    int activeDeck = 0;

    if (fixturesWritten)
    {
        controllers[0]->loadFile (files[0]);
        allFilesLoaded = waitForLoadedFile (*controllers[0], 0, files[0]);
        sequenceOrderPreserved = allFilesLoaded && controllers[0]->track()->path == files[0].getFullPathName();
        if (allFilesLoaded)
        {
            engine.deck (0).post (Cmd::Play);
            engine.renderOffline (output);
        }
    }

    for (int index = 1; index < (int) files.size() && allFilesLoaded; ++index)
    {
        const int incomingDeck = 1 - activeDeck;
        auto& incomingController = *controllers[incomingDeck];
        auto& incoming = engine.deck (incomingDeck);
        auto& outgoing = engine.deck (activeDeck);

        incomingController.loadFile (files[(size_t) index]);
        const bool loaded = waitForLoadedFile (incomingController, incomingDeck, files[(size_t) index]);
        allFilesLoaded = allFilesLoaded && loaded;
        sequenceOrderPreserved = sequenceOrderPreserved && loaded
            && incomingController.track() != nullptr
            && incomingController.track()->path == files[(size_t) index].getFullPathName();

        if (! loaded) break;

        const double masterBpm = outgoing.effectiveBpm();
        const bool tempoMatched = incomingController.syncTempoForAutoMix (masterBpm);
        engine.renderOffline (output);
        engine.armAutoMixMuted (incomingDeck);
        incoming.post (Cmd::Seek, 0, offsets[(size_t) index] * 44100.0);
        incoming.post (Cmd::AutoMixPrime);
        // The platter reaches target speed while the playhead stays on IN.
        for (int block = 0; block < 48; ++block) engine.renderOffline (output);
        const bool prerollMuted = engine.autoMixCurrentGain (incomingDeck) == 0.0;
        const bool prerollAtINPoint = std::abs (incoming.status.pos.load()
            - offsets[(size_t) index] * 44100.0) <= 1.0
            && incoming.status.autoMixPositionHeld.load();
        double barDelay = autoMixSecondsToNextBar (outgoing.beatPosition(), masterBpm, 4);
        const double scheduleLead = (double) engine.autoMixScheduleLeadSamples() / SR;
        if (barDelay < scheduleLead) barDelay += 4.0 * 60.0 / masterBpm;
        const auto desiredStartSamples = (std::uint64_t) std::llround (barDelay * SR);
        const auto leadSamples = (std::uint64_t) engine.autoMixScheduleLeadSamples();
        const auto delaySamples = desiredStartSamples > leadSamples
            ? desiredStartSamples - leadSamples : 0;
        const bool scheduled = engine.scheduleAutoMixTransition (activeDeck, incomingDeck, delaySamples, 512, 512);
        const int blocksToStart = (int) (desiredStartSamples / 512);
        const int blocksToComplete = (int) ((desiredStartSamples + 511) / 512) + 2;
        for (int block = 0; block < blocksToStart; ++block) engine.renderOffline (output);
        const bool heldThroughDelay = std::abs (incoming.status.pos.load()
            - offsets[(size_t) index] * 44100.0) <= 1.0;
        for (int block = blocksToStart; block < blocksToComplete; ++block) engine.renderOffline (output);

        const bool releasedAtTransition = ! incoming.status.autoMixPositionHeld.load();
        everyIncomingTrackPlayed = everyIncomingTrackPlayed && incoming.status.playing.load()
            && incoming.status.loaded.load() && prerollMuted && prerollAtINPoint
            && heldThroughDelay && releasedAtTransition;
        const double outgoingPhase = outgoing.beatPhase();
        const double incomingPhase = incoming.beatPhase();
        const double outgoingBeat = outgoing.beatPosition();
        const double incomingBeat = incoming.beatPosition();
        double phaseError = outgoingBeat - incomingBeat;
        phaseError -= std::round (phaseError / 4.0) * 4.0;
        const double phaseErrorMs = std::abs (phaseError * 60.0 / masterBpm) * 1000.0;
        if (phaseErrorMs > worstAsyncPhaseErrorMs)
        {
            worstAsyncPhaseErrorMs = phaseErrorMs;
            worstAsyncHandoff = index;
            worstOutgoingPhase = outgoingPhase;
            worstIncomingPhase = incomingPhase;
            worstOutgoingSpeed = outgoing.status.speed.load();
            worstIncomingSpeed = incoming.status.speed.load();
            worstOutgoingBpm = outgoing.effectiveBpm();
            worstIncomingBpm = incoming.effectiveBpm();
        }
        const double expectedIncomingSpeed = 1.0 + incoming.pitch.load (std::memory_order_acquire);
        everyIncomingPhaseAligned = everyIncomingPhaseAligned && tempoMatched
            && outgoingBeat >= 0.0 && incomingBeat >= 0.0
            && phaseErrorMs < 12.0
            && std::abs (incoming.status.speed.load() - expectedIncomingSpeed) < 0.001
            && std::abs (incoming.pitch.load (std::memory_order_acquire)) <= 0.160001
            && std::abs (incoming.effectiveBpm() - masterBpm) < 0.02;
        everyHandoffCompleted = everyHandoffCompleted && scheduled
            && engine.autoMixFadeFinished (activeDeck) && engine.autoMixFadeFinished (incomingDeck)
            && std::abs (engine.autoMixCurrentGain (activeDeck)) < 1.0e-9
            && std::abs (engine.autoMixCurrentGain (incomingDeck) - 1.0) < 1.0e-9;

        outgoing.post (Cmd::Pause);
        engine.renderOffline (output);
        activeDeck = incomingDeck;
        ++observedHandoffs;
    }

    const auto finalTrack = controllers[activeDeck]->track();
    const bool finalTrackIsFifty = finalTrack != nullptr && finalTrack->path == files.back().getFullPathName()
        && engine.deck (activeDeck).status.playing.load();

    check (fixturesWritten && allFilesLoaded && sequenceOrderPreserved && observedHandoffs == 49,
           "AutoMix async sequence: 50 real WAV files decode and activate in crate order across alternating DeckControllers",
           "loaded=" + juce::String (allFilesLoaded ? "true" : "false") + " handoffs=" + juce::String (observedHandoffs));
    check (everyIncomingTrackPlayed && finalTrackIsFifty,
           "AutoMix async sequence: each incoming file starts on its assigned deck and track 50 remains the programme",
           "final=" + (finalTrack != nullptr ? finalTrack->path : juce::String ("none")));
    check (everyIncomingPhaseAligned,
           "AutoMix async sequence: safe tempo match and phrase sync survive platter spin-up across all 49 handoffs",
           "phase tolerance=12 ms; worst=" + juce::String (worstAsyncPhaseErrorMs, 3)
               + " ms at handoff " + juce::String (worstAsyncHandoff + 1)
               + "; phases=" + juce::String (worstOutgoingPhase, 6) + "/" + juce::String (worstIncomingPhase, 6)
               + "; speeds=" + juce::String (worstOutgoingSpeed, 6) + "/" + juce::String (worstIncomingSpeed, 6)
               + "; BPM=" + juce::String (worstOutgoingBpm, 4) + "/" + juce::String (worstIncomingBpm, 4));
    check (everyHandoffCompleted,
           "AutoMix async sequence: every asynchronous load is followed by a completed paired audio handoff");
    deckA->unload();
    deckB->unload();
    DeckController::drainBackgroundJobs();
    pool.removeAllJobs (true, -1);
    dir.deleteRecursively();
}

void testSync()
{
    {
        AudioEngine syncEngine;
        Library syncLibrary (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_sync_test"));
        juce::AudioFormatManager syncFormats;
        juce::ThreadPool syncPool (1);
        DeckController controller (0, syncEngine, syncLibrary, syncFormats, syncPool);
        syncEngine.deck (0).setGrid (174.0, 0.0);
        syncEngine.deck (1).status.effBpm.store (87.0);
        controller.syncTempo();
        const bool doubleToHalf = std::abs (syncEngine.params["deck1.pitch"].get()) < 1.0e-5f;
        syncEngine.deck (0).setGrid (87.0, 0.0);
        syncEngine.deck (1).status.effBpm.store (174.0);
        controller.syncTempo();
        const bool halfToDouble = std::abs (syncEngine.params["deck1.pitch"].get()) < 1.0e-5f;
        syncEngine.deck (0).setGrid (124.0, 0.0);
        syncEngine.deck (1).status.effBpm.store (128.0);
        controller.syncTempo();
        const double normalPitch = syncEngine.params["deck1.pitch"].get();
        const int normalRange = (int) std::round (syncEngine.params["deck1.range"].get());
        check (doubleToHalf && halfToDouble,
               "Sync: half-time and double-time BPM ratios fold to zero pitch adjustment");
        check (normalRange == 0 && normalPitch > 0.0 && normalPitch < 1.0,
               "Sync: ordinary tempo differences still select the smallest suitable pitch range",
               "range=" + juce::String (normalRange) + " pitch=" + juce::String (normalPitch, 3));
    }

    AudioEngine e; e.prepare (SR, 512);
    auto a = clickTrack (124.0, 0.2, 40.0), b = clickTrack (128.0, 0.5, 40.0);
    settle (e, 0, a); settle (e, 1, b);
    e.deck (0).setGrid (124.0, 0.2); e.deck (1).setGrid (128.0, 0.5);
    e.post (Cmd::Seek, 0, 10.0 * 44100.0); e.post (Cmd::Seek, 1, 7.31 * 44100.0);
    e.post (Cmd::Play, 0); e.post (Cmd::Play, 1);
    // tempo sync (as the UI does): deck 2 pitch so that 128*(1+p) = 124
    const double p = 124.0 / 128.0 - 1.0; e.params["deck2.range"].setActual (1.0f); e.params["deck2.pitch"].setActual ((float) (p / 0.10));
    juce::AudioBuffer<float> out (2, (int) (SR * 1)); e.renderOffline (out);
    e.post (Cmd::SyncBeat, 1); e.renderOffline (out);
    auto ph = [&] (int d) { const double b2 = e.deck (d).framesPerBeat(), g = e.deck (d).gridOffsetFrames.load(); const double x = (e.deck (d).status.pos.load() - g) / b2; return x - std::floor (x); };
    double diff = ph (0) - ph (1); diff -= std::round (diff);
    check (std::abs (e.deck (1).effectiveBpm() - 124.0) < 0.01 && std::abs (diff * 60.0 / 124.0) < 0.012, "Sync: tempo matched and beats phase-aligned", "bpm " + juce::String (e.deck (1).effectiveBpm(), 3) + ", phase error " + juce::String (diff * 60.0 / 124.0 * 1000, 1) + " ms");
}
}

void testPhoneProtocolTransport()
{
    juce::StreamingSocket listener;
    int port = 0;
    for (int attempt = 0; attempt < 20 && port == 0; ++attempt)
    {
        const int candidate = 40000 + juce::Random::getSystemRandom().nextInt (20000);
        if (listener.createListener (candidate, "127.0.0.1"))
            port = candidate;
    }

    if (port == 0)
    {
        check (false, "Phone protocol transport: bind a loopback TCP listener");
        return;
    }

    const juce::StringArray frames {
        "{\"type\":\"pair_required\",\"protocol\":1}",
        "{\"type\":\"paired\",\"protocol\":1}",
        "{\"type\":\"state\",\"params\":{\"master.gain\":0.9},\"decks\":[{},{}]}"
    };

    std::string expected;
    for (const auto& frame : frames)
        expected += frame.toStdString() + "\n";

    std::atomic<bool> serverWriteSucceeded { false };
    std::thread serverThread ([&]
    {
        std::unique_ptr<juce::StreamingSocket> accepted (listener.waitForNextConnection());
        if (accepted == nullptr)
            return;

        bool allFramesWritten = true;
        for (const auto& frame : frames)
            allFramesWritten = writePhoneControllerFrame (*accepted, frame, 1) && allFramesWritten;

        serverWriteSucceeded.store (allFramesWritten, std::memory_order_release);
    });

    juce::StreamingSocket client;
    const bool connected = client.connect ("127.0.0.1", port, 2000);
    if (! connected)
        listener.close(); // release waitForNextConnection before joining the server thread

    std::string received;
    const auto deadline = juce::Time::getMillisecondCounter() + 5000;
    while (connected && received.size() < expected.size()
           && juce::Time::getMillisecondCounter() < deadline)
    {
        if (! client.waitUntilReady (true, 100))
            continue;

        char buffer[256];
        const int count = client.read (buffer, (int) sizeof (buffer), false);
        if (count <= 0)
            break;
        received.append (buffer, (std::size_t) count);
    }

    serverThread.join();
    listener.close();
    client.close();

    check (connected && serverWriteSucceeded.load (std::memory_order_acquire)
               && received == expected,
           "Phone protocol transport: challenge, paired and state frames survive forced one-byte TCP writes",
           "expected " + juce::String ((int) expected.size()) + " bytes, received "
               + juce::String ((int) received.size()) + " bytes");
}

void testPhoneControllerHandshake()
{
    const auto tempDir = juce::File::getSpecialLocation (juce::File::tempDirectory)
        .getChildFile ("choom_phone_controller_handshake_test");
    tempDir.deleteRecursively();

    AudioEngine engine;
    engine.prepare (SR, 512);
    auto library = std::make_unique<Library> (tempDir);
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    juce::ThreadPool pool (1);
    auto deckA = std::make_unique<DeckController> (0, engine, *library, formats, pool);
    auto deckB = std::make_unique<DeckController> (1, engine, *library, formats, pool);

    ActionRegistry registry;
    std::atomic<int> playPresses { 0 }, cuePresses { 0 }, cueReleases { 0 };
    Action play;
    play.id = "deck1.play";
    play.fn = [&] (float value) { if (value > 0.5f) ++playPresses; };
    registry.add (std::move (play));
    Action cue;
    cue.id = "deck1.cue";
    cue.fn = [&] (float value)
    {
        if (value > 0.5f) ++cuePresses;
        else ++cueReleases;
    };
    registry.add (std::move (cue));

    std::unique_ptr<PhoneControllerServer> server;
    int port = 0;
    for (int attempt = 0; attempt < 20 && port == 0; ++attempt)
    {
        const int candidate = 40000 + juce::Random::getSystemRandom().nextInt (20000);
        server = std::make_unique<PhoneControllerServer> (engine, registry, deckA.get(), deckB.get(), candidate, "127.0.0.1");
        for (int wait = 0; wait < 200 && ! server->isListening(); ++wait)
            juce::Thread::sleep (5);
        if (server->isListening())
            port = candidate;
        else
            server.reset();
    }

    juce::StreamingSocket client;
    bool connected = port != 0 && client.connect ("127.0.0.1", port, 2000);
    std::string pending;
    auto readFrame = [&] (juce::StreamingSocket& stream, std::string& buffered) -> juce::String
    {
        const auto startedAt = juce::Time::getMillisecondCounter();
        while (juce::Time::getMillisecondCounter() - startedAt < 3000)
        {
            const auto newline = buffered.find ('\n');
            if (newline != std::string::npos)
            {
                const auto frame = buffered.substr (0, newline);
                buffered.erase (0, newline + 1);
                return juce::String::fromUTF8 (frame.data(), (int) frame.size());
            }

            if (! stream.waitUntilReady (true, 100))
                continue;

            char bytes[2048];
            const int count = stream.read (bytes, (int) sizeof (bytes), false);
            if (count <= 0)
                return {};
            buffered.append (bytes, (std::size_t) count);
        }
        return {};
    };

    const auto challengeLine = connected ? readFrame (client, pending) : juce::String();
    const auto challenge = juce::JSON::parse (challengeLine);
    const bool challengeValid = challenge.isObject()
        && challenge["type"].toString() == "pair_required"
        && (int) challenge["protocol"] == 1;

    bool helloSent = false;
    if (challengeValid && server != nullptr)
    {
        const auto hello = juce::String ("{\"type\":\"hello\",\"protocol\":1,\"pin\":\"")
            + server->pairingCode() + "\"}";
        helloSent = writePhoneControllerFrame (client, hello, 1);
    }

    const auto pairedLine = helloSent ? readFrame (client, pending) : juce::String();
    const auto paired = juce::JSON::parse (pairedLine);
    const bool pairedValid = paired.isObject() && paired["type"].toString() == "paired"
        && server != nullptr && server->isPaired();

    const auto stateLine = pairedValid ? readFrame (client, pending) : juce::String();
    const auto state = juce::JSON::parse (stateLine);
    const bool stateValid = state.isObject() && state["type"].toString() == "state"
        && state["params"].isObject() && state["decks"].isArray()
        && state["decks"].getArray()->size() == 2;

    const bool playSent = pairedValid && writePhoneControllerFrame (client,
        "{\"type\":\"control\",\"action\":\"deck1.play\",\"value\":1}", 1);
    const bool cueSent = playSent && writePhoneControllerFrame (client,
        "{\"type\":\"control\",\"action\":\"deck1.cue\",\"value\":1}", 1);

    for (int wait = 0; wait < 200 && (playPresses.load() == 0 || cuePresses.load() == 0); ++wait)
        juce::Thread::sleep (5);

    client.close();
    for (int wait = 0; wait < 200 && server != nullptr && server->isConnected(); ++wait)
        juce::Thread::sleep (5);

    const bool controlsWorked = playPresses.load() == 1 && cuePresses.load() == 1;
    const bool disconnectReleasedCue = cueReleases.load() == 1
        && server != nullptr && ! server->isConnected() && ! server->isPaired();

    juce::StreamingSocket retryClient;
    const bool retryConnected = port != 0 && retryClient.connect ("127.0.0.1", port, 2000);
    std::string retryPending;
    const auto retryChallengeLine = retryConnected ? readFrame (retryClient, retryPending) : juce::String();
    const auto retryChallenge = juce::JSON::parse (retryChallengeLine);
    const bool retryChallengeValid = retryChallenge.isObject()
        && retryChallenge["type"].toString() == "pair_required";
    const auto wrongPin = server != nullptr && server->pairingCode() == "000000"
        ? juce::String ("000001") : juce::String ("000000");
    const bool wrongPinSent = retryChallengeValid && writePhoneControllerFrame (retryClient,
        juce::String ("{\"type\":\"hello\",\"protocol\":1,\"pin\":\"") + wrongPin + "\"}", 1);
    const auto pairErrorLine = wrongPinSent ? readFrame (retryClient, retryPending) : juce::String();
    const auto pairError = juce::JSON::parse (pairErrorLine);
    const bool wrongPinRejected = pairError.isObject() && pairError["type"].toString() == "pair_error";
    retryClient.close();
    for (int wait = 0; wait < 200 && server != nullptr && server->isConnected(); ++wait)
        juce::Thread::sleep (5);
    const bool retryPathWorked = retryConnected && retryChallengeValid && wrongPinSent
        && wrongPinRejected && server != nullptr && ! server->isPaired() && ! server->isConnected();

    server.reset();
    deckB.reset();
    deckA.reset();
    DeckController::drainBackgroundJobs();
    pool.removeAllJobs (true, -1);
    library.reset();
    tempDir.deleteRecursively();

    const auto stateDeckCount = state["decks"].isArray() ? state["decks"].getArray()->size() : -1;
    const auto stateDiagnostic = "challenge=" + juce::String (challengeValid ? "valid" : "invalid")
        + " paired=" + juce::String (pairedValid ? "valid" : "invalid")
        + " state=" + juce::String (stateValid ? "valid" : "invalid")
        + " frameBytes=" + juce::String (stateLine.getNumBytesAsUTF8())
        + " type=" + state["type"].toString()
        + " paramsObject=" + juce::String (state["params"].isObject() ? "yes" : "no")
        + " decksArray=" + juce::String (state["decks"].isArray() ? "yes" : "no")
        + " deckCount=" + juce::String (stateDeckCount)
        + " frame=" + stateLine.substring (0, 1200);
    check (connected && challengeValid && helloSent && pairedValid && stateValid,
           "Phone controller integration: real server challenge, PIN handshake, paired reply and initial state",
           stateDiagnostic);
    check (playSent && cueSent && controlsWorked,
           "Phone controller integration: fragmented deck Play and held Cue controls reach ActionRegistry");
    check (disconnectReleasedCue,
           "Phone controller integration: disconnect releases held Cue and clears paired state");
    check (retryPathWorked,
           "Phone controller integration: listener accepts a new session and rejects an incorrect PIN cleanly");
}

void testTrackDragPayload()
{
    juce::StringArray multiple;
    multiple.add ("C:/Music/first track.wav");
    multiple.add ("D:/Music/second.mp3");
    const auto multiPayload = ui::makeTrackDragDescription (multiple);
    const auto decodedMultiple = ui::trackPathsFromDragDescription (multiPayload);
    const bool multiRoundTrip = decodedMultiple.size() == 2
        && decodedMultiple[0] == multiple[0] && decodedMultiple[1] == multiple[1];

    juce::StringArray single;
    single.add ("C:/Music/one.flac");
    const auto decodedSingle = ui::trackPathsFromDragDescription (ui::makeTrackDragDescription (single));
    check (multiRoundTrip && decodedSingle.size() == 1 && decodedSingle[0] == single[0]
               && ui::trackPathsFromDragDescription (juce::var ("not-a-track")).isEmpty(),
           "Track drag: single and multi-track payloads round-trip without altering paths");
}

void writeDemoTracks (const juce::File& dir)
{
    dir.createDirectory();
    struct D { const char* name; double bpm, off; };
    for (auto d : { D { "demo_124bpm.wav", 124.0, 0.30 }, D { "demo_128bpm.wav", 128.0, 0.12 } })
    {
        auto t = clickTrack (d.bpm, d.off, 150.0);
        juce::WavAudioFormat wav; auto f = dir.getChildFile (d.name); f.deleteFile();
        std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
        if (os) if (std::unique_ptr<juce::AudioFormatWriter> w { wav.createWriterFor (os.get(), 44100.0, 2, 16, {}, 0) }) { os.release(); w->writeFromAudioSampleBuffer (t->audio, 0, (int) t->numFrames); }
        logf ("wrote %s\n", f.getFullPathName().toRawUTF8());
    }
}

int runSelfTests (bool verbose, const juce::String& filter)
{
    g_verbose = verbose; g_fail = g_pass = 0;
    logf ("CHOOM MIX DECK self-test (JUCE %s)\n\n", juce::SystemStats::getJUCEVersion().toRawUTF8());
    struct T { const char* name; void (*fn)(); };
    const T all[] = { { "phone-protocol", testPhoneProtocolTransport }, { "phone-handshake", testPhoneControllerHandshake }, { "trackdrag", testTrackDragPayload }, { "audiosource", testResidentAudioSource }, { "pagedsource", testPagedAudioSource }, { "playback", testPlayback }, { "brake", testBrakeAndStart }, { "scratch", testScratch }, { "jog", testJogRateFollowsHand }, { "bend", testBend },
                      { "cues", testCues }, { "loops", testLoops }, { "cuequant", testCueQuantised }, { "handoff", testHandoffDeterministic }, { "handoffstress", testHandoffStress }, { "deckshutdown", testDeckLoadShutdown }, { "cuerestore", testCueRestore }, { "mixer", testMixerFlat }, { "eq", testEqKillAndFilter }, { "crossfader", testCrossfader },
                      { "fx", testFx }, { "fxreset", testFxReset }, { "reverbmix", testReverbWetDry }, { "jogthreads", testJogThreadSafety }, { "statesave", testAtomicStateSave }, { "midisequencer", testMidiSequencerPlaceholder }, { "recording", testRecording }, { "recordingintegrity", testRecordingIntegrity }, { "librarysave", testLibrarySaveIntegrity }, { "libraryanalysisfailure", testLibraryAnalysisFailurePreservesManualBpm }, { "librarybulkremove", testLibraryBulkRemove }, { "libraryimport", testLibraryPreparedImport }, { "realtime", testRealtimeSafety }, { "bpm", testBpm }, { "key", testKey },
                      { "decode", testDecode }, { "automix-startup", testAutoMixStartupReconciliation }, { "automix", testAutoMixCore }, { "automixaudio", testAutoMixAudioAutomation }, { "automix-deck-sequence", testAutoMixDeckHandoffSequence }, { "automix-short-track", testAutoMixShortTrackHandoff }, { "automix-async-sequence", testAutoMixAsyncDeckLoadingSequence }, { "sync", testSync }, { "mono-output", testMonoOutput }, { "surround-output", testSurroundOutput }, { "surface", testSurface }, { "limiter", testLimiter }, { "font", testFontFactory }, { "gaindbg", testGainDebug } };
    for (auto& x : all) { if (filter.isEmpty() && juce::String (x.name) == "gaindbg") continue; if (filter.isEmpty() || juce::String (x.name).contains (filter)) x.fn(); }
    logf ("\n%d passed, %d failed\n", g_pass, g_fail);
    {
        const char* env = std::getenv ("CHOOM_SELFTEST_REPORT");
        juce::File f = env ? juce::File (env) : juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("choom_selftest_report.txt");
        f.replaceWithText (g_report);
    }
    return g_fail == 0 ? 0 : 1;
}
}
