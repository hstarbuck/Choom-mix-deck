#pragma once
#include "Common.h"
#include "DecodeBudget.h"
#include "AudioSource.h"
#include "RecoveryAssess.h"
#include "Mp3Scan.h"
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

/** Result class of a decode.  Only Complete means the decoded length was independently verified. */
enum class DecodeOutcome
{
    Complete,             // decoded length agrees with an independent frame count
    CompleteUnverified,   // length is unverified, or a paged source is active after priming only its opening window
    Partial,              // materially less audio than independently expected (track is NOT returned unless allowPartial)
    Failed,               // decoder error, invalid stream, or read failure
    Cancelled,
    BudgetTooLarge,       // request exceeds the whole decode-memory budget
    BudgetTimeout         // budget full for the whole wait
};

struct DecodeOptions
{
    bool allowPartial = false;        // callers that cannot display a partial track must leave this false (fail closed)
    int budgetWaitMs = 60000;         // finite wait for decode memory
    juce::int64 extraBytes = 0;       // caller-estimated scratch memory to reserve on top of the source cache/buffer
    bool forcePagedForTesting = false; // deterministic coverage of the paged path with small fixtures
    bool forceMp3FallbackForTesting = false; // exercise FFmpeg source lifetime without relying on decoder failure
    juce::String ffmpegExecutableForTesting; // optional fake executable for process-supervision regression tests
    juce::StringArray ffmpegArgumentsPrefixForTesting; // arguments used by script-hosted fake executables
    int ffmpegTimeoutMsForTesting = 0;       // zero uses the production 10-minute deadline
};

/** Structured diagnostics.  Positions named 'failedRequest*' are the START of a failed read request, not the exact failing frame. */
struct DecodeReport
{
    DecodeOutcome outcome = DecodeOutcome::Failed;
    juce::String backend { "JUCE" }, file, formatName, message;
    juce::int64 fileBytes = 0, readerFrames = 0, recoveredFrames = 0, primedFrames = 0;
    double sampleRate = 0; int channels = 0;
    bool scanRan = false, scanUsable = false, expectedVerified = false, scanTruncatedFinal = false;
    juce::int64 scanExpectedFrames = -1, scanAudioFrames = -1, scanHeaderFrames = -1, scanResyncs = 0, scanJunkBytes = 0; int scanSampleRate = 0;
    juce::int64 failedRequestStart = -1; int failedRequestFrames = 0;
    juce::int64 probeFirstFailedBlock = -1; int probeBlocksTried = 0, probeBlocksFailed = 0;   // diagnostic only
    double missingSeconds = 0;
    juce::uint64 budgetRequested = 0, budgetInUse = 0, budgetLimit = 0;
    juce::String toString() const;
};

class TrackData
{
public:
    // Declared first so it is destroyed LAST: the decode-memory reservation outlives the audio buffer it accounts for.
    DecodeBudget::Reservation reservation;
    // Keeps an FFmpeg-decoded WAV alive for the paged reader and all background consumers.
    // Declared before audio/source so those readers are destroyed before the backing file.
    std::shared_ptr<juce::File> temporaryBackingFile;
    juce::AudioBuffer<float> audio;      // populated only for resident sources; empty for paged tracks
    std::unique_ptr<AudioSource> source; // immutable after publication to the audio thread
    double sampleRate = 44100.0;
    juce::int64 numFrames = 0;
    juce::String path, title, artist, album, decoderBackend;
    juce::Image artwork;
    Analysis analysis;
    std::vector<WavePeak> peaks; // finest level; one peak per kPeakStride source frames
    std::vector<std::vector<WavePeak>> peakPyramid; // progressively coarser 2x levels, built before peaksReady is published
    std::atomic<bool> peaksReady { false }, peaksFailed { false }; // publish the immutable index to waveform paint with release/acquire
    juce::String peaksFailureReason; // written before peaksReady release; read by UI after acquire
    juce::int64 peaksFailedAtFrame = -1;
    std::atomic<bool> backgroundCancel { false }; // stop waveform/analysis workers when this asset is replaced or unloaded
    static constexpr int kPeakStride = 32;
    void buildPeakPyramid();
    const std::vector<WavePeak>& peakLevelForFramesPerPixel (double framesPerPixel) const noexcept;
    juce::int64 peakStrideForFramesPerPixel (double framesPerPixel) const noexcept;

    double durationSec() const noexcept { return sampleRate > 0 ? (double) numFrames / sampleRate : 0.0; }
    // The exact file used by playback decoding (original source or retained FFmpeg WAV).
    juce::File decodedAudioFile() const { return temporaryBackingFile != nullptr ? *temporaryBackingFile : juce::File (path); }
    void buildPeaks();
    bool buildPeaksFromReader (juce::AudioFormatReader& reader, const std::function<bool()>& shouldAbort = {}, juce::int64* failedAt = nullptr);
    void attachResidentSource() { source = std::make_unique<ResidentAudioSource> (audio, numFrames, sampleRate); }

    /** Decode a file using resident PCM for small tracks and a bounded page cache for large tracks.
        The process-wide DecodeBudget accounts for the selected storage, waveform index and scratch.
        Returns nullptr and sets error on failure. Runs on a background thread.
        reportOut (optional) receives structured diagnostics for every outcome, including failures. */
    static std::shared_ptr<TrackData> decode (const juce::File& f, juce::AudioFormatManager& fm,
                                              juce::String& error, std::function<bool()> shouldAbort = {},
                                              DecodeReport* reportOut = nullptr, const DecodeOptions& opts = {});
    static TrackTags readTags (const juce::File& f, juce::AudioFormatManager& fm);
    /** Process-wide decode-memory budget. Defaults to 25% of reported physical RAM, clamped to 256-3000 decimal MB
        (1500 MB fallback if RAM size is unavailable); override with CHOOM_DECODE_BUDGET_MB (decimal MB, minimum 256).
        Decoded tracks hold their reservation
        until they are destroyed, so loaded tracks count against it. */
    static constexpr std::uint64_t kResidentDecodedLimitBytes = 256ull * 1000ull * 1000ull;
    static bool shouldUsePagedSource (juce::int64 frameCount, bool force = false) noexcept;
    static DecodeBudget& budget();
    static constexpr juce::uint64 kMaxBudgetBytes = 3000ull * 1000ull * 1000ull;
};
}
